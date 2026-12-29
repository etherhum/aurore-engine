// atmosphere_check - 0035:T001a, T002a and T002b (ADR-0033 sections 1, 3 and 4) real-GPU check of
// the atmosphere lookups. The scene renderer builds the transmittance and multiple-scattering
// lookups and the per-frame aerial-perspective volume in-frame for a sky
// (SceneRenderer::add_passes); a full-screen pass copies the lookups of the renderer's frame
// block (SceneRenderer::frame_block) or one slice of the volume into an R32G32_UINT target as raw
// float bits,
// which are read back texel by texel (Device::read_image_pixel_uint2_sync) and compared with the
// CPU reference of engine/lighting (the test oracle): the volume along sampled camera rays, for the
// frame's camera and sun. Two sky settings are checked in turn, so the second one also proves the
// rebuild on change. Validation is on. Exits 0 when every compared texel is within the tolerances
// below, 1 otherwise (each failure is logged). 0035:T002b adds the GPU diffuse projection of a
// known cube against the CPU projection, read back as the frame block's environment_diffuse, and
// the renderer's own sky environment end to end. 0036:T002
// adds the frame block's integrated fog volume along sampled camera rays against the CPU
// reference of engine/lighting/fog (each froxel's medium lit by the frame's sun and the sky's
// ambient, integrated front to back), for a height fog under the Earth sky. 0036:T002b adds a point
// lamp to that check: the injection reads it from the clusters of the light-culling pass, so the
// comparison also proves the froxel-to-cluster lookup. 0055:T002 adds a dusk with a moon: the
// layers of the sky view for both sources and the volume that adds them up.
#include <aurore/core/light_units.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>
#include <aurore/gpu_layouts/demo.hpp>
#include <aurore/lighting/atmosphere.hpp>
#include <aurore/lighting/environment.hpp>
#include <aurore/lighting/fog.hpp>
#include <aurore/lighting/night_sky.hpp>
#include <aurore/platform/application.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/matrix.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec4.hpp>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

using aurore::platform::Application;
using aurore::platform::WindowDesc;
namespace rhi = aurore::rhi;
namespace lighting = aurore::lighting;
namespace render_graph = aurore::render_graph;
namespace scene_renderer = aurore::scene_renderer;
namespace shader_system = aurore::shader_system;

namespace {

using CheckPushConstants = aurore::gpu_layouts::AtmosphereCheckPushConstants;

// Tolerances (recorded in the 0035:T001a evidence): the transmittance pass runs the same 40-step
// march as the reference, so only float evaluation and half-float storage separate them; the
// multiple-scattering pass reads the sun's transmittance from the bilinear lookup where the
// reference marches it.
constexpr float kTransmittanceAbsolute = 2e-3F;
constexpr float kTransmittanceRelative = 2e-3F;
constexpr float kMultiScatteringAbsolute = 1e-5F;
constexpr float kMultiScatteringRelative = 3e-2F;
constexpr std::uint32_t kReferenceTransmittanceSteps = 400;
// The aerial-perspective volume (0035:T002a, recorded in its evidence): like the sky view, the GPU
// reads the sun's transmittance and the multiple scattering from the bilinear lookups where the
// reference marches the first and tabulates the second.
constexpr float kAerialInscatterAbsolute = 1e-5F;
constexpr float kAerialInscatterRelative = 3e-2F;
constexpr float kAerialTransmittanceAbsolute = 2e-3F;
// With a sun 9 degrees down the multiple scattering is 5 to 25 steps of a half float (6e-8), and a
// GPU may cut off or round the last one.
constexpr float kDuskRelative = 0.2F;
// The sky view of a dusk (0055:T002), whose texels are scaled to the range of a day's.
constexpr float kSkyAbsolute = 3e-4F;
constexpr float kSkyRelative = 3e-2F;
// The integrated fog volume (0036:T002, recorded in its evidence): the injected medium is stored in
// RGBA16F (about 5e-4 relative) before the integration, which the reference does in float from the
// exact medium; the integrated in-scattering is stored in RGBA16F again.
constexpr float kFogInscatterAbsolute = 1e-6F;
constexpr float kFogInscatterRelative = 5e-3F;
constexpr float kFogTransmittanceAbsolute = 2e-3F;

struct Targets {
    rhi::ImageHandle color{};
    rhi::ImageHandle depth{};
    rhi::ImageHandle bits{};
};

struct ErrorStats {
    float max_absolute = 0.0F;
    float max_relative = 0.0F; // relative to the reference, where it is above the absolute bound
    std::uint32_t compared = 0;
    std::uint32_t failures = 0;

    void add(float gpu, float reference, float absolute_bound, float relative_bound,
             const char* what, std::uint32_t x, std::uint32_t y, int channel) {
        const float error = std::abs(gpu - reference);
        max_absolute = std::max(max_absolute, error);
        if (std::abs(reference) > absolute_bound) {
            max_relative = std::max(max_relative, error / std::abs(reference));
        }
        ++compared;
        if (!std::isfinite(gpu) || error > absolute_bound + relative_bound * std::abs(reference)) {
            ++failures;
            AURORE_LOG_ERROR("Sample",
                             "atmosphere_check: {} texel ({}, {}) channel {}: GPU {} vs "
                             "reference {}",
                             what, x, y, channel, gpu, reference);
        }
    }
};

} // namespace

