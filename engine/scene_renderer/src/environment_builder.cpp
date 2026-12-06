#include <aurore/core/logging.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/scene_renderer/environment_builder.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>

#include <algorithm>
#include <bit>
#include <chrono>
#include <utility>

#include "shader_file.hpp"

namespace aurore::scene_renderer {

namespace {

constexpr std::uint32_t kWorkgroupEdge = 8; // numthreads(8, 8, 1) of every environment shader
constexpr std::uint32_t kCubeFaces = rhi::kCubeFaceCount;

// Matches the PushConstants of environment_equirect_to_cube /
// environment_cube_downsample.comp.slang.
struct FaceSizePushConstants {
    std::uint32_t face_size;
    std::uint32_t _pad[3];
};
static_assert(sizeof(FaceSizePushConstants) == 16);

// Matches environment_prefilter.comp.slang's PushConstants.
struct PrefilterPushConstants {
    std::uint32_t face_size;
    std::uint32_t source_size;
    std::uint32_t source_mips;
    std::uint32_t sample_count;
    float roughness;
    float _pad[3];
};
static_assert(sizeof(PrefilterPushConstants) == 32);

// Matches environment_brdf_lookup.comp.slang's PushConstants.
struct BrdfPushConstants {
    std::uint32_t size;
    std::uint32_t sample_count;
    std::uint32_t _pad[2];
};
static_assert(sizeof(BrdfPushConstants) == 16);

// Matches atmosphere_sky_cube.comp.slang's PushConstants.
struct SkyCubePushConstants {
    float camera_position[3];
    std::uint32_t face_size;
    float sun_direction[3];
    float bottom_radius;
    float sun_illuminance[3];
    float _pad0;
};
static_assert(sizeof(SkyCubePushConstants) == 48);

// Matches environment_diffuse_projection.comp.slang's PushConstants.
struct DiffuseProjectionPushConstants {
    std::uint32_t face_size;
    float lod;
    std::uint32_t _pad[2];
};
static_assert(sizeof(DiffuseProjectionPushConstants) == 16);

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

// Mip `mip` of a cube, all six faces.
[[nodiscard]] constexpr rhi::ImageSubresourceRange cube_level(std::uint32_t mip) noexcept {
    return {.base_mip = mip, .mip_count = 1, .base_layer = 0, .layer_count = kCubeFaces};
}

[[nodiscard]] rhi::PipelineHandle create_pipeline(rhi::Device& device,
                                                  const std::filesystem::path& directory,
                                                  const char* file, std::uint32_t push_size) {
    const auto spirv = detail::read_binary_file(directory / file);
    rhi::ComputePipelineDesc desc{};
    desc.compute_shader = {
        .stage = rhi::ShaderStage::Compute, .spirv = spirv, .entry_point = "main"};
    desc.push_constant_size = push_size;
    return device.create_compute_pipeline(desc);
}

// One blocking job: `groups_z` is 6 for a cube level and 1 for the lookup. `uploaded_input`, when
// valid, is a single-level image an upload left in ShaderReadOnly that the job samples: it moves
// to ComputeShaderReadOnly first, as the job contract asks of every sampled range. Returns the
// RHI's result (false = refused, the device logged the cause).
template <typename PushConstants>
bool run_job(rhi::Device& device, const rhi::ComputeJobDesc& desc, rhi::PipelineHandle pipeline,
             const PushConstants& push, std::uint32_t groups_x, std::uint32_t groups_z,
             const rhi::ImageSubresourceRange& written, rhi::ImageHandle written_image,
             rhi::ResourceState resting_state, rhi::ImageHandle uploaded_input = {}) {
    return device.run_compute_job(desc, [&](rhi::CommandList& cmd) {
        if (uploaded_input.valid()) {
            cmd.transition_image(
                uploaded_input, {.base_mip = 0, .mip_count = 1, .base_layer = 0, .layer_count = 1},
                rhi::ResourceState::ShaderReadOnly, rhi::ResourceState::ComputeShaderReadOnly);
        }
        cmd.transition_image(written_image, written, rhi::ResourceState::Undefined,
                             rhi::ResourceState::ComputeWrite);
        cmd.bind_pipeline(pipeline);
        cmd.push_constants(pipeline, &push, sizeof(PushConstants));
        cmd.dispatch(groups_x, groups_x, groups_z);
        cmd.transition_image(written_image, written, rhi::ResourceState::ComputeWrite,
                             resting_state);
    });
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

EnvironmentBuilder::EnvironmentBuilder(rhi::Device& device, std::filesystem::path shader_directory)
    : device_(device) {
    const std::filesystem::path directory =
        shader_directory.empty() ? default_shader_directory() : std::move(shader_directory);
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
    equirect_pipeline_ =
        create_pipeline(device_, directory, "environment_equirect_to_cube.comp.slang.spv",
                        sizeof(FaceSizePushConstants));
    downsample_pipeline_ =
        create_pipeline(device_, directory, "environment_cube_downsample.comp.slang.spv",
                        sizeof(FaceSizePushConstants));
    prefilter_pipeline_ = create_pipeline(
        device_, directory, "environment_prefilter.comp.slang.spv", sizeof(PrefilterPushConstants));
    brdf_pipeline_ = create_pipeline(device_, directory, "environment_brdf_lookup.comp.slang.spv",
                                     sizeof(BrdfPushConstants));
    sky_cube_pipeline_ = create_pipeline(device_, directory, "atmosphere_sky_cube.comp.slang.spv",
                                         sizeof(SkyCubePushConstants));
    diffuse_projection_pipeline_ =
        create_pipeline(device_, directory, "environment_diffuse_projection.comp.slang.spv",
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
    rhi::ComputeJobDesc job{};
    job.storage = {.image = image.get(), .mip = 0};
    const BrdfPushConstants push{
        lighting::kEnvironmentBrdfLookupSize, kEnvironmentBrdfSamples, {0, 0}};
    ++stats.jobs;
    if (!run_job(device_, job, brdf_pipeline_, push,
                 groups_for(lighting::kEnvironmentBrdfLookupSize), 1,
                 {.base_mip = 0, .mip_count = 1, .base_layer = 0, .layer_count = 1}, image.get(),
                 rhi::ResourceState::ShaderReadOnly)) {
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

    // 1. The equirect to mip 0 of the source cube, left sampleable by the later compute jobs.
    {
        rhi::ComputeJobDesc job{};
        job.sampled_array = {.image = equirect.get(), .base_mip = 0, .mip_count = 1};
        job.storage = {.image = source_cube.get(), .mip = 0};
        const FaceSizePushConstants push{source_face, {0, 0, 0}};
        ++result.stats.jobs;
        if (!run_job(device_, job, equirect_pipeline_, push, groups_for(source_face), kCubeFaces,
                     cube_level(0), source_cube.get(), rhi::ResourceState::ComputeShaderReadOnly,
                     equirect.get())) {
            return fail("the equirect to cube compute job was refused");
        }
    }
    // 2 and 3. The source chain and the prefiltered specular chain.
    if (!filter_source_cube(source_cube.get(), source_face, source_mips, specular.get(),
                            result.stats, error)) {
        return fail(std::move(error));
    }

    finish_timing();
    result.map.emplace(
        device_, specular.release(),
        lighting::make_environment_params(sh, lighting::kEnvironmentSpecularMipCount));
    return result;
}

bool EnvironmentBuilder::filter_source_cube(rhi::ImageHandle source_cube, std::uint32_t source_face,
                                            std::uint32_t source_mips, rhi::ImageHandle specular,
                                            EnvironmentBuildStats& stats, std::string& error) {
    // One box downsample per further mip of the source chain.
    for (std::uint32_t mip = 1; mip < source_mips; ++mip) {
        const std::uint32_t face = rhi::sampled_image_mip_extent(source_face, mip);
        rhi::ComputeJobDesc job{};
        job.sampled_array = {.image = source_cube, .base_mip = mip - 1, .mip_count = 1};
        job.storage = {.image = source_cube, .mip = mip};
        const FaceSizePushConstants push{face, {0, 0, 0}};
        ++stats.jobs;
        if (!run_job(device_, job, downsample_pipeline_, push, groups_for(face), kCubeFaces,
                     cube_level(mip), source_cube, rhi::ResourceState::ComputeShaderReadOnly)) {
            error = "a source cube downsample compute job was refused";
            return false;
        }
    }
    // One prefilter job per level of the specular chain, the whole source chain as input.
    for (std::uint32_t level = 0; level < lighting::kEnvironmentSpecularMipCount; ++level) {
        const std::uint32_t face =
            rhi::sampled_image_mip_extent(lighting::kEnvironmentSpecularFaceSize, level);
        rhi::ComputeJobDesc job{};
        job.sampled_cube = {.image = source_cube, .base_mip = 0, .mip_count = source_mips};
        job.storage = {.image = specular, .mip = level};
        const PrefilterPushConstants push{
            face,
            source_face,
            source_mips,
            kEnvironmentPrefilterSamples,
            static_cast<float>(level) /
                static_cast<float>(lighting::kEnvironmentSpecularMipCount - 1),
            {0.0F, 0.0F, 0.0F}};
        ++stats.jobs;
        if (!run_job(device_, job, prefilter_pipeline_, push, groups_for(face), kCubeFaces,
                     cube_level(level), specular, rhi::ResourceState::ShaderReadOnly)) {
            error = "a specular prefilter compute job was refused";
            return false;
        }
    }
    return true;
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

    // 1. The sky radiance into mip 0 of the source cube. The sky view is sampled in
    // ComputeShaderReadOnly and handed back in ShaderReadOnly, where the frames read it.
    {
        rhi::ComputeJobDesc job{};
        job.sampled_array = {.image = source.sky_view, .base_mip = 0, .mip_count = 1};
        job.storage = {.image = source_cube.get(), .mip = 0};
        const lighting::AtmosphereParams& params = source.params;
        const SkyCubePushConstants push{
            .camera_position = {params.camera_position[0], params.camera_position[1],
                                params.camera_position[2]},
            .face_size = source_face,
            .sun_direction = {params.sun_direction[0], params.sun_direction[1],
                              params.sun_direction[2]},
            .bottom_radius = params.bottom_radius,
            .sun_illuminance = {params.sun_illuminance[0], params.sun_illuminance[1],
                                params.sun_illuminance[2]},
            ._pad0 = 0.0F};
        const rhi::ImageSubresourceRange sky_view_range{
            .base_mip = 0, .mip_count = 1, .base_layer = 0, .layer_count = 1};
        ++result.stats.jobs;
        if (!device_.run_compute_job(job, [&](rhi::CommandList& cmd) {
                cmd.transition_image(source.sky_view, sky_view_range,
                                     rhi::ResourceState::ShaderReadOnly,
                                     rhi::ResourceState::ComputeShaderReadOnly);
                cmd.transition_image(source_cube.get(), cube_level(0),
                                     rhi::ResourceState::Undefined,
                                     rhi::ResourceState::ComputeWrite);
                cmd.bind_pipeline(sky_cube_pipeline_);
                cmd.push_constants(sky_cube_pipeline_, &push, sizeof(push));
                cmd.dispatch(groups_for(source_face), groups_for(source_face), kCubeFaces);
                cmd.transition_image(source_cube.get(), cube_level(0),
                                     rhi::ResourceState::ComputeWrite,
                                     rhi::ResourceState::ComputeShaderReadOnly);
                cmd.transition_image(source.sky_view, sky_view_range,
                                     rhi::ResourceState::ComputeShaderReadOnly,
                                     rhi::ResourceState::ShaderReadOnly);
            })) {
            return fail("the sky cube compute job was refused");
        }
    }
    // 2 and 3. The source chain and the prefiltered specular chain, as for an image.
    if (!filter_source_cube(source_cube.get(), source_face, source_mips, specular.get(),
                            result.stats, error)) {
        return fail(std::move(error));
    }
    // 4. The diffuse coefficients on the GPU. Earlier frames copy the buffer into the environment
    // record (Device::bind_environment_diffuse): their reads finish before this job writes it.
    {
        rhi::ComputeJobDesc job{};
        job.sampled_cube = {.image = source_cube.get(), .base_mip = 0, .mip_count = source_mips};
        job.storage_buffer = {
            .buffer = source.diffuse_output, .offset = 0, .size = rhi::kEnvironmentDiffuseShSize};
        const DiffuseProjectionPushConstants push{.face_size = kSkyEnvironmentDiffuseFaceSize,
                                                  .lod =
                                                      static_cast<float>(kSkyEnvironmentDiffuseMip),
                                                  ._pad = {0, 0}};
        ++result.stats.jobs;
        if (!device_.run_compute_job(job, [&](rhi::CommandList& cmd) {
                cmd.memory_barrier(rhi::ResourceState::TransferSrc,
                                   rhi::ResourceState::ComputeWrite);
                cmd.bind_pipeline(diffuse_projection_pipeline_);
                cmd.push_constants(diffuse_projection_pipeline_, &push, sizeof(push));
                cmd.dispatch(1, 1, 1);
            })) {
            return fail("the diffuse projection compute job was refused");
        }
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
