// samples/scene_demo — M11 (spec 0011-scene-system) T007: proves the
// Scene/hierarchy/WorldTransform/save-load mechanism end-to-end.
//
// A small hierarchy of cubes: one spinning root, three children offset
// along each axis, each additionally spinning locally, plus one
// grandchild - all built via aurore::scene::Scene (Parent/Children
// components, Transform as the parent-relative local transform).
// Every frame, aurore::scene::propagate_world_transforms() computes
// each entity's WorldTransform, which the render-sync step below uses
// as a real per-object model matrix (the first ECS-backed sample to do
// so - M10's pbr_demo migration bakes world position into vertex data
// and never uses a model matrix at all, see that sample's header
// comment).
//
// Key::J saves the current scene to `scene_demo_save.json` (working
// directory). Key::K replaces the live Scene with a brand new one
// loaded from that file - demonstrating a real save/load round-trip,
// not just an in-memory unit test.
//
// Updated for spec 0014-asset-pipeline-foundation T007: MeshRenderer
// now DOES round-trip through save/load (closes M11/M13's previously-
// documented gap - `ecs::MeshRenderer` now references a mesh by
// `assets::AssetId` instead of raw buffer ids, and is a registered,
// serializable component as of T008). This sample's cube mesh has no
// source glTF file (`assets::AssetManager::register_procedural_mesh`,
// T007's as-built addition for exactly this case) - its AssetId is
// only valid within the current process run, so a saved file loaded in
// a *separate*, later launch would reference an unknown id and
// silently fail to render (a documented, accepted limitation of
// procedural, non-file-backed mesh assets, not a bug) - within one
// continuous Key::J-then-Key::K session, as demonstrated here, it
// round-trips correctly. DemoColor still never round-trips (never
// registered) - `attach_default_renderables` below still re-attaches
// it after every load, same as before.

#include <aurore/assets/asset_manager.hpp>
#include <aurore/core/camera.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/ecs/components.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/platform/application.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/scene/component_serialization.hpp>
#include <aurore/scene/hierarchy_components.hpp>
#include <aurore/scene/scene.hpp>
#include <aurore/scene/world_transform.hpp>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <memory>
#include <vector>

using aurore::platform::Application;
using aurore::platform::Key;
using aurore::platform::WindowDesc;
namespace rhi = aurore::rhi;
namespace core = aurore::core;
namespace ecs = aurore::ecs;
namespace scene = aurore::scene;
namespace rg = aurore::render_graph;
namespace assets = aurore::assets;

