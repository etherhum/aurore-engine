// volume_demo - 0035:T001 (ADR-0033 section 2) Vulkan smoke sample of the RHI volume capabilities:
// - a blocking compute job (Device::run_compute_job) writes a small storage buffer once at start
//   (ComputeJobDesc::storage_buffer, set 1 binding 5);
// - every frame, two in-frame compute dispatches (CommandList::bind_compute_resources) read that
//   buffer and write a time-varying pattern into a 32 x 32 x 32 3D storage image
//   (storage_volume, binding 4) and a 64 x 16 2D storage image (storage, binding 2);
// - the two images, transitioned to ShaderReadOnly, are the device-global atmosphere lookups
//   (Device::bind_atmosphere: aerial_perspective and sky_view, set 0 bindings 13 and 12), which a
//   full-screen fragment pass samples into the swapchain (sky on top, a moving volume slice below);
// - every frame queues an all-zero AtmosphereParams record (Device::update_atmosphere, set 0
//   binding 14, 0035:T001a) so the record's per-frame staging copy runs under validation.
// Validation is on. `--frames N` exits cleanly after N rendered frames (0 or absent: until the
// window is closed or Escape is pressed).
#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>
#include <aurore/platform/application.hpp>
#include <aurore/rhi/device.hpp>

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using aurore::platform::Application;
using aurore::platform::Key;
using aurore::platform::WindowDesc;
namespace rhi = aurore::rhi;

namespace {

constexpr std::uint32_t kVolumeEdge = 32;
constexpr std::uint32_t kSkyWidth = 64;
constexpr std::uint32_t kSkyHeight = 16;
constexpr std::size_t kSeedBufferBytes = 256;

// Matches the PushConstants of volume_demo_volume.comp.slang / volume_demo_sky.comp.slang.
struct ComputePushConstants {
    float time = 0.0F;
    std::uint32_t a = 0;
    std::uint32_t b = 0;
    std::uint32_t pad = 0;
};
static_assert(sizeof(ComputePushConstants) == 16);

// Matches the PushConstants of volume_demo.frag.slang.
struct PresentPushConstants {
    float time = 0.0F;
    float pad[3] = {};
};
static_assert(sizeof(PresentPushConstants) == 16);

std::vector<std::uint8_t> read_binary_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::ate | std::ios::binary);
    if (!file.is_open()) {
        AURORE_LOG_FATAL("Sample", "Failed to open file: {}", aurore::core::to_utf8(path));
        throw std::runtime_error("Failed to open file: " + aurore::core::to_utf8(path));
    }
    const auto file_size = static_cast<std::size_t>(file.tellg());
    std::vector<std::uint8_t> buffer(file_size);
    file.seekg(0);
    file.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(file_size));
    return buffer;
}

std::vector<std::uint8_t> load_shader(const std::string& filename) {
    return read_binary_file(aurore::core::path_from_utf8(AURORE_SHADERS_DIR) / filename);
}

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

