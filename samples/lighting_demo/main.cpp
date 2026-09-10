// samples/lighting_demo — M8 (spec 0008-lighting) R6/R7/T009/T013: proves
// the clustered forward-shading light-culling compute pass by rendering
// a grid of PBR objects lit by dozens of animated point lights plus the
// always-on directional light, sharing the SAME BRDF fragment shader as
// samples/pbr_demo (extended in T010 to read culled per-cluster light
// lists instead of a single hardcoded light).
//
// New sample (not a further extension of pbr_demo/textured_mesh_demo,
// which already carry their own concerns) - this is the only sample
// that actually dispatches the light-culling compute pass; the others
// rely on the RHI's zero-initialized cluster/light-index buffers
// (T010) to safely fall back to directional-only lighting.

#include <aurore/core/camera.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/lighting/cluster_config.hpp>
#include <aurore/lighting/light_data.hpp>
#include <aurore/materials/material_instance.hpp>
#include <aurore/platform/application.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/shader_system/reflection.hpp>
#include <aurore/shadows/cascade_data.hpp>
#include <aurore/shadows/cascade_math.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <glm/gtc/type_ptr.hpp>
#include <sstream>
#include <string>
#include <vector>

using aurore::platform::Application;
using aurore::platform::Key;
using aurore::platform::WindowDesc;
namespace rhi = aurore::rhi;
namespace rg = aurore::render_graph;
namespace core = aurore::core;
namespace lighting = aurore::lighting;
namespace shadows = aurore::shadows;

