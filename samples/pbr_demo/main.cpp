// samples/pbr_demo — M7 (spec 0007-pbr) R7/T009: proves the
// Cook-Torrance BRDF (implemented in textured_mesh.frag.slang, T006)
// responds correctly to roughness/metallic by rendering a grid of
// spheres spanning 3 roughness values x 2 metallic values, lit by one
// hardcoded directional light + constant ambient (T004/T005), sharing
// the SAME pipeline/shaders as samples/textured_mesh_demo (this sample
// adds no new shader).
//
// Deliberately a new, separate sample rather than a further extension
// of textured_mesh_demo (plan.md's "Sample integration" section) -
// that sample already carries M4's texture-reload loop, M5's hot-reload
// wiring, and M6's two-material + create/destroy loop; a roughness/
// metallic grid on top would make its main.cpp unreasonably
// mixed-concern (same threshold M6's plan.md flagged for its own
// sample decision).
//
// Mesh (spec 0007 T008): a small, self-contained UV sphere generator
// (no new mesh *system*, no asset importer). Each sphere's world
// position is baked directly into its vertex data at generation time
// (this sample's shaders have no per-object model matrix - the vertex
// position IS the world position, per T002's finding) - avoiding any
// RHI/push-constant change; all 6 spheres share one combined vertex/
// index buffer, drawn via 6 draw_indexed() calls using absolute vertex
// indices (CommandList::draw_indexed's first_index, added in M6 T009,
// selects each sphere's index range).
//
// M10 (spec 0010-ecs) T009: the sphere grid's scene data (one entity
// per sphere, `Transform` + `MeshRenderer` components) is sourced from
// an `aurore::ecs::Registry` instead of the parallel
// `sphere_index_offsets`/`sphere_index_counts`/`materials` arrays this
// sample previously hand-rolled directly. A per-frame "render sync"
// step queries `registry.view<Transform, MeshRenderer>()` and issues
// the exact same draw calls/push-constant uploads as before - a
// replacement of the data source only; the render graph, draw-call
// mechanism, and every RHI type are unchanged (spec 0010 R6). `Transform`
// is populated with each sphere's baked-in world position for
// informational/demonstration purposes - it is not applied as a model
// matrix (this sample's shader has none, see above), consistent with
// this sample's existing "no per-object model matrix" design.

#include <aurore/assets/asset_manager.hpp>
#include <aurore/core/camera.hpp>
#include <aurore/core/light_units.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/ecs/components.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/lighting/light_data.hpp>
#include <aurore/materials/material_instance.hpp>
#include <aurore/platform/application.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/shader_system/reflection.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <glm/gtc/type_ptr.hpp>
#include <sstream>
#include <unordered_map>
#include <vector>

using aurore::platform::Application;
using aurore::platform::Key;
using aurore::platform::WindowDesc;
namespace rhi = aurore::rhi;
namespace rg = aurore::render_graph;
namespace core = aurore::core;
namespace ecs = aurore::ecs;
namespace assets = aurore::assets;

