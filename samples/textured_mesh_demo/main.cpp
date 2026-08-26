#include <aurore/core/camera.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/platform/application.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/rhi/device.hpp>

#include <glm/gtc/type_ptr.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

using aurore::platform::Application;
using aurore::platform::Key;
using aurore::platform::WindowDesc;
namespace rhi = aurore::rhi;
namespace rg = aurore::render_graph;
namespace core = aurore::core;

namespace {

struct Vertex {
    float pos[3];
    float uv[2];
};

// Cube mesh: 24 vertices (one per face-corner combination, not a shared
// 8-vertex cube) so each face gets correct UV mapping (spec 0003 Q3/T010).
constexpr Vertex kCubeVertices[] = {
    // +Z (front)
    {{-0.5F, -0.5F, 0.5F}, {0.0F, 1.0F}},
    {{0.5F, -0.5F, 0.5F}, {1.0F, 1.0F}},
    {{0.5F, 0.5F, 0.5F}, {1.0F, 0.0F}},
    {{-0.5F, 0.5F, 0.5F}, {0.0F, 0.0F}},
    // -Z (back)
    {{0.5F, -0.5F, -0.5F}, {0.0F, 1.0F}},
    {{-0.5F, -0.5F, -0.5F}, {1.0F, 1.0F}},
    {{-0.5F, 0.5F, -0.5F}, {1.0F, 0.0F}},
    {{0.5F, 0.5F, -0.5F}, {0.0F, 0.0F}},
    // -X (left)
    {{-0.5F, -0.5F, -0.5F}, {0.0F, 1.0F}},
    {{-0.5F, -0.5F, 0.5F}, {1.0F, 1.0F}},
    {{-0.5F, 0.5F, 0.5F}, {1.0F, 0.0F}},
    {{-0.5F, 0.5F, -0.5F}, {0.0F, 0.0F}},
    // +X (right)
    {{0.5F, -0.5F, 0.5F}, {0.0F, 1.0F}},
    {{0.5F, -0.5F, -0.5F}, {1.0F, 1.0F}},
    {{0.5F, 0.5F, -0.5F}, {1.0F, 0.0F}},
    {{0.5F, 0.5F, 0.5F}, {0.0F, 0.0F}},
    // +Y (top)
    {{-0.5F, 0.5F, 0.5F}, {0.0F, 1.0F}},
    {{0.5F, 0.5F, 0.5F}, {1.0F, 1.0F}},
    {{0.5F, 0.5F, -0.5F}, {1.0F, 0.0F}},
    {{-0.5F, 0.5F, -0.5F}, {0.0F, 0.0F}},
    // -Y (bottom)
    {{-0.5F, -0.5F, -0.5F}, {0.0F, 1.0F}},
    {{0.5F, -0.5F, -0.5F}, {1.0F, 1.0F}},
    {{0.5F, -0.5F, 0.5F}, {1.0F, 0.0F}},
    {{-0.5F, -0.5F, 0.5F}, {0.0F, 0.0F}},
};

constexpr std::uint32_t kCubeIndices[] = {
    0,  1,  2,  2,  3,  0,  // +Z
    4,  5,  6,  6,  7,  4,  // -Z
    8,  9,  10, 10, 11, 8,  // -X
    12, 13, 14, 14, 15, 12, // +X
    16, 17, 18, 18, 19, 16, // +Y
    20, 21, 22, 22, 23, 20, // -Y
};

// Matches the pipeline layout's push constant range exactly (see
// vulkan_pipeline.cpp): offset 0 = mat4 view_projection (64 bytes),
// offset 64 = uint32 bindless_texture_index, offset 68 = 12 bytes padding.
struct PushConstants {
    float view_projection[16];
    std::uint32_t bindless_texture_index;
    std::uint32_t _padding[3];
};
static_assert(sizeof(PushConstants) == 80);

std::vector<std::uint8_t> read_binary_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::ate | std::ios::binary);
    if (!file.is_open()) {
        AURORE_LOG_FATAL("Sample", "Failed to open file: {}", path.string());
        throw std::runtime_error("Failed to open file: " + path.string());
    }

    const auto file_size = static_cast<std::size_t>(file.tellg());
    std::vector<std::uint8_t> buffer(file_size);
    file.seekg(0);
    file.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(file_size));
    return buffer;
}

