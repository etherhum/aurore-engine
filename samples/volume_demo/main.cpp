// volume_demo - 0035:T001 (ADR-0033 section 2) Vulkan smoke sample of the RHI volume capabilities:
// - a blocking compute job (Device::run_compute_job) writes a small storage buffer once at start;
// - every frame, two in-frame compute dispatches (CommandList::bind_group) read that buffer and
//   write a time-varying pattern into a 32 x 32 x 32 3D storage image and a 64 x 16 2D storage
//   image;
// - a full-screen fragment pass samples the two images into the swapchain (the 2D one on top, a
//   moving volume slice below).
// The three passes form a render graph, which places their barriers.
// Validation is on. `--frames N` exits cleanly after N rendered frames (0 or absent: until the
// window is closed or Escape is pressed).
#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>
#include <aurore/gpu_layouts/demo.hpp>
#include <aurore/platform/application.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

using aurore::platform::Application;
using aurore::platform::Key;
using aurore::platform::WindowDesc;
namespace render_graph = aurore::render_graph;
namespace rhi = aurore::rhi;
namespace shader_system = aurore::shader_system;

namespace {

constexpr std::uint32_t kVolumeEdge = 32;
constexpr std::uint32_t kSkyWidth = 64;
constexpr std::uint32_t kSkyHeight = 16;
constexpr std::size_t kSeedBufferBytes = 256;

using aurore::gpu_layouts::VolumeDemoPresentPushConstants;
using aurore::gpu_layouts::VolumeDemoSkyPushConstants;
using aurore::gpu_layouts::VolumeDemoVolumePushConstants;

// `--frames N` (N >= 0); anything else is an error.
std::uint64_t parse_frame_limit(int argc, char** argv) {
    std::uint64_t limit = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--frames" && i + 1 < argc) {
            const std::string_view value = argv[++i];
            const auto [end, error] =
                std::from_chars(value.data(), value.data() + value.size(), limit);
            if (error != std::errc{} || end != value.data() + value.size()) {
                throw std::invalid_argument("--frames needs a non-negative integer");
            }
        } else {
            throw std::invalid_argument("usage: volume_demo [--frames N]");
        }
    }
    return limit;
}

} // namespace