namespace {

struct Vertex {
    float pos[3];
    float uv[2];
    float normal[3];
};

// Matches the pipeline layout's push constant range exactly (see
// vulkan_pipeline.cpp / spec 0006 T004 / spec 0007 T002 / spec 0008
// T010's camera_forward/screen dimensions/near/far additions).
struct PushConstants {
    float view_projection[16];
    std::uint32_t bindless_texture_index;
    std::uint32_t material_index = 0;
    std::uint32_t _padding[2];
    float camera_position[3] = {0.0F, 0.0F, 0.0F};
    float _padding2 = 0.0F;
    float camera_forward[3] = {0.0F, 0.0F, -1.0F};
    float screen_width = 0.0F;
    float screen_height = 0.0F;
    float near_plane = 0.1F;
    float far_plane = 100.0F;
    float _padding3 = 0.0F;
};
static_assert(sizeof(PushConstants) == 128);

// Small, self-contained UV sphere generator (spec 0007 T008) - appends
// this sphere's vertices/indices to the shared combined buffers,
// baking `center`/`radius` directly into vertex positions (world-space,
// no model matrix exists) and offsetting indices by the vertices
// already present so the combined index buffer stays valid absolute
// indices throughout.
void append_uv_sphere(std::vector<Vertex>& vertices, std::vector<std::uint32_t>& indices,
                      core::Vec3 center, float radius, std::uint32_t rings, std::uint32_t sectors) {
    const std::uint32_t base_index = static_cast<std::uint32_t>(vertices.size());
    const float pi = 3.14159265358979323846F;

    for (std::uint32_t r = 0; r <= rings; ++r) {
        const float theta = pi * static_cast<float>(r) / static_cast<float>(rings); // 0..pi
        const float sin_theta = std::sin(theta);
        const float cos_theta = std::cos(theta);
        for (std::uint32_t s = 0; s <= sectors; ++s) {
            const float phi = 2.0F * pi * static_cast<float>(s) / static_cast<float>(sectors);
            const float x = sin_theta * std::cos(phi);
            const float y = cos_theta;
            const float z = sin_theta * std::sin(phi);

            Vertex v{};
            v.pos[0] = center.x + radius * x;
            v.pos[1] = center.y + radius * y;
            v.pos[2] = center.z + radius * z;
            v.normal[0] = x;
            v.normal[1] = y;
            v.normal[2] = z;
            v.uv[0] = static_cast<float>(s) / static_cast<float>(sectors);
            v.uv[1] = static_cast<float>(r) / static_cast<float>(rings);
            vertices.push_back(v);
        }
    }

    const std::uint32_t verts_per_ring = sectors + 1;
    for (std::uint32_t r = 0; r < rings; ++r) {
        for (std::uint32_t s = 0; s < sectors; ++s) {
            const std::uint32_t i0 = base_index + r * verts_per_ring + s;
            const std::uint32_t i1 = i0 + verts_per_ring;
            indices.push_back(i0);
            indices.push_back(i1);
            indices.push_back(i0 + 1);
            indices.push_back(i0 + 1);
            indices.push_back(i1);
            indices.push_back(i1 + 1);
        }
    }
}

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

std::filesystem::path find_shader_path(const std::string& filename) {
    return std::filesystem::path(AURORE_SHADERS_DIR) / filename;
}

// Mirrors samples/textured_mesh_demo/main.cpp's helper of the same name
// (spec 0005 T015, generalized spec 0006 T008) - duplicated rather than
// shared since neither sample links against the other and a shared
// sample-utility library does not exist yet; not worth introducing one
// for a single ~30-line helper (would be speculative infrastructure for
// two call sites).
void validate_descriptor_binding(const std::filesystem::path& reflection_json_path,
                                 const std::string& parameter_name, std::uint32_t expected_set,
                                 std::uint32_t expected_binding) {
    std::ifstream stream(reflection_json_path);
    if (!stream.is_open()) {
        AURORE_LOG_FATAL("Sample", "Failed to open shader reflection JSON: {}",
                         reflection_json_path.string());
        throw std::runtime_error("Failed to open shader reflection JSON: " +
                                 reflection_json_path.string());
    }
    std::ostringstream buffer;
    buffer << stream.rdbuf();

    const auto reflection = aurore::shader_system::parse_reflection_json(buffer.str());
    const aurore::shader_system::ShaderParameter* param = nullptr;
    for (const auto& p : reflection.parameters) {
        if (p.name == parameter_name) {
            param = &p;
            break;
        }
    }

    if (param == nullptr) {
        AURORE_LOG_FATAL("Sample", "Shader reflection for '{}' has no parameter named '{}'.",
                         reflection_json_path.string(), parameter_name);
        throw std::runtime_error("Shader reflection missing expected parameter: " + parameter_name);
    }

    if (param->set != expected_set || param->binding != expected_binding) {
        AURORE_LOG_FATAL(
            "Sample",
            "Shader '{}' parameter '{}' is bound at set={}, binding={}, but the RHI expects "
            "set={}, binding={}. Update the shader's [[vk::binding(...)]] to match.",
            reflection_json_path.string(), parameter_name, param->set, param->binding, expected_set,
            expected_binding);
        throw std::runtime_error("Shader/RHI descriptor binding mismatch for: " + parameter_name);
    }
}

} // namespace