rhi::PipelineHandle create_compute(rhi::Device& device, const std::vector<std::uint8_t>& spirv,
                                   std::uint32_t push_constant_size) {
    rhi::ComputePipelineDesc desc{};
    desc.compute_shader = {
        .stage = rhi::ShaderStage::Compute, .spirv = spirv, .entry_point = "main"};
    desc.push_constant_size = push_constant_size;
    return device.create_compute_pipeline(desc);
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
    device_desc.native_window_handle = app.window().native_handle();
    device_desc.width = app.window().width();
    device_desc.height = app.window().height();
    device_desc.enable_validation = true;
    auto device = rhi::Device::create(device_desc);

    // Pipelines.
    const auto vert_spv = load_shader("environment_background.vert.slang.spv");
    const auto frag_spv = load_shader("volume_demo.frag.slang.spv");
    const auto seed_spv = load_shader("volume_demo_seed.comp.slang.spv");
    const auto volume_spv = load_shader("volume_demo_volume.comp.slang.spv");
    const auto sky_spv = load_shader("volume_demo_sky.comp.slang.spv");

    rhi::GraphicsPipelineDesc present_desc{};
    present_desc.vertex_shader = {.stage = rhi::ShaderStage::Vertex, .spirv = vert_spv};
    present_desc.fragment_shader = {.stage = rhi::ShaderStage::Fragment, .spirv = frag_spv};
    const rhi::PipelineHandle present_pipeline = device->create_graphics_pipeline(present_desc);
    const rhi::PipelineHandle seed_pipeline = create_compute(*device, seed_spv, 0);
    const rhi::PipelineHandle volume_pipeline =
        create_compute(*device, volume_spv, sizeof(ComputePushConstants));
    const rhi::PipelineHandle sky_pipeline =
        create_compute(*device, sky_spv, sizeof(ComputePushConstants));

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
    const bool seeded =
        device->run_compute_job({.storage_buffer = {.buffer = seed}}, [&](rhi::CommandList& cmd) {
            cmd.bind_pipeline(seed_pipeline);
            cmd.dispatch(1, 1, 1);
        });
    if (!seeded) {
        AURORE_LOG_FATAL("Sample", "volume_demo: the seed compute job was refused.");
        return 1;
    }
    AURORE_LOG_INFO("Sample",
                    "volume_demo: compute job wrote the {} B seed storage buffer (set {}, "
                    "binding {}); every frame's compute dispatches read it.",
                    kSeedBufferBytes, rhi::kComputeJobDescriptorSet,
                    rhi::kComputeJobStorageBufferBinding);

    // The images become the sky-view and aerial-perspective lookups from the first frame on; they
    // are in ShaderReadOnly whenever the fragment pass samples them (each frame writes them first).
    device->bind_atmosphere({.sky_view = sky, .aerial_perspective = volume});
    const std::vector<std::byte> atmosphere_record(rhi::kAtmosphereParamsSize, std::byte{0});

    const rhi::ImageSubresourceRange whole{};
    bool first_frame = true;
    float time = 0.0F;
    std::uint64_t frames = 0;
    int last_width = app.window().width();
    int last_height = app.window().height();

    app.run([&](float delta_seconds) {
        if (app.input().state().was_pressed(Key::Escape)) {
            AURORE_LOG_INFO("Sample", "Escape pressed, closing.");
            app.window().request_close();
            return;
        }
        const int cur_width = app.window().width();
        const int cur_height = app.window().height();
        if (cur_width != last_width || cur_height != last_height) {
            last_width = cur_width;
            last_height = cur_height;
            device->resize_swapchain(cur_width, cur_height);
        }
        time += delta_seconds;
        device->update_atmosphere(atmosphere_record.data(), atmosphere_record.size());

        const bool rendered = device->render_frame([&](rhi::CommandList& cmd) {
            const rhi::ResourceState before =
                first_frame ? rhi::ResourceState::Undefined : rhi::ResourceState::ShaderReadOnly;
            first_frame = false;
            cmd.transition_image(volume, whole, before, rhi::ResourceState::ComputeWrite);
            cmd.transition_image(sky, whole, before, rhi::ResourceState::ComputeWrite);

            ComputePushConstants volume_pc{.time = time, .a = kVolumeEdge};
            cmd.bind_pipeline(volume_pipeline);
            cmd.bind_compute_resources(volume_pipeline, {.storage_volume = {.image = volume},
                                                         .storage_buffer = {.buffer = seed}});
            cmd.push_constants(volume_pipeline, &volume_pc, sizeof(volume_pc));
            cmd.dispatch(kVolumeEdge / 4, kVolumeEdge / 4, kVolumeEdge / 4);

            ComputePushConstants sky_pc{.time = time, .a = kSkyWidth, .b = kSkyHeight};
            cmd.bind_pipeline(sky_pipeline);
            cmd.bind_compute_resources(
                sky_pipeline, {.storage = {.image = sky}, .storage_buffer = {.buffer = seed}});
            cmd.push_constants(sky_pipeline, &sky_pc, sizeof(sky_pc));
            cmd.dispatch((kSkyWidth + 7) / 8, (kSkyHeight + 7) / 8, 1);

            cmd.transition_image(volume, whole, rhi::ResourceState::ComputeWrite,
                                 rhi::ResourceState::ShaderReadOnly);
            cmd.transition_image(sky, whole, rhi::ResourceState::ComputeWrite,
                                 rhi::ResourceState::ShaderReadOnly);

            const float clear_color[4] = {0.0F, 0.0F, 0.0F, 1.0F};
            PresentPushConstants present_pc{.time = time};
            cmd.begin_rendering(clear_color);
            cmd.bind_pipeline(present_pipeline);
            cmd.push_constants(present_pipeline, &present_pc, sizeof(present_pc));
            cmd.draw(3);
            cmd.end_rendering();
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
    device->bind_atmosphere({});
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