namespace {

struct Vertex {
    float pos[3];
    float uv[2];
    float normal[3];
};

// Matches the pipeline layout's push constant range exactly (see
// vulkan_pipeline.cpp / spec 0008 T010).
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

// Matches light_culling.comp.slang's CullingPushConstants exactly
// (spec 0008 T008/T009).
struct CullingPushConstants {
    float view[16];
    float near_plane = 0.1F;
    float far_plane = 100.0F;
    float tan_half_fov_y = 1.0F;
    float aspect = 16.0F / 9.0F;
    std::uint32_t light_count = 0;
    std::uint32_t _pad[3] = {0, 0, 0};
};
static_assert(sizeof(CullingPushConstants) == 96);

// Matches shadow_depth.vert.slang's PushConstants exactly (spec 0009
// T010) - just the shadow-casting cascade's own light-space
// view-projection matrix, well within the shared 128-byte push
// constant range (vulkan_pipeline.cpp) since this pipeline carries no
// other per-draw data.
struct ShadowPushConstants {
    float view_projection[16];
};
static_assert(sizeof(ShadowPushConstants) == 64);

// Small, self-contained UV sphere generator (spec 0007 T008, reused
// here unchanged per plan.md's guidance).
void append_uv_sphere(std::vector<Vertex>& vertices, std::vector<std::uint32_t>& indices,
                      core::Vec3 center, float radius, std::uint32_t rings, std::uint32_t sectors) {
    const std::uint32_t base_index = static_cast<std::uint32_t>(vertices.size());
    const float pi = 3.14159265358979323846F;

    for (std::uint32_t r = 0; r <= rings; ++r) {
        const float theta = pi * static_cast<float>(r) / static_cast<float>(rings);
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

// Spec 0009 T011: a simple hardcoded ground plane (two triangles) - the
// shadow-receiving surface plan.md identifies as needed for a
// meaningful visual demonstration (the sphere grid alone has no
// surface a viewer can use to judge shadow correctness). Reuses the
// existing Vertex format/mesh-buffer pattern exactly like
// append_uv_sphere above - appended to the same vertex/index buffers,
// with its own index offset/count entry alongside the spheres', so the
// existing per-mesh draw loops (shadow pass + color pass) render it
// with no further changes. `half_extent` is the plane's half-width/
// depth in the XZ plane; `y` is its (flat) height. `uv_repeat` tiles
// the UVs `uv_repeat` times across the plane (T014 finding, 2026-09-09:
// with uv_repeat = 1 the sample's only available texture,
// debug_uv.png - a UV-orientation debug checker with 4 large solid-
// color quadrants, never intended to cover a large continuous surface
// - stretches into giant flat-colored blocks that look identical with
// shadows on/off and were initially mistaken for a shadow-acne/
// clustered-light-culling bug; tiling it many times turns it into a
// small, visually neutral repeating checker so actual shading/shadow
// contact on the ground is legible). Winding is CCW when viewed from
// above (+Y), matching this sample's FrontFace::CounterClockwise +
// CullMode::Back pipeline state.
void append_ground_plane(std::vector<Vertex>& vertices, std::vector<std::uint32_t>& indices,
                         float y, float half_extent, float uv_repeat) {
    const std::uint32_t base_index = static_cast<std::uint32_t>(vertices.size());

    const struct {
        float x;
        float z;
        float u;
        float v;
    } corners[4] = {
        {-half_extent, -half_extent, 0.0F, 0.0F},
        {-half_extent, half_extent, 0.0F, uv_repeat},
        {half_extent, half_extent, uv_repeat, uv_repeat},
        {half_extent, -half_extent, uv_repeat, 0.0F},
    };

    for (const auto& corner : corners) {
        Vertex v{};
        v.pos[0] = corner.x;
        v.pos[1] = y;
        v.pos[2] = corner.z;
        v.normal[0] = 0.0F;
        v.normal[1] = 1.0F;
        v.normal[2] = 0.0F;
        v.uv[0] = corner.u;
        v.uv[1] = corner.v;
        vertices.push_back(v);
    }

    indices.push_back(base_index + 0);
    indices.push_back(base_index + 1);
    indices.push_back(base_index + 2);
    indices.push_back(base_index + 0);
    indices.push_back(base_index + 2);
    indices.push_back(base_index + 3);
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
    AURORE_LOG_INFO("Sample", "Starting Aurore lighting_demo sample (Milestone M8).");

    WindowDesc win_desc;
    win_desc.width = 1280;
    win_desc.height = 720;
    win_desc.title = "Aurore - Lighting Demo (M8)";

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

    const auto vert_spv = read_binary_file(find_shader_path("textured_mesh.vert.slang.spv"));
    // spec 0009 T013: ENABLE_SHADOWS=1 is this sample's default ("shadows
    // on", matching T012's pre-toggle behavior) - Key::G toggles to the
    // ENABLE_SHADOWS=0 variant loaded below (shadows_off_frag_spv).
    const auto frag_spv = read_binary_file(find_shader_path(
        "textured_mesh.frag.slang.DEBUG_HEATMAP=0,ENABLE_SHADOWS=1,USE_ALPHA_TEST=0.spv"));
    // T012's debug heatmap variant - a separate pre-compiled pipeline,
    // toggled at runtime with the H key (no extra push-constant bytes
    // needed; the push constant is already at its 128-byte maximum).
    // Compiled with ENABLE_SHADOWS=0: the heatmap branch returns before
    // `color` (and therefore the shadow factor) is ever used, so this
    // choice is visually irrelevant - fixed at 0 so only 3 total
    // pipeline variants are needed (not 4) to cover every combination
    // of the two independent toggles (see active_pipeline's selection
    // logic below).
    const auto heatmap_frag_spv = read_binary_file(find_shader_path(
        "textured_mesh.frag.slang.DEBUG_HEATMAP=1,ENABLE_SHADOWS=0,USE_ALPHA_TEST=0.spv"));
    // spec 0009 T013: Key::G's "shadows off" variant.
    const auto shadows_off_frag_spv = read_binary_file(find_shader_path(
        "textured_mesh.frag.slang.DEBUG_HEATMAP=0,ENABLE_SHADOWS=0,USE_ALPHA_TEST=0.spv"));
    const auto culling_comp_spv =
        read_binary_file(find_shader_path("light_culling.comp.slang.spv"));
    const auto shadow_vert_spv = read_binary_file(find_shader_path("shadow_depth.vert.slang.spv"));

    validate_descriptor_binding(
        find_shader_path(
            "textured_mesh.frag.slang.DEBUG_HEATMAP=0,ENABLE_SHADOWS=1,USE_ALPHA_TEST=0.json"),
        "textures", rhi::kBindlessDescriptorSet, rhi::kBindlessDescriptorBinding);
    validate_descriptor_binding(
        find_shader_path(
            "textured_mesh.frag.slang.DEBUG_HEATMAP=0,ENABLE_SHADOWS=1,USE_ALPHA_TEST=0.json"),
        "materials", rhi::kMaterialBufferDescriptorSet, rhi::kMaterialBufferDescriptorBinding);
    validate_descriptor_binding(
        find_shader_path(
            "textured_mesh.frag.slang.DEBUG_HEATMAP=0,ENABLE_SHADOWS=1,USE_ALPHA_TEST=0.json"),
        "lights", rhi::kLightBufferDescriptorSet, rhi::kLightBufferDescriptorBinding);
    validate_descriptor_binding(
        find_shader_path(
            "textured_mesh.frag.slang.DEBUG_HEATMAP=0,ENABLE_SHADOWS=1,USE_ALPHA_TEST=0.json"),
        "clusterRanges", rhi::kClusterRangeBufferDescriptorSet,
        rhi::kClusterRangeBufferDescriptorBinding);
    validate_descriptor_binding(
        find_shader_path(
            "textured_mesh.frag.slang.DEBUG_HEATMAP=0,ENABLE_SHADOWS=1,USE_ALPHA_TEST=0.json"),
        "lightIndexList", rhi::kLightIndexListBufferDescriptorSet,
        rhi::kLightIndexListBufferDescriptorBinding);
    validate_descriptor_binding(
        find_shader_path(
            "textured_mesh.frag.slang.DEBUG_HEATMAP=0,ENABLE_SHADOWS=1,USE_ALPHA_TEST=0.json"),
        "shadowCascades", rhi::kShadowCascadeBufferDescriptorSet,
        rhi::kShadowCascadeBufferDescriptorBinding);
    validate_descriptor_binding(
        find_shader_path(
            "textured_mesh.frag.slang.DEBUG_HEATMAP=0,ENABLE_SHADOWS=1,USE_ALPHA_TEST=0.json"),
        "shadowMap", rhi::kShadowMapArrayDescriptorSet, rhi::kShadowMapArrayDescriptorBinding);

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

    rhi::GraphicsPipelineDesc heatmap_pipeline_desc = pipeline_desc;
    heatmap_pipeline_desc.fragment_shader.spirv = heatmap_frag_spv;
    const rhi::PipelineHandle heatmap_pipeline =
        device->create_graphics_pipeline(heatmap_pipeline_desc);

    // spec 0009 T013: Key::G's "shadows off" pipeline.
    rhi::GraphicsPipelineDesc shadows_off_pipeline_desc = pipeline_desc;
    shadows_off_pipeline_desc.fragment_shader.spirv = shadows_off_frag_spv;
    const rhi::PipelineHandle shadows_off_pipeline =
        device->create_graphics_pipeline(shadows_off_pipeline_desc);

    rhi::ComputePipelineDesc culling_pipeline_desc{};
    culling_pipeline_desc.compute_shader = {
        .stage = rhi::ShaderStage::Compute,
        .spirv = culling_comp_spv,
        .entry_point = "main",
    };
    culling_pipeline_desc.push_constant_size = sizeof(CullingPushConstants);
    const rhi::PipelineHandle culling_pipeline =
        device->create_compute_pipeline(culling_pipeline_desc);

    // Shadow-casting depth-only pipeline (spec 0009 T010) - a minimal
    // vertex-only pipeline (no fragment shader, per plan.md/research.md:
    // no color output needed for a pure depth pass), reusing the
    // sphere grid's existing vertex format (only POSITION is actually
    // read by shadow_depth.vert.slang, but the vertex buffer's stride/
    // offsets are shared with the color pipeline's full Vertex layout -
    // only the attribute list differs, one entry instead of three).
    rhi::GraphicsPipelineDesc shadow_pipeline_desc{};
    shadow_pipeline_desc.vertex_shader = {
        .stage = rhi::ShaderStage::Vertex,
        .spirv = shadow_vert_spv,
        .entry_point = "main",
    };
    shadow_pipeline_desc.vertex_input = {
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
            },
    };
    shadow_pipeline_desc.topology = rhi::PrimitiveTopology::TriangleList;
    shadow_pipeline_desc.polygon_mode = rhi::PolygonMode::Fill;
    shadow_pipeline_desc.cull_mode = rhi::CullMode::None;
    shadow_pipeline_desc.front_face = rhi::FrontFace::CounterClockwise;
    shadow_pipeline_desc.depth_test_enable = true;
    shadow_pipeline_desc.depth_write_enable = true;
    shadow_pipeline_desc.depth_attachment_format = rhi::Format::D32_SFLOAT;
    shadow_pipeline_desc.depth_only = true;
    const rhi::PipelineHandle shadow_pipeline =
        device->create_graphics_pipeline(shadow_pipeline_desc);

    // Grid of PBR spheres (spec 0008 R6) - the point of this sample is
    // proving light culling, not material variety, so a small fixed
    // roughness/metallic grid is enough (reuses M7's mesh generator).
    constexpr std::uint32_t kRings = 20;
    constexpr std::uint32_t kSectors = 28;
    constexpr float kSphereRadius = 0.55F;
    constexpr int kGridDim = 3; // 3x3 = 9 spheres.
    constexpr float kSpacing = 2.2F;

    std::vector<Vertex> all_vertices;
    std::vector<std::uint32_t> all_indices;
    std::vector<std::uint32_t> sphere_index_offsets;
    std::vector<std::uint32_t> sphere_index_counts;
    std::vector<aurore::materials::MaterialInstance> materials;
    materials.reserve(kGridDim * kGridDim);

    for (int row = 0; row < kGridDim; ++row) {
        for (int col = 0; col < kGridDim; ++col) {
            const core::Vec3 center{
                (static_cast<float>(col) - 1.0F) * kSpacing,
                0.0F,
                (static_cast<float>(row) - 1.0F) * kSpacing,
            };
            sphere_index_offsets.push_back(static_cast<std::uint32_t>(all_indices.size()));
            append_uv_sphere(all_vertices, all_indices, center, kSphereRadius, kRings, kSectors);
            sphere_index_counts.push_back(static_cast<std::uint32_t>(all_indices.size()) -
                                          sphere_index_offsets.back());

            aurore::materials::MaterialParams params{};
            params.albedo[0] = 1.0F;
            params.albedo[1] = 1.0F;
            params.albedo[2] = 1.0F;
            params.albedo[3] = 1.0F;
            params.roughness = 0.45F;
            params.metallic = 0.0F;
            materials.emplace_back(*device, pipeline, params);
        }
    }

    // Spec 0009 T011: ground plane, appended to the same buffers/index-
    // arrays as the sphere grid above (see append_ground_plane) - large
    // enough to comfortably extend past the 3x3 grid's visual footprint
    // (spheres span roughly [-2.75, 2.75] in X/Z at kSpacing=2.2,
    // kSphereRadius=0.55), positioned tangent to the spheres' bottoms
    // (y = -kSphereRadius) so they visually rest on it. A distinct,
    // slightly rough, non-metallic material (a plausible "floor" look,
    // not physically significant for this milestone).
    {
        constexpr float kGroundHalfExtent = 6.0F;
        // T014 finding: tile the debug texture ~1 repeat per world unit
        // (2 * kGroundHalfExtent repeats total) instead of 1 giant
        // repeat across the whole plane - see append_ground_plane's
        // comment.
        constexpr float kGroundUvRepeat = 2.0F * kGroundHalfExtent;
        sphere_index_offsets.push_back(static_cast<std::uint32_t>(all_indices.size()));
        append_ground_plane(all_vertices, all_indices, -kSphereRadius, kGroundHalfExtent,
                            kGroundUvRepeat);
        sphere_index_counts.push_back(static_cast<std::uint32_t>(all_indices.size()) -
                                      sphere_index_offsets.back());

        aurore::materials::MaterialParams ground_params{};
        ground_params.albedo[0] = 0.6F;
        ground_params.albedo[1] = 0.6F;
        ground_params.albedo[2] = 0.65F;
        ground_params.albedo[3] = 1.0F;
        ground_params.roughness = 0.8F;
        ground_params.metallic = 0.0F;
        materials.emplace_back(*device, pipeline, ground_params);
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

    // Spec 0009 T010: the shadow-casting pipeline created above, the
    // device's real shadow map image array, and update_shadow_cascades()
    // are now exercised for real every frame below (the render loop's
    // 4 shadow-cascade PassDesc entries) — superseding the scratch
    // smoke test T006/T007/T009 used ahead of this real integration.

    // Lights (spec 0008 R6/T013): index 0 is the always-on directional
    // light; the rest are animated point lights orbiting the sphere
    // grid at varying radii/heights/speeds/colors, hardcoded in C++ (no
    // scene/ECS exists yet, per plan.md's "Light population" section).
    constexpr std::uint32_t kPointLightCount = 32; // within kMaxLights=64.
    static_assert(1 + kPointLightCount <= lighting::kMaxLights);

    std::vector<lighting::LightData> lights(1 + kPointLightCount);
    lights[0].type = static_cast<std::uint32_t>(lighting::LightType::Directional);
    lights[0].position_or_direction[0] = -0.3F;
    lights[0].position_or_direction[1] = -0.8F;
    lights[0].position_or_direction[2] = -0.4F;
    lights[0].color[0] = 1.0F;
    lights[0].color[1] = 0.97F;
    lights[0].color[2] = 0.92F;
    lights[0].intensity = 0.6F; // dimmer than pbr_demo's sun - point lights carry this scene.

    struct PointLightAnim {
        float radius;
        float height;
        float speed;
        float phase;
    };
    std::vector<PointLightAnim> anims(kPointLightCount);
    for (std::uint32_t i = 0; i < kPointLightCount; ++i) {
        anims[i].radius = 2.0F + 3.5F * (static_cast<float>(i % 7) / 6.0F);
        anims[i].height = -1.0F + 3.0F * (static_cast<float>((i * 3) % 5) / 4.0F);
        anims[i].speed = 0.3F + 0.5F * (static_cast<float>(i % 4) / 3.0F);
        anims[i].phase =
            2.0F * 3.14159265F * static_cast<float>(i) / static_cast<float>(kPointLightCount);

        lights[1 + i].type = static_cast<std::uint32_t>(lighting::LightType::Point);
        lights[1 + i].range = 2.2F;
        lights[1 + i].intensity = 6.0F;
        // Distinct hues per light so culling's effect (which lights
        // reach which sphere) is visually obvious.
        const float hue = static_cast<float>(i) / static_cast<float>(kPointLightCount);
        lights[1 + i].color[0] = 0.5F + 0.5F * std::cos(2.0F * 3.14159265F * hue);
        lights[1 + i].color[1] = 0.5F + 0.5F * std::cos(2.0F * 3.14159265F * (hue + 0.33F));
        lights[1 + i].color[2] = 0.5F + 0.5F * std::cos(2.0F * 3.14159265F * (hue + 0.67F));
    }

    rhi::ImageHandle depth_image{};
    int depth_width = 0;
    int depth_height = 0;
    rhi::ResourceState depth_state = rhi::ResourceState::Undefined;

    // Spec 0009 T010: the device's real shadow map image array (T009)
    // is Undefined until this sample's first frame writes to it.
    rhi::ResourceState shadow_map_state = rhi::ResourceState::Undefined;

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

    core::Camera camera{};
    camera.position = core::Vec3{0.0F, 3.5F, 8.0F};
    camera.target = core::Vec3{0.0F, 0.0F, 0.0F};
    camera.near_plane = 0.1F;
    camera.far_plane = 40.0F;
    camera.aspect =
        static_cast<float>(app.window().width()) / static_cast<float>(app.window().height());

    int last_width = app.window().width();
    int last_height = app.window().height();
    float elapsed_seconds = 0.0F;
    bool heatmap_enabled = false;
    // spec 0009 T013: default matches this shader's pre-toggle behavior
    // (shadows always sampled, see textured_mesh.frag.slang's
    // ENABLE_SHADOWS default).
    bool shadows_enabled = true;

    app.run([&](float delta_seconds) {
        const auto& input = app.input().state();
        if (input.was_pressed(Key::Escape)) {
            AURORE_LOG_INFO("Sample", "Escape pressed, closing.");
            app.window().request_close();
            return;
        }
        if (input.was_pressed(Key::H)) {
            heatmap_enabled = !heatmap_enabled;
            AURORE_LOG_INFO("Sample", "Per-cluster light-count heatmap {} (spec 0008 T012).",
                            heatmap_enabled ? "enabled" : "disabled");
        }
        if (input.was_pressed(Key::G)) {
            shadows_enabled = !shadows_enabled;
            AURORE_LOG_INFO("Sample", "Cascaded shadow mapping {} (spec 0009 T013).",
                            shadows_enabled ? "enabled" : "disabled");
        }

        elapsed_seconds += delta_seconds;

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

        // Animate point lights (orbiting the sphere grid) and re-upload
        // every frame - this is what makes which-lights-affect-which-
        // cluster change frame to frame, proving culling is live, not
        // just present in code (spec 0008 R7).
        for (std::uint32_t i = 0; i < kPointLightCount; ++i) {
            const float angle = anims[i].phase + elapsed_seconds * anims[i].speed;
            lights[1 + i].position_or_direction[0] = anims[i].radius * std::cos(angle);
            lights[1 + i].position_or_direction[1] = anims[i].height;
            lights[1 + i].position_or_direction[2] = anims[i].radius * std::sin(angle);
        }
        device->update_lights(lights.data(), static_cast<std::uint32_t>(lights.size()));

        const core::Mat4 view_projection = camera.view_projection();
        const core::Mat4 view = camera.view();
        const core::Vec3 camera_forward_vec = core::normalize(camera.target - camera.position);

        // Spec 0009 T010: compute this frame's cascade splits/view-
        // projections from the current camera and the directional
        // light's direction (lights[0], the always-on directional
        // light set up above), then upload them to the GPU. Recomputed
        // every frame (no caching, per spec.md's non-goals) since the
        // camera moves.
        const core::Vec3 light_direction{
            lights[0].position_or_direction[0],
            lights[0].position_or_direction[1],
            lights[0].position_or_direction[2],
        };
        const auto cascade_splits = shadows::compute_cascade_splits<shadows::kCascadeCount>(
            camera.near_plane, camera.far_plane, 0.5F);
        std::array<shadows::ShadowCascadeData, shadows::kCascadeCount> cascades{};
        for (std::uint32_t i = 0; i < shadows::kCascadeCount; ++i) {
            const float cascade_near = (i == 0) ? camera.near_plane : cascade_splits[i - 1];
            const float cascade_far = cascade_splits[i];
            cascades[i] = shadows::compute_cascade_view_projection(
                camera, cascade_near, cascade_far, light_direction, shadows::kShadowMapResolution);
        }
        device->update_shadow_cascades(cascades.data(), shadows::kCascadeCount);

        device->render_frame([&](rhi::CommandList& cmd) {
            rg::RenderGraph graph;
            const rg::GraphImageHandle color =
                graph.import_swapchain_image(rhi::ResourceState::ColorAttachmentWrite);
            const rg::GraphImageHandle depth = graph.import_resource(depth_image, depth_state);
            const rg::GraphImageHandle shadow_map =
                graph.import_resource(device->shadow_map_image(), shadow_map_state);

            // Shadow-casting depth-only passes (spec 0009 T010) - one
            // per cascade, declared FIRST (plan.md's "Shadow pass"
            // section: executes before the light-culling compute pass
            // and the color pass). Four separate PassDesc entries
            // (declaration order deterministic scheduling, mirrors M8
            // T006's Kahn's-algorithm tie-breaking precedent), each
            // writing one specific layer of the same shadow_map
            // GraphImageHandle - compile()'s whole-resource state
            // tracking (spec 0009 T008) derives exactly one barrier
            // before the first cascade (Undefined/ShaderReadOnly ->
            // DepthAttachmentWrite) and none between cascades.
            for (std::uint32_t cascade_index = 0; cascade_index < shadows::kCascadeCount;
                 ++cascade_index) {
                rg::PassDesc shadow_pass{};
                shadow_pass.name = "shadow_cascade_" + std::to_string(cascade_index);
                shadow_pass.writes = {
                    {.resource = shadow_map,
                     .usage = rg::Usage::DepthAttachmentLayer,
                     .layer = cascade_index},
                };
                shadow_pass.execute = [&, cascade_index](rhi::CommandList& c) {
                    c.begin_shadow_rendering(device->shadow_map_image(), cascade_index,
                                             shadows::kShadowMapResolution, 1.0F);
                    c.bind_pipeline(shadow_pipeline);
                    c.bind_vertex_buffer(vertex_buffer);
                    c.bind_index_buffer(index_buffer);

                    ShadowPushConstants shadow_push{};
                    std::memcpy(shadow_push.view_projection,
                                cascades[cascade_index].view_projection,
                                sizeof(shadow_push.view_projection));
                    c.push_constants(shadow_pipeline, &shadow_push, sizeof(shadow_push));

                    for (std::size_t i = 0; i < materials.size(); ++i) {
                        c.draw_indexed(sphere_index_counts[i], sphere_index_offsets[i]);
                    }

                    c.end_rendering();
                };
                graph.add_pass(std::move(shadow_pass));
            }

            // Light-culling compute pass (spec 0008 T009) - declared
            // FIRST, before the color+depth pass: this render graph's
            // Kahn's-algorithm topological sort breaks ties by
            // declaration index (verified by reading render_graph.cpp,
            // T006), so with no shared GraphImageHandle resource
            // between this pass and the color pass, declaring it first
            // deterministically schedules it first. No new PassType was
            // added to the render graph (T006's documented deviation) -
            // this is an ordinary PassDesc whose execute() calls
            // bind_pipeline/push_constants/dispatch, exactly mirroring
            // a graphics pass's bind_pipeline/draw_indexed shape.
            rg::PassDesc culling_pass{};
            culling_pass.name = "light_culling";
            culling_pass.execute = [&](rhi::CommandList& c) {
                c.bind_pipeline(culling_pipeline);

                CullingPushConstants culling_pc{};
                std::memcpy(culling_pc.view, glm::value_ptr(view), sizeof(culling_pc.view));
                culling_pc.near_plane = camera.near_plane;
                culling_pc.far_plane = camera.far_plane;
                culling_pc.tan_half_fov_y = std::tan(camera.fov_radians * 0.5F);
                culling_pc.aspect = camera.aspect;
                culling_pc.light_count = static_cast<std::uint32_t>(lights.size());
                c.push_constants(culling_pipeline, &culling_pc, sizeof(culling_pc));

                c.dispatch(lighting::kClusterGridX, lighting::kClusterGridY,
                           lighting::kClusterGridZ);

                // Explicit compute-write -> fragment-read barrier (spec
                // 0008 T006's documented deviation: the render graph
                // doesn't track these GPU-internal buffers as
                // resources, so this is a manual, not auto-derived,
                // Synchronization2 barrier).
                c.memory_barrier(rhi::ResourceState::ComputeWrite,
                                 rhi::ResourceState::ShaderReadOnly);
            };
            graph.add_pass(std::move(culling_pass));

            rg::PassDesc color_depth_pass{};
            color_depth_pass.name = "color_depth";
            color_depth_pass.reads = {
                // Spec 0009 T010: declares the color pass's dependency
                // on all 4 shadow cascades being written first (the
                // render graph derives the DepthAttachmentWrite ->
                // ShaderReadOnly barrier from this + the writes above) -
                // not yet actually sampled by the fragment shader
                // (T012's job), but the barrier must already be
                // correctly scheduled ahead of that.
                {.resource = shadow_map, .usage = rg::Usage::SampledArray, .layer = std::nullopt},
            };
            color_depth_pass.writes = {
                {.resource = color, .usage = rg::Usage::ColorAttachment, .layer = std::nullopt},
                {.resource = depth, .usage = rg::Usage::DepthAttachment, .layer = std::nullopt},
            };
            color_depth_pass.execute = [&](rhi::CommandList& c) {
                const float clear_color[4] = {0.02F, 0.02F, 0.03F, 1.0F};
                c.begin_rendering(clear_color, depth_image, 1.0F);
                const rhi::PipelineHandle active_pipeline =
                    heatmap_enabled ? heatmap_pipeline
                                    : (shadows_enabled ? pipeline : shadows_off_pipeline);
                c.bind_pipeline(active_pipeline);
                c.bind_vertex_buffer(vertex_buffer);
                c.bind_index_buffer(index_buffer);

                for (std::size_t i = 0; i < materials.size(); ++i) {
                    PushConstants push{};
                    std::memcpy(push.view_projection, glm::value_ptr(view_projection),
                                sizeof(push.view_projection));
                    push.bindless_texture_index = texture.bindless_index;
                    push.material_index = materials[i].material_index();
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
                    c.push_constants(active_pipeline, &push, sizeof(push));
                    c.draw_indexed(sphere_index_counts[i], sphere_index_offsets[i]);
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
            // Spec 0009 T010: the color pass's SampledArray read was the
            // shadow map's last access this frame, so it ends in
            // ShaderReadOnly (mirrors depth_state's own update above).
            shadow_map_state = rhi::ResourceState::ShaderReadOnly;
        });
    });

    device->wait_idle();
    materials.clear();
    device->destroy_image(depth_image);
    device->destroy_buffer(index_buffer);
    device->destroy_buffer(vertex_buffer);
    device->destroy_pipeline(pipeline);
    device->destroy_pipeline(heatmap_pipeline);
    device->destroy_pipeline(shadows_off_pipeline);
    device->destroy_pipeline(culling_pipeline);
    device->destroy_pipeline(shadow_pipeline);
    device->destroy_texture(texture);

    AURORE_LOG_INFO("Sample", "Lighting demo exiting cleanly.");
    return 0;
}
