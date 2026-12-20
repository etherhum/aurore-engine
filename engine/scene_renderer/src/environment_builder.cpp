#include <aurore/core/logging.hpp>
#include <aurore/gpu_layouts/environment.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/rhi/bind_group.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/scene_renderer/environment_builder.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <algorithm>
#include <bit>
#include <chrono>
#include <format>
#include <span>
#include <utility>

#include "environment_passes.hpp"

namespace aurore::scene_renderer {

namespace rg = render_graph;

namespace {

constexpr std::uint32_t kCubeFaces = rhi::kCubeFaceCount;

// The passes' push constants (shaders/layouts/).
using gpu_layouts::BrdfPushConstants;
using gpu_layouts::FaceSizePushConstants;
using gpu_layouts::PrefilterPushConstants;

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

// Runs the passes `add_passes` declares as one blocking job. False when the device refuses it.
template <typename AddPasses>
[[nodiscard]] bool run_graph_job(rhi::Device& device, const AddPasses& add_passes) {
    return device.run_compute_job([&](rhi::CommandList& cmd) {
        rg::TransientPool no_transients(device);
        rg::RenderGraph graph(no_transients);
        add_passes(graph);
        graph.compile();
        graph.execute(cmd);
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
                  &builder.prefilter_pipeline_, &builder.brdf_pipeline_}) {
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
    undo.armed = false;
}

EnvironmentBuilder::~EnvironmentBuilder() {
    for (rhi::PipelineHandle* pipeline :
         {&equirect_pipeline_, &downsample_pipeline_, &prefilter_pipeline_, &brdf_pipeline_}) {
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
    ++stats.jobs;
    if (!run_graph_job(device_, [&](rg::RenderGraph& graph) {
            const rg::GraphImageHandle lookup =
                graph.import_image("environment BRDF", {.image = image.get()});
            graph.add_pass({.name = "Environment BRDF",
                            .kind = rg::PassKind::Compute,
                            .images = {{.image = lookup, .usage = rg::Usage::ComputeWrite}},
                            .execute = [&](rhi::CommandList& cmd) {
                                dispatch_brdf_lookup(cmd, brdf_pipeline_, image.get());
                            }});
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
    if (!run_graph_job(device_, [&](rg::RenderGraph& graph) {
            add_build_passes(graph, {.equirect = equirect.get(),
                                     .source_cube = source_cube.get(),
                                     .source_face = source_face,
                                     .source_mips = source_mips,
                                     .specular = specular.get()});
        })) {
        return fail("the environment compute job was refused");
    }

    finish_timing();
    result.map.emplace(
        device_, specular.release(),
        lighting::make_environment_params(sh, lighting::kEnvironmentSpecularMipCount));
    return result;
}

void EnvironmentBuilder::add_build_passes(rg::RenderGraph& graph, const BuildImages& images) const {
    const rg::GraphImageHandle equirect =
        graph.import_image("equirect", {.image = images.equirect,
                                        .initial_state = rhi::ResourceState::ShaderReadOnly});
    const rg::GraphImageHandle source =
        graph.import_image("source cube", {.image = images.source_cube,
                                           .mip_levels = images.source_mips,
                                           .array_layers = kCubeFaces});
    const rg::GraphImageHandle specular =
        graph.import_image("specular", {.image = images.specular,
                                        .mip_levels = lighting::kEnvironmentSpecularMipCount,
                                        .array_layers = kCubeFaces});
    graph.add_pass(
        {.name = "Environment cube",
         .kind = rg::PassKind::Compute,
         .images = {{.image = equirect, .usage = rg::Usage::ComputeRead},
                    {.image = source, .usage = rg::Usage::ComputeWrite, .range = cube_level(0)}},
         .execute = [this, images](rhi::CommandList& cmd) {
             const FaceSizePushConstants push{.face_size = images.source_face};
             cmd.bind_pipeline(equirect_pipeline_);
             cmd.bind_group(equirect_pipeline_, "pass",
                            {{"equirect", rhi::SampledTextureView{.image = images.equirect}},
                             {"destination", rhi::StorageTextureView{.image = images.source_cube}},
                             {"linear_clamp", rhi::StaticSampler::LinearClamp}});
             cmd.push_constants(equirect_pipeline_, &push, sizeof(push));
             cmd.dispatch(environment_groups(images.source_face),
                          environment_groups(images.source_face), kCubeFaces);
         }});
    for (std::uint32_t mip = 1; mip < images.source_mips; ++mip) {
        graph.add_pass(
            {.name = std::format("Environment cube mip {}", mip),
             .kind = rg::PassKind::Compute,
             .images =
                 {{.image = source, .usage = rg::Usage::ComputeRead, .range = cube_level(mip - 1)},
                  {.image = source, .usage = rg::Usage::ComputeWrite, .range = cube_level(mip)}},
             .execute = [this, images, mip](rhi::CommandList& cmd) {
                 dispatch_cube_downsample(cmd, downsample_pipeline_, images.source_cube,
                                          images.source_face, mip);
             }});
    }
    for (std::uint32_t level = 0; level < lighting::kEnvironmentSpecularMipCount; ++level) {
        graph.add_pass({.name = std::format("Environment specular {}", level),
                        .kind = rg::PassKind::Compute,
                        .images = {{.image = source, .usage = rg::Usage::ComputeRead},
                                   {.image = specular,
                                    .usage = rg::Usage::ComputeWrite,
                                    .range = cube_level(level)}},
                        .execute = [this, images, level](rhi::CommandList& cmd) {
                            dispatch_prefilter(cmd, prefilter_pipeline_, images.source_cube,
                                               images.source_face, images.specular, level);
                        }});
    }
}

} // namespace aurore::scene_renderer