int main(int argc, char** argv) {
    aurore::core::Log::init();
    std::uint64_t frame_limit = 0;
    try {
        frame_limit = parse_frame_limit(argc, argv);
    } catch (const std::invalid_argument& error) {
        AURORE_LOG_ERROR("Sample", "volume_demo: {}", error.what());
        return 2;
    }
    AURORE_LOG_INFO("Sample", "Starting Aurore volume_demo (0035:T001), frame limit {}.",
                    frame_limit);

    WindowDesc win_desc;
    win_desc.width = 1280;
    win_desc.height = 720;
    win_desc.title = "Aurore - RHI volume demo (0035:T001)";
    Application app(win_desc);

    rhi::DeviceDesc device_desc{};
    device_desc.window = app.window().native_window();
    device_desc.width = app.window().pixel_size().width;
    device_desc.height = app.window().pixel_size().height;
    device_desc.enable_validation = true;
    auto device = rhi::Device::create(device_desc);

    // Pipelines.
    shader_system::ShaderLibrary shaders(aurore::core::path_from_utf8(AURORE_SHADERS_DIR),
                                         device->capabilities().shader_format);
    rhi::GraphicsPipelineDesc present_desc{};
    present_desc.vertex_shader = shaders.load("environment_background.vert");
    present_desc.fragment_shader = shaders.load("volume_demo.frag");
    present_desc.push_constant_size = sizeof(VolumeDemoPresentPushConstants);
    const rhi::PipelineHandle present_pipeline = device->create_graphics_pipeline(present_desc);
    const rhi::PipelineHandle seed_pipeline =
        device->create_compute_pipeline({.compute_shader = shaders.load("volume_demo_seed.comp")});
    const rhi::PipelineHandle volume_pipeline = device->create_compute_pipeline(
        {.compute_shader = shaders.load("volume_demo_volume.comp"),
         .push_constant_size = sizeof(VolumeDemoVolumePushConstants)});
    const rhi::PipelineHandle sky_pipeline =
        device->create_compute_pipeline({.compute_shader = shaders.load("volume_demo_sky.comp"),
                                         .push_constant_size = sizeof(VolumeDemoSkyPushConstants)});

    // Resources: the seed buffer, the 3D image and the 2D image (both written by compute and
    // sampled by the fragment pass).
    const rhi::BufferHandle seed =
        device->create_buffer({.size = kSeedBufferBytes, .usage = rhi::BufferUsage::StorageBuffer});
    rhi::SampledImageDesc volume_desc{};
    volume_desc.width = kVolumeEdge;
    volume_desc.height = kVolumeEdge;
    volume_desc.depth = kVolumeEdge;
    volume_desc.usage = rhi::ImageUsage::Sampled | rhi::ImageUsage::Storage;
    const rhi::ImageHandle volume = device->create_sampled_image(volume_desc, {});
    rhi::SampledImageDesc sky_desc{};
    sky_desc.width = kSkyWidth;
    sky_desc.height = kSkyHeight;
    sky_desc.usage = rhi::ImageUsage::Sampled | rhi::ImageUsage::Storage;
    const rhi::ImageHandle sky = device->create_sampled_image(sky_desc, {});
    if (!volume.valid() || !sky.valid()) {
        AURORE_LOG_FATAL("Sample", "volume_demo: the 3D or the 2D storage image was refused.");
        return 1;
    }

    // The blocking job: writes the seed buffer once (its release barrier is the backend's).
    const bool seeded = device->run_compute_job([&](rhi::CommandList& cmd) {
        cmd.bind_pipeline(seed_pipeline);
        cmd.bind_group(seed_pipeline, "pass", {{"seed", rhi::BufferRange{.buffer = seed}}});
        cmd.dispatch(1, 1, 1);
    });
    if (!seeded) {
        AURORE_LOG_FATAL("Sample", "volume_demo: the seed compute job was refused.");
        return 1;
    }
    AURORE_LOG_INFO("Sample",
                    "volume_demo: compute job wrote the {} B seed storage buffer; every frame's "
                    "compute dispatches read it.",
                    kSeedBufferBytes);

    render_graph::TransientPool pool(*device); // stays empty: the images are the sample's own
    bool first_frame = true;
    float time = 0.0F;
    std::uint64_t frames = 0;
    int last_width = app.window().pixel_size().width;
    int last_height = app.window().pixel_size().height;

    app.run([&](float delta_seconds) {
        if (app.input().state().was_pressed(Key::Escape)) {
            AURORE_LOG_INFO("Sample", "Escape pressed, closing.");
            app.window().request_close();
            return;
        }
        const int cur_width = app.window().pixel_size().width;
        const int cur_height = app.window().pixel_size().height;
        if (cur_width != last_width || cur_height != last_height) {
            last_width = cur_width;
            last_height = cur_height;
            device->resize_swapchain(cur_width, cur_height);
        }
        time += delta_seconds;

        const bool rendered = device->render_frame([&](rhi::CommandList& cmd) {
            const rhi::ResourceState before =
                first_frame ? rhi::ResourceState::Undefined : rhi::ResourceState::ShaderReadOnly;
            first_frame = false;
            render_graph::RenderGraph graph(pool);
            const render_graph::GraphImageHandle volume_image =
                graph.import_image("volume", {.image = volume, .initial_state = before});
            const render_graph::GraphImageHandle sky_image =
                graph.import_image("sky", {.image = sky, .initial_state = before});

            graph.add_pass(
                {.name = "Volume",
                 .kind = render_graph::PassKind::Compute,
                 .images = {{.image = volume_image, .usage = render_graph::Usage::ComputeWrite}},
                 .execute = [&](rhi::CommandList& list) {
                     const VolumeDemoVolumePushConstants push{.time = time, .size = kVolumeEdge};
                     list.bind_pipeline(volume_pipeline);
                     list.bind_group(volume_pipeline, "pass",
                                     {{"volume", rhi::StorageTextureView{.image = volume}},
                                      {"seed", rhi::BufferRange{.buffer = seed}}});
                     list.push_constants(volume_pipeline, &push, sizeof(push));
                     list.dispatch(kVolumeEdge / 4, kVolumeEdge / 4, kVolumeEdge / 4);
                 }});
            graph.add_pass(
                {.name = "Sky",
                 .kind = render_graph::PassKind::Compute,
                 .images = {{.image = sky_image, .usage = render_graph::Usage::ComputeWrite}},
                 .execute = [&](rhi::CommandList& list) {
                     const VolumeDemoSkyPushConstants push{
                         .time = time, .width = kSkyWidth, .height = kSkyHeight};
                     list.bind_pipeline(sky_pipeline);
                     list.bind_group(sky_pipeline, "pass",
                                     {{"sky", rhi::StorageTextureView{.image = sky}},
                                      {"seed", rhi::BufferRange{.buffer = seed}}});
                     list.push_constants(sky_pipeline, &push, sizeof(push));
                     list.dispatch((kSkyWidth + 7) / 8, (kSkyHeight + 7) / 8, 1);
                 }});
            graph.add_pass({.name = "Present",
                            .color = {{.image = graph.import_swapchain_image(),
                                       .clear = {0.0F, 0.0F, 0.0F, 1.0F}}},
                            .images = {{.image = sky_image}, {.image = volume_image}},
                            .execute = [&](rhi::CommandList& list) {
                                const VolumeDemoPresentPushConstants push{.time = time};
                                list.bind_pipeline(present_pipeline);
                                list.bind_group(
                                    present_pipeline, "pass",
                                    {{"sky", rhi::SampledTextureView{.image = sky}},
                                     {"volume", rhi::SampledTextureView{.image = volume}},
                                     {"linear_clamp", rhi::StaticSampler::LinearClamp}});
                                list.push_constants(present_pipeline, &push, sizeof(push));
                                list.draw(3);
                            }});
            graph.compile();
            graph.execute(cmd);
        });
        if (rendered) {
            ++frames;
            if (frames == 1 || frames % 100 == 0) {
                AURORE_LOG_INFO("Sample", "volume_demo: frame {} rendered.", frames);
            }
        }
        if (frame_limit != 0 && frames >= frame_limit) {
            app.window().request_close();
        }
    });

    device->wait_idle();
    device->destroy_image(volume);
    device->destroy_image(sky);
    device->destroy_buffer(seed);
    device->destroy_pipeline(present_pipeline);
    device->destroy_pipeline(seed_pipeline);
    device->destroy_pipeline(volume_pipeline);
    device->destroy_pipeline(sky_pipeline);

    AURORE_LOG_INFO("Sample", "volume_demo: {} frames, exiting", frames);
    return 0;
}
