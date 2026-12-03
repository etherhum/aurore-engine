// Root-only falling boxes using the existing asset/render path and real physics.
#include <aurore/assets/asset_manager.hpp>
#include <aurore/core/camera.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/platform/application.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/simulation/physics_sync.hpp>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using aurore::platform::Application;
using aurore::platform::Key;
using aurore::platform::WindowDesc;
namespace rhi = aurore::rhi;
namespace core = aurore::core;
namespace ecs = aurore::ecs;
namespace rg = aurore::render_graph;
namespace assets = aurore::assets;
namespace physics = aurore::physics;

namespace {

struct Vertex {
    float pos[3];
};

// Same full-unit cube and indices as scene_demo.
constexpr Vertex kCubeVertices[] = {
    {{-0.5F, -0.5F, -0.5F}}, {{0.5F, -0.5F, -0.5F}}, {{0.5F, 0.5F, -0.5F}}, {{-0.5F, 0.5F, -0.5F}},
    {{-0.5F, -0.5F, 0.5F}},  {{0.5F, -0.5F, 0.5F}},  {{0.5F, 0.5F, 0.5F}},  {{-0.5F, 0.5F, 0.5F}},
};
constexpr std::uint32_t kCubeIndices[] = {
    0, 1, 2, 2, 3, 0, // back
    4, 5, 6, 6, 7, 4, // front
    0, 3, 7, 7, 4, 0, // left
    1, 5, 6, 6, 2, 1, // right
    0, 4, 5, 5, 1, 0, // bottom
    3, 2, 6, 6, 7, 3, // top
};

// Matches scene_demo.vert.slang and scene_demo.frag.slang.
struct PushConstants {
    float model_view_projection[16];
    float color[4];
};

struct DemoColor {
    float r;
    float g;
    float b;
};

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

} // namespace

