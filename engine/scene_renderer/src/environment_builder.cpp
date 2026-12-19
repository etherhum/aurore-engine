#include <aurore/core/logging.hpp>
#include <aurore/gpu_layouts/atmosphere.hpp>
#include <aurore/gpu_layouts/environment.hpp>
#include <aurore/rhi/bind_group.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/scene_renderer/environment_builder.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <algorithm>
#include <bit>
#include <chrono>
#include <span>
#include <utility>

namespace aurore::scene_renderer {

namespace {

constexpr std::uint32_t kWorkgroupEdge = 8; // numthreads(8, 8, 1) of every environment shader
constexpr std::uint32_t kCubeFaces = rhi::kCubeFaceCount;

// The passes' push constants (shaders/layouts/).
using gpu_layouts::BrdfPushConstants;
using gpu_layouts::DiffuseProjectionPushConstants;
using gpu_layouts::FaceSizePushConstants;
using gpu_layouts::PrefilterPushConstants;
using gpu_layouts::SkyCubePushConstants;

// Destroys an image it still owns when it leaves scope (every failure path and exception), so a
// failed build leaks nothing; release() hands the image over.
class ImageGuard {
public:
    explicit ImageGuard(rhi::Device& device) noexcept : device_(device) {}
    ~ImageGuard() {
        if (image_.valid()) {
            device_.destroy_image(image_);
        }
    }
    ImageGuard(const ImageGuard&) = delete;
    ImageGuard& operator=(const ImageGuard&) = delete;