int main() {
    aurore::core::Log::init();
    AURORE_LOG_INFO("Sample", "Starting Aurore atmosphere_check (0035:T001a, T002a, T002b).");

    WindowDesc win_desc;
    win_desc.width = 320;
    win_desc.height = 200;
    win_desc.title = "Aurore - atmosphere lookup check (0035:T001a, T002a, T002b)";
    Application app(win_desc);

    rhi::DeviceDesc device_desc{};
    device_desc.window = app.window().native_window();
    device_desc.width = app.window().pixel_size().width;
    device_desc.height = app.window().pixel_size().height;
    device_desc.enable_validation = true;
    auto device = rhi::Device::create(device_desc);

    int exit_code = 0;
    {
        scene_renderer::SceneRendererDesc renderer_desc;
        // The fog's point lights are read from the culling pass's clusters (0036:T002b).
        renderer_desc.light_culling = true;
        renderer_desc.atmosphere = true;
        scene_renderer::SceneRenderer renderer(*device, renderer_desc);
        render_graph::TransientPool transient_pool(*device);

        shader_system::ShaderLibrary shaders(aurore::core::path_from_utf8(AURORE_SHADERS_DIR),
                                             device->capabilities().shader_format);
        rhi::GraphicsPipelineDesc check_desc{};
        check_desc.vertex_shader = shaders.load("environment_background.vert");
        check_desc.fragment_shader = shaders.load("atmosphere_check.frag");
        check_desc.topology = rhi::PrimitiveTopology::TriangleList;
        check_desc.cull_mode = rhi::CullMode::None;
        check_desc.depth_test_enable = false;
        check_desc.depth_write_enable = false;
        check_desc.depth_attachment_format = rhi::Format::D32_SFLOAT;
        check_desc.color_attachment_format = rhi::Format::R8G8B8A8_UNORM;
        check_desc.auxiliary_color_attachment_format = rhi::Format::R32G32_UINT;
        check_desc.push_constant_size = sizeof(CheckPushConstants);
        const rhi::PipelineHandle check_pipeline = device->create_graphics_pipeline(check_desc);

        Targets targets;
        const auto make_image = [&](rhi::Format format, rhi::ImageUsage usage) {
            rhi::ImageDesc desc{};
            desc.width = lighting::kAtmosphereTransmittanceWidth;
            desc.height = lighting::kAtmosphereTransmittanceHeight;
            desc.format = format;
            desc.usage = usage;
            return device->create_image(desc);
        };
        targets.color = make_image(rhi::Format::R8G8B8A8_UNORM, rhi::ImageUsage::ColorAttachment);
        targets.depth =
            make_image(rhi::Format::D32_SFLOAT, rhi::ImageUsage::DepthStencilAttachment);
        targets.bits = make_image(rhi::Format::R32G32_UINT,
                                  rhi::ImageUsage::ColorAttachment | rhi::ImageUsage::TransferSrc);

        // One frame: the renderer's prepasses (the lookups, rebuilt when the medium changed), then
        // the copy of one lookup's channel pair into the bits target.
        // The frame's camera (1.5 m above the ground, looking slightly down) and sun: the
        // aerial-perspective volume follows them.
        aurore::core::Camera camera;
        camera.position = {0.0F, 1.5F, 6.0F};
        camera.target = {0.5F, 1.0F, 0.0F};
        camera.aspect = 1.0F;
        lighting::LightData sun{};
        sun.type = static_cast<std::uint32_t>(lighting::LightType::Directional);
        const glm::vec3 travel = glm::normalize(glm::vec3(0.6F, -0.35F, 0.4F));
        sun.position_or_direction[0] = travel.x;
        sun.position_or_direction[1] = travel.y;
        sun.position_or_direction[2] = travel.z;
        sun.color[0] = sun.color[1] = sun.color[2] = 1.0F;
        sun.intensity = 100000.0F;
        // The frame's lights: the sun, and the fog check's lamp while it runs (0036:T002b).
        std::vector<lighting::LightData> frame_lights = {sun};

        bool aerial_applied = false;
        // `settings` null: a frame without a sky, lit by `environment`. A valid `diffuse` takes the
        // place of the frame block's environment_diffuse. `fog` (0036:T002):
        // the frame's fog, unshadowed (no caster, and the comparison beyond a cascade's depth
        // range is not the reference's concern), so every froxel sees the sun.
        const lighting::FogSettings* fog = nullptr;
        const lighting::NightSky* night = nullptr;
        scene_renderer::EnvironmentFrame environment{};
        rhi::BufferHandle diffuse{};
        // 0036:T002a: every fog frame resets the temporal history, so the volume a frame copies is
        // that frame's injection alone, sampled at that frame's slice jitter (logged here) with the
        // noise drifted to a fixed time.
        std::vector<float> fog_jitters;
        constexpr double kFogCheckTime = 37.25; // s
        const auto render_copy = [&](const lighting::AtmosphereSettings* settings,
                                     const CheckPushConstants& push) -> bool {
            scene_renderer::FrameInput input;
            input.camera = camera;
            input.render_width = 64;
            input.render_height = 64;
            input.lights = frame_lights;
            input.environment = environment;
            input.atmosphere = settings;
            input.night = night;
            input.fog = fog;
            input.shadows_enabled = fog == nullptr;
            input.reset_fog_history = true;
            input.time_seconds = fog != nullptr ? kFogCheckTime : 0.0; // it drifts from its start
            renderer.begin_frame(input);
            if (fog != nullptr) {
                fog_jitters.push_back(renderer.frame_stats().fog_jitter);
            }
            const bool rebuild = renderer.frame_stats().atmosphere_rebuild;
            aerial_applied = renderer.frame_stats().aerial_perspective_active;
            for (int attempt = 0; attempt < 10; ++attempt) {
                app.window().pump_events();
                const bool rendered = device->render_frame([&](rhi::CommandList& cmd) {
                    // Nothing reads the view's output, so the graph drops its scene and post
                    // passes.
                    transient_pool.begin_frame();
                    render_graph::RenderGraph prepasses(transient_pool);
                    renderer.add_passes(prepasses,
                                        {.color = prepasses.create_image(
                                             "unused", {.width = input.render_width,
                                                        .height = input.render_height,
                                                        .format = rhi::Format::R8G8B8A8_SRGB})});
                    prepasses.compile();
                    prepasses.execute(cmd);
                    const std::span<const rhi::BindGroupResource> shared = renderer.frame_block();
                    std::vector<rhi::BindGroupResource> frame(shared.begin(), shared.end());
                    for (rhi::BindGroupResource& resource : frame) {
                        if (diffuse.valid() && resource.name == "environment_diffuse") {
                            resource.value = rhi::BufferRange{.buffer = diffuse};
                        }
                    }
                    // Each frame replaces the targets, and the readback expects the bits where
                    // the pass leaves them.
                    render_graph::RenderGraph copy(transient_pool);
                    const auto target = [&](const char* name, rhi::ImageHandle image,
                                            rhi::ResourceState state) {
                        return copy.import_image(name, {.image = image, .final_state = state});
                    };
                    copy.add_pass(
                        {.name = "Copy",
                         .color = {{.image = target("color", targets.color,
                                                    rhi::ResourceState::ColorAttachmentWrite)}},
                         .auxiliary = {{.image = target("bits", targets.bits,
                                                        rhi::ResourceState::ColorAttachmentWrite)}},
                         .depth = {{.image = target("depth", targets.depth,
                                                    rhi::ResourceState::DepthAttachmentWrite)}},
                         .execute = [&](rhi::CommandList& list) {
                             list.bind_pipeline(check_pipeline);
                             list.bind_group(check_pipeline, "frame", frame);
                             list.push_constants(check_pipeline, &push, sizeof(push));
                             list.draw(3);
                         }});
                    // The swapchain image is cleared so every presented image is defined.
                    copy.add_pass({.name = "Clear",
                                   .color = {{.image = copy.import_swapchain_image(),
                                              .clear = {0.0F, 0.0F, 0.0F, 1.0F}}}});
                    copy.compile();
                    copy.execute(cmd);
                });
                if (rendered) {
                    device->wait_idle();
                    return rebuild;
                }
            }
            throw std::runtime_error("atmosphere_check: the frame could not be rendered");
        };

        // The four floats of every texel of a lookup, two passes (rg then ba).
        const auto read_lookup = [&](const lighting::AtmosphereSettings* settings,
                                     std::uint32_t lookup, std::uint32_t width,
                                     std::uint32_t height, const std::vector<std::uint32_t>& xs,
                                     const std::vector<std::uint32_t>& ys, bool& rebuilt,
                                     std::uint32_t depth = 1, std::uint32_t slice = 0) {
            std::vector<std::array<float, 4>> texels(xs.size() * ys.size());
            for (std::uint32_t pair = 0; pair < 2; ++pair) {
                rebuilt = render_copy(settings, {.lookup = lookup,
                                                 .channel_pair = pair,
                                                 .width = width,
                                                 .height = height,
                                                 .depth = depth,
                                                 .slice = slice}) ||
                          rebuilt;
                for (std::size_t j = 0; j < ys.size(); ++j) {
                    for (std::size_t i = 0; i < xs.size(); ++i) {
                        const std::optional<std::array<std::uint32_t, 2>> bits =
                            device->read_image_pixel_uint2_sync(targets.bits, xs[i], ys[j]);
                        if (!bits) {
                            throw std::runtime_error("atmosphere_check: readback refused");
                        }
                        auto& texel = texels[j * xs.size() + i];
                        texel[pair * 2] = std::bit_cast<float>((*bits)[0]);
                        texel[pair * 2 + 1] = std::bit_cast<float>((*bits)[1]);
                    }
                }
            }
            return texels;
        };

        // 0035:T002b: the GPU diffuse projection (environment_diffuse_projection.comp.slang, the
        // job the sky environment runs) of a known cube level against the CPU projection of the
        // same half-float texels, read back as the diffuse coefficients of a frame whose block
        // names the job's buffer.
        const std::vector<std::uint32_t> sh_xs = {0, 1, 2, 3, 4, 5, 6, 7, 8};
        const std::vector<std::uint32_t> sh_ys = {0};
        {
            constexpr std::uint32_t kFace = 32;
            std::vector<float> rgb(static_cast<std::size_t>(6) * kFace * kFace * 3);
            std::vector<std::byte> packed(static_cast<std::size_t>(6) * kFace * kFace * 8);
            std::size_t texel = 0;
            for (std::uint32_t face = 0; face < 6; ++face) {
                for (std::uint32_t y = 0; y < kFace; ++y) {
                    for (std::uint32_t x = 0; x < kFace; ++x, ++texel) {
                        const glm::vec3 d = lighting::cube_face_direction(
                            face, (static_cast<float>(x) + 0.5F) / kFace,
                            (static_cast<float>(y) + 0.5F) / kFace);
                        const float up = std::max(d.y, 0.0F);
                        const float value[4] = {500.0F + 3000.0F * up, 800.0F + 5000.0F * up * up,
                                                2500.0F + 1500.0F * d.x + 1000.0F * up, 1.0F};
                        for (std::size_t c = 0; c < 4; ++c) {
                            const std::uint16_t half = lighting::float_to_half_bits(value[c]);
                            if (c < 3) {
                                rgb[texel * 3 + c] = lighting::half_bits_to_float(half);
                            }
                            packed[texel * 8 + c * 2] = static_cast<std::byte>(half & 0xFFU);
                            packed[texel * 8 + c * 2 + 1] = static_cast<std::byte>(half >> 8U);
                        }
                    }
                }
            }
            const rhi::ImageHandle cube = device->create_sampled_image(
                {.width = kFace, .height = kFace, .array_layers = 6, .cube = true}, packed);
            const rhi::BufferHandle coefficients =
                device->create_buffer({.size = lighting::kEnvironmentDiffuseShSize,
                                       .usage = rhi::BufferUsage::StorageBuffer});
            rhi::ComputePipelineDesc projection_desc{};
            projection_desc.compute_shader = shaders.load("environment_diffuse_projection.comp");
            projection_desc.push_constant_size = 16;
            const rhi::PipelineHandle projection = device->create_compute_pipeline(projection_desc);
            const struct {
                std::uint32_t face_size;
                float lod;
                std::uint32_t _pad[2];
            } push{kFace, 0.0F, {0, 0}};
            const bool projected = device->run_compute_job([&](rhi::CommandList& cmd) {
                render_graph::RenderGraph graph(transient_pool);
                const render_graph::GraphImageHandle source =
                    graph.import_image("cube", {.image = cube,
                                                .initial_state = rhi::ResourceState::ShaderReadOnly,
                                                .array_layers = 6});
                graph.add_pass(
                    {.name = "Diffuse projection",
                     .kind = render_graph::PassKind::Compute,
                     .images = {{.image = source, .usage = render_graph::Usage::ComputeRead}},
                     .never_cull = true, // the job hands its buffer on itself
                     .execute = [&](rhi::CommandList& list) {
                         list.bind_pipeline(projection);
                         list.bind_group(
                             projection, "pass",
                             {{"source", rhi::SampledTextureView{.image = cube}},
                              {"coefficients", rhi::BufferRange{.buffer = coefficients}},
                              {"linear_clamp", rhi::StaticSampler::LinearClamp}});
                         list.push_constants(projection, &push, sizeof(push));
                         list.dispatch(1, 1, 1);
                     }});
                graph.compile();
                graph.execute(cmd);
            });
            // An image environment with known coefficients of its own, which the buffer's replace.
            lighting::EnvironmentParams own = lighting::make_environment_params({}, 1);
            for (auto& coefficient : own.diffuse_sh) {
                coefficient[0] = coefficient[1] = coefficient[2] = 7.0F;
            }
            lighting::EnvironmentMap map(*device, cube, own);
            constexpr rhi::SampledImageDesc kPixel{.width = 1, .height = 1};
            const std::vector<std::byte> black(rhi::sampled_image_data_bytes(kPixel));
            const rhi::ImageHandle brdf = device->create_sampled_image(kPixel, black);
            environment = {.map = &map, .brdf_lookup = brdf};
            diffuse = coefficients;
            bool unused = false;
            const auto gpu = read_lookup(nullptr, 3, 9, 1, sh_xs, sh_ys, unused);
            const lighting::DiffuseSh reference = lighting::project_cube_diffuse_sh(rgb, kFace);
            ErrorStats sh_stats;
            const float scale = std::max({std::abs(reference.coefficients[0][0]),
                                          std::abs(reference.coefficients[0][1]),
                                          std::abs(reference.coefficients[0][2])});
            for (std::uint32_t i = 0; i < 9; ++i) {
                for (int c = 0; c < 3; ++c) {
                    sh_stats.add(gpu[i][c], reference.coefficients[i][static_cast<std::size_t>(c)],
                                 1e-5F * scale, 1e-4F, "diffuse coefficient", i, 0, c);
                }
                sh_stats.add(gpu[i][3], 0.0F, 0.0F, 0.0F, "diffuse coefficient alpha", i, 0, 3);
            }
            AURORE_LOG_INFO("Sample",
                            "atmosphere_check [diffuse projection]: job {}; {} values of a {} px "
                            "cube against the CPU projection (c0 = {:.6g} {:.6g} {:.6g}), max abs "
                            "error {:.3g}, max rel error {:.3g}; failures {}",
                            projected ? "ran" : "REFUSED", sh_stats.compared, kFace,
                            reference.coefficients[0][0], reference.coefficients[0][1],
                            reference.coefficients[0][2], sh_stats.max_absolute,
                            sh_stats.max_relative, sh_stats.failures);
            if (!projected || sh_stats.failures != 0) {
                exit_code = 1;
            }
            // Without the buffer the frame reads the coefficients of the environment's own record.
            diffuse = {};
            const auto restored = read_lookup(nullptr, 3, 9, 1, sh_xs, sh_ys, unused);
            const bool own_read = std::all_of(restored.begin(), restored.end(), [](const auto& t) {
                return t[0] == 7.0F && t[1] == 7.0F && t[2] == 7.0F;
            });
            AURORE_LOG_INFO("Sample",
                            "atmosphere_check [diffuse projection]: the environment's own "
                            "coefficients are read "
                            "without the buffer: {}",
                            own_read ? "yes" : "no");
            if (!own_read) {
                exit_code = 1;
            }
            device->wait_idle();
            device->destroy_pipeline(projection);
            device->destroy_buffer(coefficients);
            device->destroy_image(brdf);
            environment = {}; // `map` destroys the cube
        }

        const std::vector<std::uint32_t> transmittance_xs = {
            0, 17, 34, 51, 68, 85, 102, 119, 136, 153, 170, 187, 204, 221, 238, 255};
        const std::vector<std::uint32_t> transmittance_ys = {0, 9, 18, 27, 36, 45, 54, 63};
        const std::vector<std::uint32_t> multi_xs = {0, 4, 9, 13, 18, 22, 27, 31};
        const std::vector<std::uint32_t> multi_ys = {0, 4, 9, 13, 18, 22, 27, 31};
        const std::vector<std::uint32_t> aerial_xs = {0, 10, 21, 31};
        const std::vector<std::uint32_t> aerial_ys = {0, 15, 31};
        const std::vector<std::uint32_t> aerial_slices = {0, 3, 8, 15, 23, 31};

        struct Config {
            const char* name;
            lighting::AtmosphereSettings settings;
            const lighting::NightSky* night = nullptr;
            glm::vec3 to_sun{0.0F}; // zero for the sun above
        };
        const lighting::NightSky dusk_moon{.to_moon = glm::normalize(glm::vec3(0.5F, 0.6F, -0.4F))};
        const Config configs[] = {
            {"earth defaults", {}},
            {"aerosol 3, albedo 0.3",
             {.aerosol_density = 3.0F, .ground_albedo = {0.3F, 0.3F, 0.3F}}},
            // The sun 9 degrees below the horizon, where its light and the moon's are alike.
            {"dusk with a moon",
             {.aerosol_density = 2.0F},
             &dusk_moon,
             {std::cos(glm::radians(9.0F)), -std::sin(glm::radians(9.0F)), 0.0F}},
        };
        const lighting::LightData day_sun = sun;
        for (const Config& config : configs) {
            night = config.night;
            sun = day_sun;
            if (night != nullptr) {
                sun.position_or_direction[0] = -config.to_sun.x;
                sun.position_or_direction[1] = -config.to_sun.y;
                sun.position_or_direction[2] = -config.to_sun.z;
            }
            frame_lights = {sun};
            const lighting::AtmosphereParams params =
                lighting::make_atmosphere_params(config.settings);
            bool rebuilt = false;
            const auto transmittance =
                read_lookup(&config.settings, 0, lighting::kAtmosphereTransmittanceWidth,
                            lighting::kAtmosphereTransmittanceHeight, transmittance_xs,
                            transmittance_ys, rebuilt);
            const auto multi =
                read_lookup(&config.settings, 1, lighting::kAtmosphereMultiScatteringSize,
                            lighting::kAtmosphereMultiScatteringSize, multi_xs, multi_ys, rebuilt);

            ErrorStats transmittance_stats;
            float converged_max = 0.0F;
            for (std::size_t j = 0; j < transmittance_ys.size(); ++j) {
                for (std::size_t i = 0; i < transmittance_xs.size(); ++i) {
                    const std::uint32_t x = transmittance_xs[i];
                    const std::uint32_t y = transmittance_ys[j];
                    const glm::vec3 reference =
                        lighting::reference_transmittance_texel(params, x, y);
                    const glm::vec3 converged =
                        lighting::reference_transmittance_texel(params, x, y, 4000);
                    const auto& gpu = transmittance[j * transmittance_xs.size() + i];
                    for (int c = 0; c < 3; ++c) {
                        transmittance_stats.add(gpu[c], reference[c], kTransmittanceAbsolute,
                                                kTransmittanceRelative, "transmittance", x, y, c);
                        converged_max = std::max(converged_max, std::abs(gpu[c] - converged[c]));
                    }
                    transmittance_stats.add(gpu[3], 1.0F, kTransmittanceAbsolute, 0.0F,
                                            "transmittance alpha", x, y, 3);
                }
            }

            ErrorStats multi_stats;
            float largest = 0.0F;
            for (std::size_t j = 0; j < multi_ys.size(); ++j) {
                for (std::size_t i = 0; i < multi_xs.size(); ++i) {
                    const std::uint32_t x = multi_xs[i];
                    const std::uint32_t y = multi_ys[j];
                    const glm::vec2 mu_alt = lighting::multi_scattering_mu_s_altitude(params, x, y);
                    const glm::vec3 reference = lighting::reference_multi_scattering(
                        params, mu_alt.x, mu_alt.y, kReferenceTransmittanceSteps);
                    const auto& gpu = multi[j * multi_xs.size() + i];
                    for (int c = 0; c < 3; ++c) {
                        multi_stats.add(gpu[c], reference[c], kMultiScatteringAbsolute,
                                        kMultiScatteringRelative, "multiple scattering", x, y, c);
                        largest = std::max(largest, reference[c]);
                    }
                }
            }

            // The aerial-perspective volume along sampled camera rays: the frame's record (the
            // coupling the renderer ran) and the ray basis it dispatched with.
            ErrorStats aerial_stats;
            bool aerial_bound = true;
            float largest_inscatter = 0.0F;
            float smallest_transmittance = 1.0F;
            {
                lighting::AtmosphereParams frame_params = params;
                scene_renderer::LightSet lights =
                    scene_renderer::prepare_lights(std::span(&sun, 1));
                static_cast<void>(scene_renderer::couple_sun_to_atmosphere(lights, frame_params,
                                                                           camera.position, night));
                const scene_renderer::BackgroundBasis basis =
                    scene_renderer::background_basis(camera);
                const lighting::MultiScatteringTable table =
                    lighting::build_reference_multi_scattering(
                        frame_params, lighting::kAtmosphereTransmittanceSteps);
                for (std::uint32_t source = 0; night != nullptr && source < 2; ++source) {
                    const std::vector<std::uint32_t> sky_xs = {0, 40, 95, 150, 191};
                    const std::vector<std::uint32_t> sky_ys = {0, 25, 45, 53, 60};
                    const auto sky = read_lookup(
                        &config.settings, 5, lighting::kAtmosphereSkyViewWidth,
                        lighting::kAtmosphereSkyViewHeight, sky_xs, sky_ys, rebuilt, 2, source);
                    ErrorStats sky_stats;
                    float brightest = 0.0F;
                    for (std::size_t i = 0; i < sky.size(); ++i) {
                        const std::uint32_t x = sky_xs[i % sky_xs.size()];
                        const std::uint32_t y = sky_ys[i / sky_xs.size()];
                        const glm::vec3 reference = lighting::reference_sky_view_texel(
                            frame_params, x, y, renderer.quality().sky.view_steps,
                            kReferenceTransmittanceSteps, &table, source);
                        for (int c = 0; c < 3; ++c) {
                            sky_stats.add(sky[i][c], reference[c], kSkyAbsolute, kSkyRelative,
                                          "sky view", x, y + (1000 * source), c);
                            brightest = std::max(brightest, reference[c]);
                        }
                    }
                    AURORE_LOG_INFO("Sample",
                                    "atmosphere_check [{}]: sky view of source {}, {} values "
                                    "(largest {:.3g}), max abs error {:.3g}, max rel error {:.3g}; "
                                    "failures {}",
                                    config.name, source, sky_stats.compared, brightest,
                                    sky_stats.max_absolute, sky_stats.max_relative,
                                    sky_stats.failures);
                    if (sky_stats.failures != 0 || brightest < 1e-3F) {
                        exit_code = 1;
                    }
                }
                std::vector<std::vector<glm::vec4>> columns;
                for (const std::uint32_t y : aerial_ys) {
                    for (const std::uint32_t x : aerial_xs) {
                        columns.push_back(lighting::reference_aerial_perspective_column(
                            frame_params,
                            lighting::aerial_perspective_ray(basis.forward, basis.right_scaled,
                                                             basis.up_scaled, x, y),
                            kReferenceTransmittanceSteps, &table));
                    }
                }
                for (const std::uint32_t slice : aerial_slices) {
                    const auto volume = read_lookup(
                        &config.settings, 2, lighting::kAtmosphereAerialPerspectiveSize,
                        lighting::kAtmosphereAerialPerspectiveSize, aerial_xs, aerial_ys, rebuilt,
                        lighting::kAtmosphereAerialPerspectiveSize, slice);
                    aerial_bound = aerial_bound && aerial_applied;
                    for (std::size_t j = 0; j < aerial_ys.size(); ++j) {
                        for (std::size_t i = 0; i < aerial_xs.size(); ++i) {
                            const glm::vec4& reference = columns[j * aerial_xs.size() + i][slice];
                            const auto& gpu = volume[j * aerial_xs.size() + i];
                            for (int c = 0; c < 3; ++c) {
                                aerial_stats.add(gpu[c], reference[c], kAerialInscatterAbsolute,
                                                 night != nullptr ? kDuskRelative
                                                                  : kAerialInscatterRelative,
                                                 "aerial perspective", aerial_xs[i],
                                                 aerial_ys[j] + 100 * slice, c);
                                largest_inscatter = std::max(largest_inscatter, reference[c]);
                            }
                            aerial_stats.add(gpu[3], reference.w, kAerialTransmittanceAbsolute,
                                             0.0F, "aerial transmittance", aerial_xs[i],
                                             aerial_ys[j] + 100 * slice, 3);
                            smallest_transmittance = std::min(smallest_transmittance, reference.w);
                        }
                    }
                }
            }

            AURORE_LOG_INFO("Sample",
                            "atmosphere_check [{}]: aerial perspective {} values (largest "
                            "in-scattering {:.3g}, smallest transmittance {:.3g}), max abs error "
                            "{:.3g}, max rel error {:.3g}; applied by the lit shader on every "
                            "read frame: {}; failures {}",
                            config.name, aerial_stats.compared, largest_inscatter,
                            smallest_transmittance, aerial_stats.max_absolute,
                            aerial_stats.max_relative, aerial_bound ? "yes" : "no",
                            aerial_stats.failures);
            if (!aerial_bound || aerial_stats.failures != 0) {
                exit_code = 1;
            }
            AURORE_LOG_INFO("Sample",
                            "atmosphere_check [{}]: lookups rebuilt this configuration: {}; "
                            "transmittance {} values, max abs error {:.3g}, max rel error {:.3g} "
                            "(vs a 4000-step march: max abs {:.3g}); multiple scattering {} "
                            "values (largest {:.3g}), max abs error {:.3g}, max rel error {:.3g}; "
                            "failures {}",
                            config.name, rebuilt ? "yes" : "no", transmittance_stats.compared,
                            transmittance_stats.max_absolute, transmittance_stats.max_relative,
                            converged_max, multi_stats.compared, largest, multi_stats.max_absolute,
                            multi_stats.max_relative,
                            transmittance_stats.failures + multi_stats.failures);
            if (!rebuilt || transmittance_stats.failures + multi_stats.failures != 0) {
                exit_code = 1;
            }
        }

        night = nullptr;
        sun = day_sun;
        frame_lights = {sun};

        // 0035:T002b end to end: the renderer's own sky environment for the Earth defaults, built
        // from a frame's sky view on the frame after it and lit with the GPU coefficients.
        {
            const lighting::AtmosphereSettings earth{};
            bool unused = false;
            // An earlier configuration's rebuild, then this one's, each a step per frame.
            for (int frame = 0; frame < 16; ++frame) {
                (void)render_copy(&earth,
                                  {.lookup = 3, .channel_pair = 0, .width = 9, .height = 1});
            }
            const bool sky_lit = renderer.frame_stats().sky_environment_active;
            const auto sky_sh = read_lookup(&earth, 3, 9, 1, sh_xs, sh_ys, unused);
            const auto& c0 = sky_sh[0];
            const bool plausible = std::isfinite(c0[0]) && std::isfinite(c0[1]) &&
                                   std::isfinite(c0[2]) && c0[0] > 0.0F && c0[2] > c0[0];
            AURORE_LOG_INFO("Sample",
                            "atmosphere_check [sky environment]: lit by the sky: {}; ambient c0 = "
                            "{:.6g} {:.6g} {:.6g} (finite, positive, bluer than red: {})",
                            sky_lit ? "yes" : "no", c0[0], c0[1], c0[2], plausible ? "yes" : "no");
            if (!sky_lit || !plausible) {
                exit_code = 1;
            }

            // 0036:T002: the integrated fog volume under the same sky and sun. The first fog frame
            // writes the volume, the next ones bind it and rewrite it before the copy samples it.
            const lighting::FogSettings fog_settings{.density = 0.03F,
                                                     .base_height = 0.0F,
                                                     .height_falloff = 0.2F,
                                                     .albedo = {0.9F, 0.85F, 0.8F},
                                                     .anisotropy = 0.5F,
                                                     .volumetric_distance = 100.0F};
            fog = &fog_settings;
            // A bright lamp on the central ray, 3 m from the camera, whose range covers only part
            // of the volume: a wrong cluster lookup would drop it from sampled froxels.
            lighting::LightData lamp{};
            lamp.type = static_cast<std::uint32_t>(lighting::LightType::Point);
            const glm::vec3 lamp_position =
                camera.position + (3.0F * glm::normalize(camera.target - camera.position));
            lamp.position_or_direction[0] = lamp_position.x;
            lamp.position_or_direction[1] = lamp_position.y;
            lamp.position_or_direction[2] = lamp_position.z;
            lamp.range = 8.0F;
            lamp.color[0] = 1.0F;
            lamp.color[1] = 0.6F;
            lamp.color[2] = 0.3F;
            lamp.intensity = 200000.0F; // cd
            frame_lights.push_back(lamp);
            (void)render_copy(&earth, {.lookup = 3, .channel_pair = 0, .width = 9, .height = 1});
            const auto fog_sh = read_lookup(&earth, 3, 9, 1, sh_xs, sh_ys, unused);
            const bool fog_bound = renderer.frame_stats().fog_volume_bound &&
                                   renderer.frame_stats().fog_volume_recorded;
            const std::uint32_t volume_edge = 64 / lighting::kFogVolumeTileSize;
            const lighting::FogParams fog_params = lighting::make_fog_params(fog_settings);
            const std::vector<std::uint32_t> fog_xs = {0, 3, 7};
            const std::vector<std::uint32_t> fog_ys = {0, 4, 7};
            const std::vector<std::uint32_t> fog_slices = {0, 1, 10, 40, 80, 127};

            // The reference: the frame's sun after the sky's attenuation, the sky's mean radiance
            // (the coefficients' constant term read back above, intensity 1 for the sky's
            // environment), the default exposure, the columns through the volume's texel centres.
            lighting::AtmosphereParams sky_params = lighting::make_atmosphere_params(earth);
            scene_renderer::LightSet lights = scene_renderer::prepare_lights(std::span(&sun, 1));
            static_cast<void>(
                scene_renderer::couple_sun_to_atmosphere(lights, sky_params, camera.position));
            const lighting::LightData& frame_sun = lights.lights[0];
            const glm::vec3 sun_illuminance =
                glm::vec3(frame_sun.color[0], frame_sun.color[1], frame_sun.color[2]) *
                frame_sun.intensity;
            const glm::vec3 sun_travel = glm::normalize(
                glm::vec3(frame_sun.position_or_direction[0], frame_sun.position_or_direction[1],
                          frame_sun.position_or_direction[2]));
            const glm::vec3 ambient =
                glm::max(glm::vec3(fog_sh[0][0], fog_sh[0][1], fog_sh[0][2]), glm::vec3(0.0F));
            const float exposure = aurore::core::exposure_from_ev100(aurore::core::kDefaultEv100);
            const glm::mat4 inverse_view_projection = glm::inverse(camera.view_projection());
            const glm::vec3 noise_offset(
                lighting::fog_noise_drift_after(glm::dvec3(0.0), fog_settings, kFogCheckTime));
            // The columns of one frame's volume at slice jitter `jitter`, the noise included, with
            // or without the lamp.
            const auto fog_reference = [&](float jitter, bool with_lamp) {
                std::vector<std::vector<glm::vec4>> columns;
                for (const std::uint32_t y : fog_ys) {
                    for (const std::uint32_t x : fog_xs) {
                        const glm::vec2 ndc =
                            ((glm::vec2(static_cast<float>(x), static_cast<float>(y)) + 0.5F) /
                             static_cast<float>(volume_edge)) *
                                2.0F -
                            1.0F;
                        const glm::vec4 point =
                            inverse_view_projection * glm::vec4(ndc, 0.5F, 1.0F);
                        const glm::vec3 direction =
                            glm::normalize((glm::vec3(point) / point.w) - camera.position);
                        std::vector<lighting::FogSliceMedium> media;
                        for (std::uint32_t z = 0; z < fog_params.slice_count; ++z) {
                            const glm::vec3 position =
                                camera.position +
                                (direction * lighting::fog_froxel_distance(fog_params, z, jitter));
                            lighting::FogSliceMedium medium = lighting::fog_point_medium(
                                fog_params, position, direction, sun_travel, sun_illuminance, 1.0F,
                                ambient,
                                lighting::fog_density_modulation(fog_params, position,
                                                                 noise_offset),
                                with_lamp ? lighting::fog_light_radiance(fog_params, lamp, position,
                                                                         direction)
                                          : glm::vec3(0.0F));
                            medium.scattered_radiance *= exposure;
                            media.push_back(medium);
                        }
                        columns.push_back(lighting::integrate_fog_column(fog_params, media));
                    }
                }
                return columns;
            };
            ErrorStats fog_stats;
            float largest_fog = 0.0F;
            float smallest_fog_transmittance = 1.0F;
            float largest_lamp_share = 0.0F;
            std::vector<float> checked_jitters;
            for (const std::uint32_t slice : fog_slices) {
                fog_jitters.clear();
                const auto volume = read_lookup(&earth, 4, volume_edge, volume_edge, fog_xs, fog_ys,
                                                unused, lighting::kFogVolumeSliceCount, slice);
                if (fog_jitters.size() != 2) {
                    throw std::runtime_error("atmosphere_check: expected two fog frames per read");
                }
                // The rg pair came from the first frame, the ba pair from the second.
                const auto first = fog_reference(fog_jitters[0], true);
                const auto second = fog_reference(fog_jitters[1], true);
                const auto first_unlit = fog_reference(fog_jitters[0], false);
                checked_jitters.insert(checked_jitters.end(), fog_jitters.begin(),
                                       fog_jitters.end());
                for (std::size_t j = 0; j < fog_ys.size(); ++j) {
                    for (std::size_t i = 0; i < fog_xs.size(); ++i) {
                        const glm::vec4 rg = first[j * fog_xs.size() + i][slice];
                        const glm::vec4 ba = second[j * fog_xs.size() + i][slice];
                        const glm::vec4 reference{rg.x, rg.y, ba.z, ba.w};
                        // The lamp's share of the red in-scattering (the first frame's).
                        const float unlit = first_unlit[j * fog_xs.size() + i][slice].x;
                        if (rg.x > 0.0F) {
                            largest_lamp_share =
                                std::max(largest_lamp_share, (rg.x - unlit) / rg.x);
                        }
                        const auto& gpu = volume[j * fog_xs.size() + i];
                        for (int c = 0; c < 3; ++c) {
                            fog_stats.add(gpu[c], reference[c], kFogInscatterAbsolute,
                                          kFogInscatterRelative, "fog in-scattering", fog_xs[i],
                                          fog_ys[j] + 1000 * slice, c);
                            largest_fog = std::max(largest_fog, reference[c]);
                        }
                        fog_stats.add(gpu[3], reference.w, kFogTransmittanceAbsolute, 0.0F,
                                      "fog transmittance", fog_xs[i], fog_ys[j] + 1000 * slice, 3);
                        smallest_fog_transmittance =
                            std::min(smallest_fog_transmittance, reference.w);
                    }
                }
            }
            std::ranges::sort(checked_jitters);
            const auto distinct_jitters = static_cast<std::size_t>(std::distance(
                checked_jitters.begin(), std::ranges::unique(checked_jitters).begin()));
            const bool fog_sampled = renderer.frame_stats().fog_volume_bound &&
                                     renderer.frame_stats().fog_volume_recorded;
            AURORE_LOG_INFO("Sample",
                            "atmosphere_check [fog volume]: bound and rewritten on the read "
                            "frames: {}; {} values of a {} x {} x {} volume (largest pre-exposed "
                            "in-scattering {:.4g}, smallest transmittance {:.4g}, ambient {:.5g} "
                            "{:.5g} {:.5g}), max abs error {:.3g}, max rel error {:.3g}; "
                            "failures {}; {} distinct slice jitters, noise strength {} drifted "
                            "to t = {} s; the lamp's largest share of a value {:.3g}",
                            fog_bound && fog_sampled ? "yes" : "no", fog_stats.compared,
                            volume_edge, volume_edge, lighting::kFogVolumeSliceCount, largest_fog,
                            smallest_fog_transmittance, ambient.x, ambient.y, ambient.z,
                            fog_stats.max_absolute, fog_stats.max_relative, fog_stats.failures,
                            distinct_jitters, fog_params.noise_strength, kFogCheckTime,
                            largest_lamp_share);
            if (!fog_bound || !fog_sampled || fog_stats.failures != 0 || largest_fog <= 0.0F ||
                distinct_jitters < 2 || largest_lamp_share < 0.1F) {
                exit_code = 1;
            }
            fog = nullptr;
            frame_lights.pop_back();
        }

        device->wait_idle();
        device->destroy_image(targets.color);
        device->destroy_image(targets.depth);
        device->destroy_image(targets.bits);
        device->destroy_pipeline(check_pipeline);
    }
    device->wait_idle();
    AURORE_LOG_INFO("Sample", "atmosphere_check: {}, exiting",
                    exit_code == 0 ? "PASSED" : "FAILED");
    return exit_code;
}