std::filesystem::path find_data_path(const std::string& relative) {
    const std::filesystem::path candidates[] = {
        std::filesystem::path(relative),
        std::filesystem::path("..") / relative,
        std::filesystem::path("../..") / relative,
        std::filesystem::path("../../..") / relative,
    };

    for (const auto& candidate : candidates) {
        if (std::filesystem::exists(candidate)) {
            return candidate;
        }
    }
    return std::filesystem::path(relative);
}

} // namespace

int main() {
    aurore::core::Log::init();
    AURORE_LOG_INFO("Sample", "Starting Aurore textured_mesh_demo sample (Milestone M3).");

    WindowDesc win_desc;
    win_desc.width = 1280;
    win_desc.height = 720;
    win_desc.title = "Aurore - Textured Mesh Demo (M3)";

    Application app(win_desc);

    rhi::DeviceDesc device_desc{};
    device_desc.native_window_handle = app.window().native_handle();
    device_desc.width = app.window().width();
    device_desc.height = app.window().height();
    device_desc.enable_validation = true;

    auto device = rhi::Device::create(device_desc);

    // Load the debug UV checker texture into the bindless descriptor set.
    // Not const: periodically destroyed and reloaded below (M4 manual
    // validation, spec 0004 T008/T009) to exercise the deferred-deletion
    // path under real GPU load, not just once at shutdown.
    rhi::Texture texture =
        device->create_texture_from_file(find_data_path("assets/textures/debug_uv.png"));
    if (!texture.valid()) {
        AURORE_LOG_FATAL("Sample", "Failed to load debug_uv.png texture.");
        return 1;
    }

    // Load compiled SPIR-V shaders.
    const auto vert_spv = read_binary_file(find_data_path("shaders/textured_mesh.vert.spv"));
    const auto frag_spv = read_binary_file(find_data_path("shaders/textured_mesh.frag.spv"));

    rhi::GraphicsPipelineDesc pipeline_desc{};
    pipeline_desc.vertex_shader = {
        .stage = rhi::ShaderStage::Vertex,
        .spirv = vert_spv,
        .entry_point = "main",
    };
    pipeline_desc.fragment_shader = {
        .stage = rhi::ShaderStage::Fragment,
        .spirv = frag_spv,
        .entry_point = "main",
    };
    pipeline_desc.vertex_input = {
        .bindings = {
            rhi::VertexInputBinding{
                .binding = 0,
                .stride = sizeof(Vertex),
            },
        },
        .attributes = {
            rhi::VertexAttribute{
                .location = 0,
                .binding = 0,
                .format = rhi::Format::R32G32B32_SFLOAT,
                .offset = static_cast<std::uint32_t>(offsetof(Vertex, pos)),
            },
            rhi::VertexAttribute{
                .location = 1,
                .binding = 0,
                .format = rhi::Format::R32G32_SFLOAT,
                .offset = static_cast<std::uint32_t>(offsetof(Vertex, uv)),
            },
        },
    };
    pipeline_desc.topology = rhi::PrimitiveTopology::TriangleList;
    pipeline_desc.polygon_mode = rhi::PolygonMode::Fill;
    pipeline_desc.cull_mode = rhi::CullMode::Back;
    pipeline_desc.front_face = rhi::FrontFace::CounterClockwise;
    pipeline_desc.depth_test_enable = true;
    pipeline_desc.depth_write_enable = true;
    pipeline_desc.depth_attachment_format = rhi::Format::D32_SFLOAT;

    const rhi::PipelineHandle pipeline = device->create_graphics_pipeline(pipeline_desc);

    // Vertex/index buffers.
    rhi::BufferDesc vbo_desc{};
    vbo_desc.size = sizeof(kCubeVertices);
    vbo_desc.usage = rhi::BufferUsage::VertexBuffer | rhi::BufferUsage::TransferDst;
    vbo_desc.memory = rhi::MemoryUsage::GpuOnly;
    const rhi::BufferHandle vertex_buffer = device->create_buffer(vbo_desc);
    device->upload_buffer_data(vertex_buffer, 0, kCubeVertices, sizeof(kCubeVertices));

    rhi::BufferDesc ibo_desc{};
    ibo_desc.size = sizeof(kCubeIndices);
    ibo_desc.usage = rhi::BufferUsage::IndexBuffer | rhi::BufferUsage::TransferDst;
    ibo_desc.memory = rhi::MemoryUsage::GpuOnly;
    const rhi::BufferHandle index_buffer = device->create_buffer(ibo_desc);
    device->upload_buffer_data(index_buffer, 0, kCubeIndices, sizeof(kCubeIndices));

    // Transient depth resource (T008): allocated once, reallocated only
    // when the swapchain resizes, not per frame.
    rhi::ImageHandle depth_image{};
    int depth_width = 0;
    int depth_height = 0;
    // Tracks the depth image's actual ResourceState across frames — the
    // render graph is rebuilt every frame (no caching, per plan.md) but
    // the underlying GPU resource's state persists between frames, so
    // the graph must be told the real prior state rather than assuming
    // Undefined every time (a stale assumption here produces a
    // WRITE_AFTER_WRITE hazard: the barrier's srcStageMask/srcAccessMask
    // would not protect the previous frame's actual depth-attachment
    // write).
    rhi::ResourceState depth_state = rhi::ResourceState::Undefined;

    auto recreate_depth_image_if_needed = [&](int width, int height) {
        if (depth_image.valid() && depth_width == width && depth_height == height) {
            return;
        }
        if (depth_image.valid()) {
            device->destroy_image(depth_image);
        }
        rhi::ImageDesc depth_desc{};
        depth_desc.width = static_cast<std::uint32_t>(width);
        depth_desc.height = static_cast<std::uint32_t>(height);
        depth_desc.format = rhi::Format::D32_SFLOAT;
        depth_desc.usage = rhi::ImageUsage::DepthStencilAttachment;
        depth_desc.memory = rhi::MemoryUsage::GpuOnly;
        depth_image = device->create_image(depth_desc);
        depth_width = width;
        depth_height = height;
        depth_state = rhi::ResourceState::Undefined;
    };

    recreate_depth_image_if_needed(app.window().width(), app.window().height());

    core::Camera camera{};
    camera.position = core::Vec3{2.0F, 1.5F, 3.0F};
    camera.target = core::Vec3{0.0F, 0.0F, 0.0F};
    camera.aspect = static_cast<float>(app.window().width()) /
                   static_cast<float>(app.window().height());

    int last_width = app.window().width();
    int last_height = app.window().height();
    float elapsed_seconds = 0.0F;

    // M4 manual validation (spec 0004 T008/T009): destroy and reload the
    // debug texture on a fixed cadence WHILE the render loop keeps
    // running (frames actively in flight), not just once at shutdown —
    // the direct empirical exercise of TD-0002's fix (fence-gated
    // deferred deletion). Every reload allocates a fresh bindless slot;
    // if the old slot/image were destroyed synchronously instead of
    // deferred, a still in-flight command buffer sampling the old slot
    // would be a validation-layer-visible use-after-free.
    constexpr float kTextureReloadIntervalSeconds = 1.5F;
    float time_since_last_reload = 0.0F;

    app.run([&](float delta_seconds) {
        const auto& input = app.input().state();
        if (input.was_pressed(Key::Escape)) {
            AURORE_LOG_INFO("Sample", "Escape pressed, closing.");
            app.window().request_close();
            return;
        }

        elapsed_seconds += delta_seconds;

        // M4 manual validation: destroy + recreate the texture on a
        // fixed cadence while frames are actively in flight (T008/T009).
        time_since_last_reload += delta_seconds;
        if (time_since_last_reload >= kTextureReloadIntervalSeconds) {
            time_since_last_reload = 0.0F;
            device->destroy_texture(texture);
            texture = device->create_texture_from_file(find_data_path("assets/textures/debug_uv.png"));
            if (!texture.valid()) {
                AURORE_LOG_FATAL("Sample", "Failed to reload debug_uv.png texture.");
                app.window().request_close();
                return;
            }
        }


        const int cur_width = app.window().width();
        const int cur_height = app.window().height();
        if (cur_width != last_width || cur_height != last_height) {
            last_width = cur_width;
            last_height = cur_height;
            device->resize_swapchain(cur_width, cur_height);
            recreate_depth_image_if_needed(cur_width, cur_height);
            camera.aspect =
                static_cast<float>(cur_width) / static_cast<float>(cur_height > 0 ? cur_height : 1);
        }

        // Trivial fixed orbit so multiple faces are visible and depth
        // testing is clearly exercised (spec 0003 R6, no input-driven
        // camera controller required).
        const float radius = 3.6F;
        camera.position = core::Vec3{
            radius * std::cos(elapsed_seconds * 0.5F),
            1.5F,
            radius * std::sin(elapsed_seconds * 0.5F),
        };

        const core::Mat4 view_projection = camera.view_projection();

        device->render_frame([&](rhi::CommandList& cmd) {
            rg::RenderGraph graph;
            const rg::GraphImageHandle color =
                graph.import_swapchain_image(rhi::ResourceState::ColorAttachmentWrite);
            const rg::GraphImageHandle depth = graph.import_resource(depth_image, depth_state);

            rg::PassDesc color_depth_pass{};
            color_depth_pass.name = "color_depth";
            color_depth_pass.writes = {
                {.resource = color, .usage = rg::Usage::ColorAttachment},
                {.resource = depth, .usage = rg::Usage::DepthAttachment},
            };
            color_depth_pass.execute = [&](rhi::CommandList& c) {
                const float clear_color[4] = {0.05F, 0.05F, 0.08F, 1.0F};
                c.begin_rendering(clear_color, depth_image, 1.0F);
                c.bind_pipeline(pipeline);

                PushConstants push{};
                std::memcpy(push.view_projection, glm::value_ptr(view_projection), sizeof(push.view_projection));
                push.bindless_texture_index = texture.bindless_index;
                c.push_constants(pipeline, &push, sizeof(push));

                c.bind_vertex_buffer(vertex_buffer);
                c.bind_index_buffer(index_buffer);
                c.draw_indexed(static_cast<std::uint32_t>(std::size(kCubeIndices)));
                c.end_rendering();
            };
            graph.add_pass(std::move(color_depth_pass));

            // "Present" is a sink pass representing the swapchain hand-off
            // (spec 0003 R1). The actual Undefined->ColorAttachmentWrite
            // and ColorAttachmentWrite->PresentSrc swapchain transitions
            // are still placed by Device::render_frame (RHI-level, not
            // application code) around this whole callback — this pass
            // reads the color image in its already-current state (no
            // additional barrier is derived, since the state doesn't
            // change) purely to make the graph's two-pass structure
            // explicit, per spec 0003's acceptance criteria.
            rg::PassDesc present_pass{};
            present_pass.name = "present";
            present_pass.reads = {
                {.resource = color, .usage = rg::Usage::ColorAttachment},
            };
            present_pass.execute = [](rhi::CommandList&) {};
            graph.add_pass(std::move(present_pass));

            graph.compile();
            graph.execute(cmd);

            // The depth pass always transitions to DepthAttachmentWrite
            // and nothing after it changes that — persist this across
            // frames (see depth_state's declaration comment above).
            depth_state = rhi::ResourceState::DepthAttachmentWrite;
        });
    });

    // Clean shutdown in dependency order.
    device->wait_idle();
    device->destroy_image(depth_image);
    device->destroy_buffer(index_buffer);
    device->destroy_buffer(vertex_buffer);
    device->destroy_pipeline(pipeline);
    device->destroy_texture(texture);

    AURORE_LOG_INFO("Sample", "Textured mesh demo exiting cleanly.");
    return 0;
}