    void reset(rhi::ImageHandle image) noexcept {
        image_ = image;
    }
    [[nodiscard]] rhi::ImageHandle get() const noexcept {
        return image_;
    }
    [[nodiscard]] rhi::ImageHandle release() noexcept {
        return std::exchange(image_, {});
    }

private:
    rhi::Device& device_;
    rhi::ImageHandle image_{};
};

[[nodiscard]] std::uint32_t groups_for(std::uint32_t edge) noexcept {
    return (edge + kWorkgroupEdge - 1) / kWorkgroupEdge;
}

// The one subresource of a single-level 2D image.
constexpr rhi::ImageSubresourceRange kSingleImage{
    .base_mip = 0, .mip_count = 1, .base_layer = 0, .layer_count = 1};

// Mip `mip` of a cube, all six faces.
[[nodiscard]] constexpr rhi::ImageSubresourceRange cube_level(std::uint32_t mip) noexcept {
    return {.base_mip = mip, .mip_count = 1, .base_layer = 0, .layer_count = kCubeFaces};
}

[[nodiscard]] rhi::PipelineHandle create_pipeline(rhi::Device& device,
                                                  shader_system::ShaderLibrary& shaders,
                                                  const char* shader, std::uint32_t push_size) {
    return device.create_compute_pipeline(
        {.compute_shader = shaders.load(shader), .push_constant_size = push_size});
}

// One dispatch of `pipeline` that fills `written` of `destination` from the pass block's other
// `resources`, and leaves it in `resting_state`: `groups_z` is 6 for a cube level and 1 for the
// lookup. Every source is already in ComputeShaderReadOnly.
template <typename PushConstants>
void record_pass(rhi::CommandList& cmd, rhi::PipelineHandle pipeline, const PushConstants& push,
                 std::uint32_t edge, std::uint32_t groups_z, rhi::ImageHandle destination,
                 const rhi::ImageSubresourceRange& written, rhi::ResourceState resting_state,
                 std::span<const rhi::BindGroupResource> resources) {
    cmd.transition_image(destination, written, rhi::ResourceState::Undefined,
                         rhi::ResourceState::ComputeWrite);
    cmd.bind_pipeline(pipeline);
    cmd.bind_group(pipeline, "pass", resources);
    cmd.push_constants(pipeline, &push, sizeof(PushConstants));
    cmd.dispatch(groups_for(edge), groups_for(edge), groups_z);
    cmd.transition_image(destination, written, rhi::ResourceState::ComputeWrite, resting_state);
}

} // namespace

std::uint32_t environment_source_face_size(std::uint32_t width) noexcept {
    const std::uint32_t quarter = width / 4;
    const std::uint32_t floor_pow2 = quarter == 0 ? 0 : std::bit_floor(quarter);
    return std::clamp(floor_pow2, kEnvironmentMinSourceFaceSize, kEnvironmentMaxSourceFaceSize);
}

const char* environment_source_error(const EnvironmentSource& source) noexcept {
    if (source.width == 0 || source.height == 0) {
        return "the environment image has a zero extent";
    }
    if (source.rgb.size() != static_cast<std::size_t>(source.width) * source.height * 3) {
        return "the environment pixel data is not width * height * 3 floats";
    }
    const rhi::SampledImageDesc equirect{.width = source.width, .height = source.height};
    return rhi::sampled_image_desc_error(equirect, 0);
}

EnvironmentBuilder::EnvironmentBuilder(rhi::Device& device,
                                       const std::filesystem::path& shader_directory)
    : device_(device) {
    shader_system::ShaderLibrary shaders(shader_directory.empty() ? default_shader_directory()
                                                                  : shader_directory,
                                         device_.capabilities().shader_format);
    // A throwing constructor does not run the destructor: undo what exists by hand (a scope guard
    // rather than a catch-and-rethrow, TD-0005).
    struct Undo {
        EnvironmentBuilder& builder;
        bool armed = true;
        ~Undo() {
            if (!armed) {
                return;
            }
            for (rhi::PipelineHandle* pipeline :
                 {&builder.equirect_pipeline_, &builder.downsample_pipeline_,
                  &builder.prefilter_pipeline_, &builder.brdf_pipeline_,
                  &builder.sky_cube_pipeline_, &builder.diffuse_projection_pipeline_}) {
                if (pipeline->valid()) {
                    builder.device_.destroy_pipeline(*pipeline);
                }
            }
        }
    } undo{*this};
    equirect_pipeline_ = create_pipeline(device_, shaders, "environment_equirect_to_cube.comp",
                                         sizeof(FaceSizePushConstants));
    downsample_pipeline_ = create_pipeline(device_, shaders, "environment_cube_downsample.comp",
                                           sizeof(FaceSizePushConstants));
    prefilter_pipeline_ = create_pipeline(device_, shaders, "environment_prefilter.comp",
                                          sizeof(PrefilterPushConstants));
    brdf_pipeline_ = create_pipeline(device_, shaders, "environment_brdf_lookup.comp",
                                     sizeof(BrdfPushConstants));
    sky_cube_pipeline_ =
        create_pipeline(device_, shaders, "atmosphere_sky_cube.comp", sizeof(SkyCubePushConstants));
    diffuse_projection_pipeline_ =
        create_pipeline(device_, shaders, "environment_diffuse_projection.comp",
                        sizeof(DiffuseProjectionPushConstants));
    undo.armed = false;
}

EnvironmentBuilder::~EnvironmentBuilder() {
    for (rhi::PipelineHandle* pipeline :
         {&equirect_pipeline_, &downsample_pipeline_, &prefilter_pipeline_, &brdf_pipeline_,
          &sky_cube_pipeline_, &diffuse_projection_pipeline_}) {
        if (pipeline->valid()) {
            device_.destroy_pipeline(*pipeline);
        }
    }
    if (brdf_lookup_.valid()) {
        device_.destroy_image(brdf_lookup_);
    }
}

bool EnvironmentBuilder::ensure_brdf_lookup(EnvironmentBuildStats& stats, std::string& error) {
    if (brdf_lookup_.valid()) {
        return true;
    }
    ImageGuard image(device_);
    image.reset(
        device_.create_sampled_image({.width = lighting::kEnvironmentBrdfLookupSize,
                                      .height = lighting::kEnvironmentBrdfLookupSize,
                                      .usage = rhi::ImageUsage::Sampled | rhi::ImageUsage::Storage},
                                     {}));
    if (!image.get().valid()) {
        error = "the BRDF lookup image could not be created";
        return false;
    }
    const BrdfPushConstants push{.size = lighting::kEnvironmentBrdfLookupSize,
                                 .sample_count = kEnvironmentBrdfSamples};
    ++stats.jobs;
    if (!device_.run_compute_job([&](rhi::CommandList& cmd) {
            const rhi::BindGroupResource resources[] = {
                {"destination", rhi::StorageTextureView{.image = image.get()}}};
            record_pass(cmd, brdf_pipeline_, push, push.size, 1, image.get(), kSingleImage,
                        rhi::ResourceState::ShaderReadOnly, resources);
        })) {
        error = "the BRDF lookup compute job was refused";
        return false;
    }
    brdf_lookup_ = image.release();
    return true;
}

EnvironmentBuildResult EnvironmentBuilder::build(const EnvironmentSource& source) {
    EnvironmentBuildResult result;
    if (const char* source_error = environment_source_error(source); source_error != nullptr) {
        result.error = source_error;
        return result;
    }
    const std::uint32_t source_face = environment_source_face_size(source.width);
    const std::uint32_t source_mips = rhi::sampled_image_full_chain(source_face, source_face);
    result.stats.source_face_size = source_face;

    const auto started = std::chrono::steady_clock::now();
    const auto finish_timing = [&]() {
        const double total =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started)
                .count();
        result.stats.job_milliseconds = total - result.stats.cpu_milliseconds;
    };
    const auto fail = [&](std::string cause) -> EnvironmentBuildResult {
        finish_timing();
        AURORE_LOG_ERROR("SceneRenderer", "Environment build failed: {}", cause);
        result.error = std::move(cause);
        return std::move(result);
    };