int main() {
    aurore::core::Log::init();
    AURORE_LOG_INFO("Sample", "Starting Aurore pbr_demo sample (Milestone M7).");

    WindowDesc win_desc;
    win_desc.width = 1280;
    win_desc.height = 720;
    win_desc.title = "Aurore - PBR Demo (M7)";

    Application app(win_desc);

    rhi::DeviceDesc device_desc{};
    device_desc.native_window_handle = app.window().native_handle();
    device_desc.width = app.window().width();
    device_desc.height = app.window().height();
    device_desc.enable_validation = true;

    auto device = rhi::Device::create(device_desc);

    rhi::Texture texture =
        device->create_texture_from_file(find_data_path("assets/textures/debug_uv.png"));
    if (!texture.valid()) {
        AURORE_LOG_FATAL("Sample", "Failed to load debug_uv.png texture.");
        return 1;
    }

    // Reuses textured_mesh_demo's shaders unchanged - no new shader for
    // this sample (per this file's header comment).
    const auto vert_spv =
        read_binary_file(find_shader_path("textured_mesh.vert.slang.INSTANCED_TRANSFORM=0.spv"));
    const auto frag_spv = read_binary_file(
        find_shader_path("textured_mesh.frag.slang.DEBUG_HEATMAP=0,ENABLE_SHADOWS=0,ENTITY_ID_"
                         "OUTPUT=0,INSTANCED_TRANSFORM=0,USE_ALPHA_TEST=0.spv"));

    validate_descriptor_binding(
        find_shader_path("textured_mesh.frag.slang.DEBUG_HEATMAP=0,ENABLE_SHADOWS=0,ENTITY_ID_"
                         "OUTPUT=0,INSTANCED_TRANSFORM=0,USE_ALPHA_TEST=0.json"),
        "textures", rhi::kBindlessDescriptorSet, rhi::kBindlessDescriptorBinding);
    validate_descriptor_binding(
        find_shader_path("textured_mesh.frag.slang.DEBUG_HEATMAP=0,ENABLE_SHADOWS=0,ENTITY_ID_"
                         "OUTPUT=0,INSTANCED_TRANSFORM=0,USE_ALPHA_TEST=0.json"),
        "materials", rhi::kMaterialBufferDescriptorSet, rhi::kMaterialBufferDescriptorBinding);
    validate_descriptor_binding(
        find_shader_path("textured_mesh.frag.slang.DEBUG_HEATMAP=0,ENABLE_SHADOWS=0,ENTITY_ID_"
                         "OUTPUT=0,INSTANCED_TRANSFORM=0,USE_ALPHA_TEST=0.json"),
        "lights", rhi::kLightBufferDescriptorSet, rhi::kLightBufferDescriptorBinding);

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
                    .format = rhi::Format::R32G32_SFLOAT,
                    .offset = static_cast<std::uint32_t>(offsetof(Vertex, uv)),
                },
                rhi::VertexAttribute{
                    .location = 2,
                    .binding = 0,
                    .format = rhi::Format::R32G32B32_SFLOAT,
                    .offset = static_cast<std::uint32_t>(offsetof(Vertex, normal)),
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

    // Grid: 3 roughness values x 2 metallic values (R7's minimum).
    constexpr float kRoughnessValues[3] = {0.05F, 0.35F, 0.9F};
    constexpr float kMetallicValues[2] = {0.0F, 1.0F};
    constexpr std::uint32_t kRings = 24;
    constexpr std::uint32_t kSectors = 32;
    constexpr float kSphereRadius = 0.6F;
    constexpr float kColumnSpacing = 1.6F;
    constexpr float kRowSpacing = 1.8F;

    std::vector<Vertex> all_vertices;
    std::vector<std::uint32_t> all_indices;
    std::vector<std::uint32_t> sphere_index_offsets;
    std::vector<std::uint32_t> sphere_index_counts;
    std::vector<core::Vec3> sphere_centers;
    std::vector<aurore::materials::MaterialInstance> materials;
    materials.reserve(std::size(kRoughnessValues) * std::size(kMetallicValues));

    for (std::size_t row = 0; row < std::size(kMetallicValues); ++row) {
        for (std::size_t col = 0; col < std::size(kRoughnessValues); ++col) {
            const core::Vec3 center{
                (static_cast<float>(col) - 1.0F) * kColumnSpacing,
                (static_cast<float>(row) - 0.5F) * kRowSpacing,
                0.0F,
            };
            sphere_centers.push_back(center);
            sphere_index_offsets.push_back(static_cast<std::uint32_t>(all_indices.size()));
            append_uv_sphere(all_vertices, all_indices, center, kSphereRadius, kRings, kSectors);
            sphere_index_counts.push_back(static_cast<std::uint32_t>(all_indices.size()) -
                                          sphere_index_offsets.back());

            aurore::materials::MaterialParams params{};
            params.albedo[0] = 1.0F;
            params.albedo[1] = 1.0F;
            params.albedo[2] = 1.0F;
            params.albedo[3] = 1.0F;
            params.roughness = kRoughnessValues[col];
            params.metallic = kMetallicValues[row];
            materials.emplace_back(*device, pipeline, params);
        }
    }

    rhi::BufferDesc vbo_desc{};
    vbo_desc.size = all_vertices.size() * sizeof(Vertex);
    vbo_desc.usage = rhi::BufferUsage::VertexBuffer | rhi::BufferUsage::TransferDst;
    vbo_desc.memory = rhi::MemoryUsage::GpuOnly;
    const rhi::BufferHandle vertex_buffer = device->create_buffer(vbo_desc);
    device->upload_buffer_data(vertex_buffer, 0, all_vertices.data(),
                               static_cast<std::size_t>(vbo_desc.size));

    rhi::BufferDesc ibo_desc{};
    ibo_desc.size = all_indices.size() * sizeof(std::uint32_t);
    ibo_desc.usage = rhi::BufferUsage::IndexBuffer | rhi::BufferUsage::TransferDst;
    ibo_desc.memory = rhi::MemoryUsage::GpuOnly;
    const rhi::BufferHandle index_buffer = device->create_buffer(ibo_desc);
    device->upload_buffer_data(index_buffer, 0, all_indices.data(),
                               static_cast<std::size_t>(ibo_desc.size));

    // ECS-backed scene data (spec 0010 T009): one entity per sphere,
    // Transform (informational world position) + MeshRenderer (this
    // sphere's slice of the shared vertex/index buffers); its
    // MaterialInstance stays owned by the `materials`
    // vector above. Replaces the sample's previous direct reliance on
    // sphere_index_offsets/sphere_index_counts/materials being iterated
    // in lockstep - the render-sync loop below queries the registry
    // instead.
    //
    // spec 0014-asset-pipeline-foundation T007: all 6 spheres share ONE
    // combined vertex/index buffer (uploaded above), registered here as
    // a single procedural MeshAsset (no source glTF file - every sphere
    // is generated by the identical append_uv_sphere() call, so every
    // slice's index count is the same, which is exactly what makes one
    // shared AssetId + per-entity `first_index` correct here - see
    // MeshRenderer's own header comment for the general rule this is
    // an instance of).
    assets::AssetManager asset_manager(*device);
    const assets::AssetId sphere_mesh = asset_manager.register_procedural_mesh(assets::MeshAsset{
        .vertex_buffer = vertex_buffer,
        .index_buffer = index_buffer,
        .index_count = sphere_index_counts.front(),
    });

    // The sample owns the material of each sphere in `materials` above; the scene stores no
    // material (ADR-0021 section 6), so the render-sync loop finds a sphere's device material
    // slot through this local table keyed by the entity index.
    std::unordered_map<std::uint32_t, std::uint32_t> material_index_by_entity;
    ecs::Registry registry;
    for (std::size_t i = 0; i < materials.size(); ++i) {
        const ecs::Entity sphere = registry.create();
        registry.emplace<ecs::Transform>(sphere, ecs::Transform{.position = sphere_centers[i]});
        registry.emplace<ecs::MeshRenderer>(sphere, ecs::MeshRenderer{
                                                        .mesh = sphere_mesh,
                                                        .first_index = sphere_index_offsets[i],
                                                    });
        material_index_by_entity.emplace(sphere.index, materials[i].material_index());
    }

    // One hardcoded directional light (spec 0008 T007 - replaces M7's
    // LightParams with an array of LightData; only index 0 is
    // populated until T009's lighting_demo adds point lights) - set
    // once at startup, never per-frame.
    aurore::lighting::LightData sun{};
    sun.position_or_direction[0] = -0.35F;
    sun.position_or_direction[1] = -0.75F;
    sun.position_or_direction[2] = -0.55F;
    sun.color[0] = 1.0F;
    sun.color[1] = 0.96F;
    sun.color[2] = 0.9F;
    sun.intensity =
        3.0F *
        aurore::core::kRelativeIntensityScale; // lux at the default EV100 15 (ADR-0033 section 5)
    sun.type = static_cast<std::uint32_t>(aurore::lighting::LightType::Directional);
    device->update_lights(&sun, 1);

    rhi::ImageHandle depth_image{};
    int depth_width = 0;
    int depth_height = 0;
    rhi::ResourceState depth_state = rhi::ResourceState::Undefined;

    auto recreate_depth_image_if_needed = [&](int width, int height) {
        // Guard against a zero-sized window (e.g. minimized) - creating
        // a 0x0 image is invalid and fails with
        // VK_ERROR_INITIALIZATION_FAILED. Keep the existing depth image
        // (if any) until a real size is reported again; render_frame()
        // already skips rendering entirely while the window is
        // zero-sized (see VulkanDevice::render_frame), so leaving the
        // old depth image around briefly is harmless.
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

    // Fixed camera angle chosen to show specular highlights clearly
    // across the whole grid (plan.md's sample integration section).
    core::Camera camera{};
    camera.position = core::Vec3{0.0F, 0.5F, 6.5F};
    camera.target = core::Vec3{0.0F, 0.0F, 0.0F};
    camera.aspect =
        static_cast<float>(app.window().width()) / static_cast<float>(app.window().height());

    int last_width = app.window().width();
    int last_height = app.window().height();

    app.run([&](float /*delta_seconds*/) {
        const auto& input = app.input().state();
        if (input.was_pressed(Key::Escape)) {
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
            camera.aspect =
                static_cast<float>(cur_width) / static_cast<float>(cur_height > 0 ? cur_height : 1);
        }

        const core::Mat4 view_projection = camera.view_projection();
        const core::Vec3 camera_forward_vec = core::normalize(camera.target - camera.position);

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

                for (auto [entity, transform, mesh_renderer] :
                     ecs::View<ecs::Transform, ecs::MeshRenderer>(registry)) {
                    (void)transform; // informational only - not used as a model matrix (see header
                                     // comment).

                    const assets::MeshAsset* mesh_asset = asset_manager.find(mesh_renderer.mesh);
                    if (mesh_asset == nullptr) {
                        continue; // should never happen - every entity's mesh was registered above.
                    }

                    PushConstants push{};
                    std::memcpy(push.view_projection, glm::value_ptr(view_projection),
                                sizeof(push.view_projection));
                    push.bindless_texture_index = texture.bindless_index;
                    push.material_index = material_index_by_entity.at(entity.index);
                    push.camera_position[0] = camera.position.x;
                    push.camera_position[1] = camera.position.y;
                    push.camera_position[2] = camera.position.z;
                    push.camera_forward[0] = camera_forward_vec.x;
                    push.camera_forward[1] = camera_forward_vec.y;
                    push.camera_forward[2] = camera_forward_vec.z;
                    push.screen_width = static_cast<float>(cur_width);
                    push.screen_height = static_cast<float>(cur_height);
                    push.near_plane = camera.near_plane;
                    push.far_plane = camera.far_plane;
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
    materials.clear();
    device->destroy_image(depth_image);
    device->destroy_buffer(index_buffer);
    device->destroy_buffer(vertex_buffer);
    device->destroy_pipeline(pipeline);
    device->destroy_texture(texture);

    AURORE_LOG_INFO("Sample", "PBR demo exiting cleanly.");
    return 0;
}