namespace {

struct Vertex {
    float pos[3];
};

// Unit cube (-0.5..0.5), CullMode::None below so winding doesn't matter.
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

// Matches the vertex/fragment shaders' shared PushConstants exactly
// (shaders/scene_demo.vert.slang / .frag.slang).
struct PushConstants {
    float model_view_projection[16];
    float color[4];
};

// Local-only, not-registered-for-serialization render data (spec.md's
// "Open questions" - deliberately mirrors MeshRenderer's own exclusion;
// any plain struct can be an ECS component with zero registration,
// which this demonstrates alongside MeshRenderer).
struct DemoColor {
    float r = 1.0F;
    float g = 1.0F;
    float b = 1.0F;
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

std::filesystem::path find_shader_path(const std::string& filename) {
    return std::filesystem::path(AURORE_SHADERS_DIR) / filename;
}

// Attaches a default cube MeshRenderer + DemoColor to every entity that
// has a Transform but no MeshRenderer yet - used once at initial scene
// construction, and again after a Scene::load() that produced an
// entity with no MeshRenderer at all (e.g. a hand-edited/malformed
// save file, or a genuinely new-since-last-save entity - as of spec
// 0014-asset-pipeline-foundation T007/T008, a normally-saved
// MeshRenderer now round-trips on its own and does NOT need this
// re-attachment). `mesh` is an AssetId already registered with an
// AssetManager (T007 - replaces the raw vertex/index buffer handles
// this function previously took directly).
void attach_default_renderables(ecs::Registry& registry, assets::AssetId mesh) {
    // MeshRenderer and DemoColor are fixed up independently (T007's
    // as-built note): now that MeshRenderer correctly round-trips
    // through save/load on its own (T008), an entity can legitimately
    // already have one (from the loaded file) while still lacking a
    // DemoColor (never serialized) - gating DemoColor's re-attachment
    // behind "this entity is missing a MeshRenderer" (the original,
    // pre-T007 check, back when MeshRenderer never round-tripped
    // either) would silently leave every reloaded entity colorless.
    std::vector<ecs::Entity> entities;
    for (auto [entity, transform] : ecs::View<ecs::Transform>(registry)) {
        (void)transform;
        entities.push_back(entity);
    }
    for (ecs::Entity entity : entities) {
        if (!registry.has<ecs::MeshRenderer>(entity)) {
            registry.emplace<ecs::MeshRenderer>(entity, ecs::MeshRenderer{
                                                            .mesh = mesh,
                                                            .first_index = 0,
                                                            .material = nullptr,
                                                        });
        }
        if (!registry.has<DemoColor>(entity)) {
            registry.emplace<DemoColor>(entity, DemoColor{.r = 0.6F, .g = 0.6F, .b = 0.7F});
        }
    }
}

} // namespace

int main() {
    aurore::core::Log::init();
    AURORE_LOG_INFO("Sample", "Starting Aurore scene_demo sample (Milestone M11).");

    WindowDesc win_desc;
    win_desc.width = 1280;
    win_desc.height = 720;
    win_desc.title = "Aurore - Scene Demo (M11)";

    Application app(win_desc);

    rhi::DeviceDesc device_desc{};
    device_desc.native_window_handle = app.window().native_handle();
    device_desc.width = app.window().width();
    device_desc.height = app.window().height();
    device_desc.enable_validation = true;

    auto device = rhi::Device::create(device_desc);

    const auto vert_spv = read_binary_file(find_shader_path("scene_demo.vert.slang.spv"));
    const auto frag_spv = read_binary_file(find_shader_path("scene_demo.frag.slang.spv"));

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

    // spec 0014-asset-pipeline-foundation T007: the cube's already-
    // uploaded buffers are adopted as a procedural mesh asset (no
    // source glTF file to import from) so every entity can reference
    // it the same way a real imported mesh is referenced.
    assets::AssetManager asset_manager(*device);
    const assets::AssetId cube_mesh = asset_manager.register_procedural_mesh(assets::MeshAsset{
        .vertex_buffer = vertex_buffer,
        .index_buffer = index_buffer,
        .index_count = kCubeIndexCount,
    });

    // Build the initial scene: a spinning root cube with three children
    // offset along each axis (each additionally spinning locally) and
    // one grandchild - deep enough to exercise multi-level propagation
    // and multi-level save/load (spec 0011 R6/R7).
    auto build_scene = std::make_unique<scene::Scene>();
    ecs::Entity root = build_scene->registry().create();
    build_scene->registry().emplace<ecs::Transform>(root,
                                                    ecs::Transform{.scale = {1.2F, 1.2F, 1.2F}});

    ecs::Entity child_x = build_scene->registry().create();
    build_scene->registry().emplace<ecs::Transform>(
        child_x, ecs::Transform{.position = {2.0F, 0.0F, 0.0F}, .scale = {0.5F, 0.5F, 0.5F}});
    build_scene->set_parent(child_x, root);

    ecs::Entity child_y = build_scene->registry().create();
    build_scene->registry().emplace<ecs::Transform>(
        child_y, ecs::Transform{.position = {0.0F, 2.0F, 0.0F}, .scale = {0.5F, 0.5F, 0.5F}});
    build_scene->set_parent(child_y, root);

    ecs::Entity child_z = build_scene->registry().create();
    build_scene->registry().emplace<ecs::Transform>(
        child_z, ecs::Transform{.position = {0.0F, 0.0F, 2.0F}, .scale = {0.5F, 0.5F, 0.5F}});
    build_scene->set_parent(child_z, root);

    ecs::Entity grandchild = build_scene->registry().create();
    build_scene->registry().emplace<ecs::Transform>(
        grandchild, ecs::Transform{.position = {0.0F, 1.2F, 0.0F}, .scale = {0.4F, 0.4F, 0.4F}});
    build_scene->set_parent(grandchild, child_x);

    attach_default_renderables(build_scene->registry(), cube_mesh);
    // Give each entity a distinct color so the hierarchy is visually
    // legible (overwriting attach_default_renderables' uniform default).
    build_scene->registry().get<DemoColor>(root) = {.r = 0.9F, .g = 0.3F, .b = 0.3F};
    build_scene->registry().get<DemoColor>(child_x) = {.r = 0.3F, .g = 0.9F, .b = 0.3F};
    build_scene->registry().get<DemoColor>(child_y) = {.r = 0.3F, .g = 0.3F, .b = 0.9F};
    build_scene->registry().get<DemoColor>(child_z) = {.r = 0.9F, .g = 0.9F, .b = 0.3F};
    build_scene->registry().get<DemoColor>(grandchild) = {.r = 0.9F, .g = 0.5F, .b = 0.9F};

    std::unique_ptr<scene::Scene> live_scene = std::move(build_scene);

    const std::filesystem::path save_path =
        std::filesystem::current_path() / "scene_demo_save.json";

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
    camera.position = core::Vec3{0.0F, 3.0F, 9.0F};
    camera.target = core::Vec3{0.0F, 0.0F, 0.0F};
    camera.aspect =
        static_cast<float>(app.window().width()) / static_cast<float>(app.window().height());

    int last_width = app.window().width();
    int last_height = app.window().height();
    float elapsed_seconds = 0.0F;

    app.run([&](float delta_seconds) {
        const auto& input = app.input().state();
        if (input.was_pressed(Key::Escape)) {
            AURORE_LOG_INFO("Sample", "Escape pressed, closing.");
            app.window().request_close();
            return;
        }

        if (input.was_pressed(Key::J)) {
            live_scene->save(save_path);
            AURORE_LOG_INFO("Sample", "Scene saved to {}", save_path.string());
        }
        if (input.was_pressed(Key::K)) {
            auto reloaded = std::make_unique<scene::Scene>();
            reloaded->load(save_path);
            // MeshRenderer now round-trips on its own (T007/T008) -
            // this only fills in any entity that still lacks one
            // (DemoColor never round-trips, so it's always
            // re-attached alongside).
            attach_default_renderables(reloaded->registry(), cube_mesh);
            live_scene = std::move(reloaded);
            AURORE_LOG_INFO("Sample", "Scene reloaded from {}", save_path.string());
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

        elapsed_seconds += delta_seconds;

        // Animate the root's local rotation each frame - a live,
        // visible proof that children move/rotate together with their
        // parent (WorldTransform propagation, spec 0011 R2), not just a
        // static screenshot.
        if (live_scene->registry().has<ecs::Transform>(root)) {
            ecs::Transform& root_transform = live_scene->registry().get<ecs::Transform>(root);
            root_transform.rotation =
                glm::angleAxis(elapsed_seconds * 0.6F, aurore::core::Vec3{0.0F, 1.0F, 0.0F});
        }

        scene::propagate_world_transforms(live_scene->registry());

        const core::Mat4 view_projection = camera.view_projection();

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

                for (auto [entity, transform, mesh_renderer, color_component] :
                     ecs::View<ecs::Transform, ecs::MeshRenderer, DemoColor>(
                         live_scene->registry())) {
                    (void)transform;

                    const assets::MeshAsset* mesh_asset = asset_manager.find(mesh_renderer.mesh);
                    if (mesh_asset == nullptr) {
                        continue; // stale/unknown AssetId - see attach_default_renderables' note.
                    }

                    const auto& world_transform =
                        live_scene->registry().get<scene::WorldTransform>(entity);
                    const core::Mat4 mvp = view_projection * world_transform.matrix;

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
    device->destroy_image(depth_image);
    device->destroy_buffer(index_buffer);
    device->destroy_buffer(vertex_buffer);
    device->destroy_pipeline(pipeline);

    AURORE_LOG_INFO("Sample", "Scene demo exiting cleanly.");
    return 0;
}
