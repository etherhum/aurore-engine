#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>
#include <aurore/platform/application.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <cstddef>

using aurore::platform::Application;
using aurore::platform::Key;
using aurore::platform::WindowDesc;
namespace rhi = aurore::rhi;
namespace shader_system = aurore::shader_system;

namespace {

struct Vertex {
    float pos[3];
    float col[3];
};

constexpr Vertex kTriangleVertices[] = {
    {{0.0F, -0.5F, 0.0F}, {1.0F, 0.0F, 0.0F}}, // Top: Red
    {{0.5F, 0.5F, 0.0F}, {0.0F, 1.0F, 0.0F}},  // Bottom-right: Green
    {{-0.5F, 0.5F, 0.0F}, {0.0F, 0.0F, 1.0F}}, // Bottom-left: Blue
};

} // namespace

int main() {
    aurore::core::Log::init();
    AURORE_LOG_INFO("Sample", "Starting Aurore triangle_demo sample (Milestone M2).");

    WindowDesc win_desc;
    win_desc.width = 1280;
    win_desc.height = 720;
    win_desc.title = "Aurore - Vulkan Triangle Demo (M2)";

    Application app(win_desc);

    rhi::DeviceDesc device_desc{};
    device_desc.window = app.window().native_window();
    device_desc.width = app.window().pixel_size().width;
    device_desc.height = app.window().pixel_size().height;
    device_desc.enable_validation = true;

    auto device = rhi::Device::create(device_desc);

    shader_system::ShaderLibrary shaders(aurore::core::path_from_utf8(AURORE_SHADERS_DIR),
                                         device->capabilities().shader_format);

    // Create Graphics Pipeline
    rhi::GraphicsPipelineDesc pipeline_desc{};
    pipeline_desc.vertex_shader = shaders.load("triangle.vert");
    pipeline_desc.fragment_shader = shaders.load("triangle.frag");
    pipeline_desc.vertex_input = {
        .bindings =
            {
                rhi::VertexInputBinding{
                    .binding = 0,
                    .stride = sizeof(Vertex),
                },
            },
        .attributes =
            {
                rhi::VertexAttribute{
                    .location = 0,
                    .binding = 0,
                    .format = rhi::Format::R32G32B32_SFLOAT,
                    .offset = static_cast<std::uint32_t>(offsetof(Vertex, pos)),
                },
                rhi::VertexAttribute{
                    .location = 1,
                    .binding = 0,
                    .format = rhi::Format::R32G32B32_SFLOAT,
                    .offset = static_cast<std::uint32_t>(offsetof(Vertex, col)),
                },
            },
    };
    pipeline_desc.topology = rhi::PrimitiveTopology::TriangleList;
    pipeline_desc.polygon_mode = rhi::PolygonMode::Fill;
    pipeline_desc.cull_mode = rhi::CullMode::None;
    pipeline_desc.front_face = rhi::FrontFace::CounterClockwise;

    const rhi::PipelineHandle pipeline = device->create_graphics_pipeline(pipeline_desc);

    // Create and upload vertex buffer
    rhi::BufferDesc vbo_desc{};
    vbo_desc.size = sizeof(kTriangleVertices);
    vbo_desc.usage = rhi::BufferUsage::VertexBuffer | rhi::BufferUsage::TransferDst;
    vbo_desc.memory = rhi::MemoryUsage::GpuOnly;

    const rhi::BufferHandle vertex_buffer = device->create_buffer(vbo_desc);
    device->upload_buffer_data(vertex_buffer, 0, kTriangleVertices, sizeof(kTriangleVertices));

    int last_width = app.window().pixel_size().width;
    int last_height = app.window().pixel_size().height;

    app.run([&](float delta_seconds) {
        (void)delta_seconds;

        const auto& input = app.input().state();
        if (input.was_pressed(Key::Escape)) {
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

        device->render_frame([&](rhi::CommandList& cmd) {
            const float clear_color[4] = {0.05F, 0.05F, 0.08F, 1.0F};
            cmd.begin_rendering(clear_color);
            cmd.bind_pipeline(pipeline);
            cmd.bind_vertex_buffer(vertex_buffer);
            cmd.draw(3);
            cmd.end_rendering();
        });
    });

    // Clean shutdown in dependency order
    device->wait_idle();
    device->destroy_buffer(vertex_buffer);
    device->destroy_pipeline(pipeline);

    AURORE_LOG_INFO("Sample", "Triangle demo exiting cleanly.");
    return 0;
}