    std::string error;
    if (!ensure_brdf_lookup(result.stats, error)) {
        return fail(std::move(error));
    }

    // The CPU half (diffuse projection, half packing) is independent of the GPU one.
    const auto cpu_started = std::chrono::steady_clock::now();
    const lighting::DiffuseSh sh =
        lighting::project_diffuse_sh(source.rgb, source.width, source.height);

    ImageGuard equirect(device_);
    const std::vector<std::byte> packed =
        lighting::pack_equirect_rgba16f(source.rgb, source.width, source.height);
    result.stats.cpu_milliseconds =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - cpu_started)
            .count();
    equirect.reset(
        device_.create_sampled_image({.width = source.width, .height = source.height}, packed));
    if (!equirect.get().valid()) {
        return fail("the equirect source image could not be created");
    }
    ImageGuard source_cube(device_);
    source_cube.reset(
        device_.create_sampled_image({.width = source_face,
                                      .height = source_face,
                                      .mip_levels = source_mips,
                                      .array_layers = kCubeFaces,
                                      .cube = true,
                                      .usage = rhi::ImageUsage::Sampled | rhi::ImageUsage::Storage},
                                     {}));
    if (!source_cube.get().valid()) {
        return fail("the source cube image could not be created");
    }
    ImageGuard specular(device_);
    specular.reset(
        device_.create_sampled_image({.width = lighting::kEnvironmentSpecularFaceSize,
                                      .height = lighting::kEnvironmentSpecularFaceSize,
                                      .mip_levels = lighting::kEnvironmentSpecularMipCount,
                                      .array_layers = kCubeFaces,
                                      .cube = true,
                                      .usage = rhi::ImageUsage::Sampled | rhi::ImageUsage::Storage},
                                     {}));
    if (!specular.get().valid()) {
        return fail("the specular cube image could not be created");
    }

    // One job: the equirect to mip 0 of the source cube, then the source chain and the prefiltered
    // specular chain. The upload left the equirect in ShaderReadOnly.
    ++result.stats.jobs;
    if (!device_.run_compute_job([&](rhi::CommandList& cmd) {
            cmd.transition_image(equirect.get(), kSingleImage, rhi::ResourceState::ShaderReadOnly,
                                 rhi::ResourceState::ComputeShaderReadOnly);
            const FaceSizePushConstants push{.face_size = source_face};
            const rhi::BindGroupResource resources[] = {
                {"equirect", rhi::SampledTextureView{.image = equirect.get()}},
                {"destination", rhi::StorageTextureView{.image = source_cube.get()}},
                {"linear_clamp", rhi::StaticSampler::LinearClamp}};
            record_pass(cmd, equirect_pipeline_, push, source_face, kCubeFaces, source_cube.get(),
                        cube_level(0), rhi::ResourceState::ComputeShaderReadOnly, resources);
            record_filter_chains(cmd, source_cube.get(), source_face, source_mips, specular.get());
        })) {
        return fail("the environment compute job was refused");
    }

    finish_timing();
    result.map.emplace(
        device_, specular.release(),
        lighting::make_environment_params(sh, lighting::kEnvironmentSpecularMipCount));
    return result;
}