int main() {
    core::Log::init();
    AURORE_LOG_INFO("Sample", "Starting Aurore physics_demo sample (Milestone M15).");

    WindowDesc win_desc;
    win_desc.width = 1280;
    win_desc.height = 720;
    win_desc.title = "Aurore - Physics Demo (M15)";
    Application app(win_desc);

    rhi::DeviceDesc device_desc{};
    device_desc.native_window_handle = app.window().native_handle();
    device_desc.width = app.window().width();
    device_desc.height = app.window().height();
    device_desc.enable_validation = true;
    auto device = rhi::Device::create(device_desc);

    const auto shader_dir = std::filesystem::path(AURORE_SHADERS_DIR);
    const auto vert_spv = read_binary_file(shader_dir / "scene_demo.vert.slang.spv");
    const auto frag_spv = read_binary_file(shader_dir / "scene_demo.frag.slang.spv");

    rhi::GraphicsPipelineDesc pipeline_desc{};
    pipeline_desc.vertex_shader = {
        .stage = rhi::ShaderStage::Vertex, .spirv = vert_spv, .entry_point = "main"};
    pipeline_desc.fragment_shader = {
        .stage = rhi::ShaderStage::Fragment, .spirv = frag_spv, .entry_point = "main"};
    pipeline_desc.vertex_input = {
        .bindings = {rhi::VertexInputBinding{.binding = 0, .stride = sizeof(Vertex)}},
        .attributes = {rhi::VertexAttribute{.location = 0,
                                            .binding = 0,
                                            .format = rhi::Format::R32G32B32_SFLOAT,
                                            .offset =
                                                static_cast<std::uint32_t>(offsetof(Vertex, pos))}},
    };
    pipeline_desc.topology = rhi::PrimitiveTopology::TriangleList;
    pipeline_desc.polygon_mode = rhi::PolygonMode::Fill;
    pipeline_desc.cull_mode = rhi::CullMode::None;
    pipeline_desc.front_face = rhi::FrontFace::CounterClockwise;
    pipeline_desc.depth_test_enable = true;
    pipeline_desc.depth_write_enable = true;
    pipeline_desc.depth_attachment_format = rhi::Format::D32_SFLOAT;
    const rhi::PipelineHandle pipeline = device->create_graphics_pipeline(pipeline_desc);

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
    constexpr auto kCubeIndexCount = static_cast<std::uint32_t>(std::size(kCubeIndices));

    assets::AssetManager asset_manager(*device);
    const assets::AssetId cube_mesh = asset_manager.register_procedural_mesh(assets::MeshAsset{
        .vertex_buffer = vertex_buffer,
        .index_buffer = index_buffer,
        .index_count = kCubeIndexCount,
    });

    auto backend = physics::PhysicsBackend::create();
    ecs::Registry registry;
    const ecs::Entity floor = registry.create();
    registry.emplace<ecs::Transform>(
        floor, ecs::Transform{.position = {0.0F, -0.25F, 0.0F}, .scale = {10.0F, 0.5F, 10.0F}});
    registry.emplace<ecs::RigidBody>(floor,
                                     ecs::RigidBody{.motion_type = physics::MotionType::Static});
    registry.emplace<ecs::Collider>(
        floor, ecs::Collider{.shape = physics::BoxShape{.half_extents = {5.0F, 0.25F, 5.0F}}});
    registry.emplace<ecs::MeshRenderer>(floor, ecs::MeshRenderer{.mesh = cube_mesh});
    registry.emplace<DemoColor>(floor, DemoColor{.r = 0.45F, .g = 0.45F, .b = 0.48F});

    constexpr DemoColor kLayerColors[] = {
        {.r = 0.9F, .g = 0.3F, .b = 0.3F},
        {.r = 0.3F, .g = 0.9F, .b = 0.3F},
        {.r = 0.3F, .g = 0.5F, .b = 0.95F},
    };
    for (int x = 0; x < 3; ++x) {
        for (int z = 0; z < 3; ++z) {
            for (int layer = 0; layer < 3; ++layer) {
                const ecs::Entity box = registry.create();
                registry.emplace<ecs::Transform>(
                    box, ecs::Transform{.position = {1.4F * static_cast<float>(x - 1),
                                                     1.5F + 1.5F * static_cast<float>(layer),
                                                     1.4F * static_cast<float>(z - 1)},
                                        .scale = {1.0F, 1.0F, 1.0F}});
                registry.emplace<ecs::RigidBody>(
                    box, ecs::RigidBody{.motion_type = physics::MotionType::Dynamic});
                registry.emplace<ecs::Collider>(
                    box,
                    ecs::Collider{.shape = physics::BoxShape{.half_extents = {0.5F, 0.5F, 0.5F}}});
                registry.emplace<ecs::MeshRenderer>(box, ecs::MeshRenderer{.mesh = cube_mesh});
                registry.emplace<DemoColor>(box, kLayerColors[layer]);
            }
        }
    }

    rhi::ImageHandle depth_image{};
    int depth_width = 0;
    int depth_height = 0;
    rhi::ResourceState depth_state = rhi::ResourceState::Undefined;
    auto recreate_depth_image_if_needed = [&](int width, int height) {
        if (width <= 0 || height <= 0) {
            return;
        }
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
    camera.position = {9.0F, 8.0F, 12.0F};
    camera.target = {0.0F, 1.5F, 0.0F};
    camera.aspect =
        static_cast<float>(app.window().width()) / static_cast<float>(app.window().height());
    core::Mat4 view_projection = camera.view_projection();
    int last_width = app.window().width();
    int last_height = app.window().height();

    {
        // This owner ends before either its registry or backend.
        aurore::simulation::PhysicsSync sync(registry, *backend);
        app.run([&](float delta_seconds) {
            if (app.window().should_close()) {
                return;
            }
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
                recreate_depth_image_if_needed(cur_width, cur_height);
                if (cur_width > 0 && cur_height > 0) {
                    camera.aspect = static_cast<float>(cur_width) / static_cast<float>(cur_height);
                    view_projection = camera.view_projection();
                }
            }

            sync.step(delta_seconds);

            device->render_frame([&](rhi::CommandList& cmd) {
                rg::RenderGraph graph;
                const rg::GraphImageHandle color =
                    graph.import_swapchain_image(rhi::ResourceState::ColorAttachmentWrite);
                const rg::GraphImageHandle depth = graph.import_resource(depth_image, depth_state);

                rg::PassDesc color_depth_pass{};
                color_depth_pass.name = "color_depth";
                color_depth_pass.writes = {
                    {.resource = color, .usage = rg::Usage::ColorAttachment, .layer = std::nullopt},
                    {.resource = depth, .usage = rg::Usage::DepthAttachment, .layer = std::nullopt},
                };
                color_depth_pass.execute = [&](rhi::CommandList& c) {
                    const float clear_color[4] = {0.02F, 0.02F, 0.03F, 1.0F};
                    c.begin_rendering(clear_color, depth_image, 1.0F);
                    c.bind_pipeline(pipeline);
                    c.bind_vertex_buffer(vertex_buffer);
                    c.bind_index_buffer(index_buffer);

                    // All renderables share the cube buffers; no View candidate snapshot.
                    const auto& renderers = registry.pool_for<ecs::MeshRenderer>();
                    for (const std::uint32_t index : renderers.entities()) {
                        const ecs::Entity entity{index, registry.generation_of(index)};
                        const auto& mesh_renderer = renderers.get(index);
                        const assets::MeshAsset* mesh_asset =
                            asset_manager.find(mesh_renderer.mesh);
                        if (mesh_asset == nullptr) {
                            continue;
                        }
                        const auto& transform = registry.get<ecs::Transform>(entity);
                        const auto& color_component = registry.get<DemoColor>(entity);
                        const core::Mat4 model =
                            glm::translate(core::Mat4{1.0F}, transform.position) *
                            glm::mat4_cast(transform.rotation) *
                            glm::scale(core::Mat4{1.0F}, transform.scale);
                        const core::Mat4 mvp = view_projection * model;

                        PushConstants push{};
                        std::memcpy(push.model_view_projection, glm::value_ptr(mvp),
                                    sizeof(push.model_view_projection));
                        push.color[0] = color_component.r;
                        push.color[1] = color_component.g;
                        push.color[2] = color_component.b;
                        push.color[3] = 1.0F;
                        c.push_constants(pipeline, &push, sizeof(push));
                        c.draw_indexed(mesh_asset->index_count, mesh_renderer.first_index);
                    }
                    c.end_rendering();
                };
                graph.add_pass(std::move(color_depth_pass));

                rg::PassDesc present_pass{};
                present_pass.name = "present";
                present_pass.reads = {
                    {.resource = color, .usage = rg::Usage::ColorAttachment, .layer = std::nullopt},
                };
                present_pass.execute = [](rhi::CommandList&) {};
                graph.add_pass(std::move(present_pass));
                graph.compile();
                graph.execute(cmd);
                depth_state = rhi::ResourceState::DepthAttachmentWrite;
            });
        });

        device->wait_idle();
        if (depth_image.valid()) {
            device->destroy_image(depth_image);
        }
        device->destroy_buffer(index_buffer);
        device->destroy_buffer(vertex_buffer);
        device->destroy_pipeline(pipeline);
    }
    backend.reset();
    device.reset();

    AURORE_LOG_INFO("Sample", "Physics demo exiting cleanly.");
    return 0;
}