void EnvironmentBuilder::record_filter_chains(rhi::CommandList& cmd, rhi::ImageHandle source_cube,
                                              std::uint32_t source_face, std::uint32_t source_mips,
                                              rhi::ImageHandle specular) const {
    // One box downsample per further mip of the source chain: each reads the level the previous
    // one wrote, which its last transition released.
    for (std::uint32_t mip = 1; mip < source_mips; ++mip) {
        const FaceSizePushConstants push{.face_size =
                                             rhi::sampled_image_mip_extent(source_face, mip)};
        const rhi::BindGroupResource resources[] = {
            {"source", rhi::SampledTextureView{.image = source_cube, .base_mip = mip - 1}},
            {"destination", rhi::StorageTextureView{.image = source_cube, .mip = mip}},
            {"linear_clamp", rhi::StaticSampler::LinearClamp}};
        record_pass(cmd, downsample_pipeline_, push, push.face_size, kCubeFaces, source_cube,
                    cube_level(mip), rhi::ResourceState::ComputeShaderReadOnly, resources);
    }
    // One prefilter per level of the specular chain, the whole source chain as input.
    for (std::uint32_t level = 0; level < lighting::kEnvironmentSpecularMipCount; ++level) {
        const PrefilterPushConstants push{
            .face_size =
                rhi::sampled_image_mip_extent(lighting::kEnvironmentSpecularFaceSize, level),
            .source_size = source_face,
            .source_mips = source_mips,
            .sample_count = kEnvironmentPrefilterSamples,
            .roughness = static_cast<float>(level) /
                         static_cast<float>(lighting::kEnvironmentSpecularMipCount - 1)};
        const rhi::BindGroupResource resources[] = {
            {"source", rhi::SampledTextureView{.image = source_cube, .mip_count = source_mips}},
            {"destination", rhi::StorageTextureView{.image = specular, .mip = level}},
            {"linear_clamp", rhi::StaticSampler::LinearClamp}};
        record_pass(cmd, prefilter_pipeline_, push, push.face_size, kCubeFaces, specular,
                    cube_level(level), rhi::ResourceState::ShaderReadOnly, resources);
    }
}

EnvironmentBuildResult EnvironmentBuilder::build_sky(const SkyEnvironmentSource& source) {
    EnvironmentBuildResult result;
    constexpr std::uint32_t source_face = kSkyEnvironmentSourceFaceSize;
    const std::uint32_t source_mips = rhi::sampled_image_full_chain(source_face, source_face);
    result.stats.source_face_size = source_face;

    const auto started = std::chrono::steady_clock::now();
    const auto fail = [&](std::string cause) -> EnvironmentBuildResult {
        result.stats.job_milliseconds =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started)
                .count();
        AURORE_LOG_ERROR("SceneRenderer", "Sky environment build failed: {}", cause);
        result.error = std::move(cause);
        return std::move(result);
    };
    if (!source.sky_view.valid() || !source.diffuse_output.valid()) {
        return fail("the sky view or the diffuse output is not valid");
    }

    std::string error;
    if (!ensure_brdf_lookup(result.stats, error)) {
        return fail(std::move(error));
    }
    const auto make_cube = [&](std::uint32_t face, std::uint32_t mips) {
        return device_.create_sampled_image(
            {.width = face,
             .height = face,
             .mip_levels = mips,
             .array_layers = kCubeFaces,
             .cube = true,
             .usage = rhi::ImageUsage::Sampled | rhi::ImageUsage::Storage},
            {});
    };
    ImageGuard source_cube(device_);
    source_cube.reset(make_cube(source_face, source_mips));
    if (!source_cube.get().valid()) {
        return fail("the sky source cube image could not be created");
    }
    ImageGuard specular(device_);
    specular.reset(
        make_cube(lighting::kEnvironmentSpecularFaceSize, lighting::kEnvironmentSpecularMipCount));
    if (!specular.get().valid()) {
        return fail("the sky specular cube image could not be created");
    }

    const lighting::AtmosphereParams& params = source.params;
    const SkyCubePushConstants sky_push{
        .camera_position = {params.camera_position[0], params.camera_position[1],
                            params.camera_position[2]},
        .face_size = source_face,
        .sun_direction = {params.sun_direction[0], params.sun_direction[1],
                          params.sun_direction[2]},
        .bottom_radius = params.bottom_radius,
        .sun_illuminance = {params.sun_illuminance[0], params.sun_illuminance[1],
                            params.sun_illuminance[2]},
        ._pad0 = 0.0F};
    const DiffuseProjectionPushConstants diffuse_push{
        .face_size = kSkyEnvironmentDiffuseFaceSize,
        .lod = static_cast<float>(kSkyEnvironmentDiffuseMip)};
    ++result.stats.jobs;
    if (!device_.run_compute_job([&](rhi::CommandList& cmd) {
            // 1. The sky radiance into mip 0 of the source cube. The sky view is sampled in
            // ComputeShaderReadOnly and handed back in ShaderReadOnly, where the frames read it.
            cmd.transition_image(source.sky_view, kSingleImage, rhi::ResourceState::ShaderReadOnly,
                                 rhi::ResourceState::ComputeShaderReadOnly);
            const rhi::BindGroupResource sky_resources[] = {
                {"skyView", rhi::SampledTextureView{.image = source.sky_view}},
                {"destination", rhi::StorageTextureView{.image = source_cube.get()}},
                {"linear_clamp", rhi::StaticSampler::LinearClamp}};
            record_pass(cmd, sky_cube_pipeline_, sky_push, source_face, kCubeFaces,
                        source_cube.get(), cube_level(0), rhi::ResourceState::ComputeShaderReadOnly,
                        sky_resources);
            cmd.transition_image(source.sky_view, kSingleImage,
                                 rhi::ResourceState::ComputeShaderReadOnly,
                                 rhi::ResourceState::ShaderReadOnly);
            // 2 and 3. The source chain and the prefiltered specular chain, as for an image.
            record_filter_chains(cmd, source_cube.get(), source_face, source_mips, specular.get());
            // 4. The diffuse coefficients on the GPU. Earlier frames' fragment shaders and fog
            // injection read the buffer: their reads finish first.
            cmd.memory_barrier(rhi::ResourceState::ShaderReadOnly,
                               rhi::ResourceState::ComputeWrite);
            cmd.memory_barrier(rhi::ResourceState::ComputeShaderReadOnly,
                               rhi::ResourceState::ComputeWrite);
            cmd.bind_pipeline(diffuse_projection_pipeline_);
            cmd.bind_group(
                diffuse_projection_pipeline_, "pass",
                {{"source",
                  rhi::SampledTextureView{.image = source_cube.get(), .mip_count = source_mips}},
                 {"coefficients", rhi::BufferRange{.buffer = source.diffuse_output,
                                                   .size = lighting::kEnvironmentDiffuseShSize}},
                 {"linear_clamp", rhi::StaticSampler::LinearClamp}});
            cmd.push_constants(diffuse_projection_pipeline_, &diffuse_push, sizeof(diffuse_push));
            cmd.dispatch(1, 1, 1);
        })) {
        return fail("the sky environment compute job was refused");
    }

    result.stats.job_milliseconds =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started)
            .count();
    result.map.emplace(device_, specular.release(),
                       lighting::make_environment_params(lighting::DiffuseSh{},
                                                         lighting::kEnvironmentSpecularMipCount));
    return result;
}

} // namespace aurore::scene_renderer
