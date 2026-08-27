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

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <glm/gtc/type_ptr.hpp>
#include <sstream>
#include <vector>

using aurore::platform::Application;
using aurore::platform::Key;
using aurore::platform::WindowDesc;
namespace rhi = aurore::rhi;
namespace rg = aurore::render_graph;
namespace core = aurore::core;
namespace lighting = aurore::lighting;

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
    const auto frag_spv = read_binary_file(
        find_shader_path("textured_mesh.frag.slang.DEBUG_HEATMAP=0,USE_ALPHA_TEST=0.spv"));
    // T012's debug heatmap variant - a separate pre-compiled pipeline,
    // toggled at runtime with the H key (no extra push-constant bytes
    // needed; the push constant is already at its 128-byte maximum).
    const auto heatmap_frag_spv = read_binary_file(
        find_shader_path("textured_mesh.frag.slang.DEBUG_HEATMAP=1,USE_ALPHA_TEST=0.spv"));
    const auto culling_comp_spv =
        read_binary_file(find_shader_path("light_culling.comp.slang.spv"));

    validate_descriptor_binding(
        find_shader_path("textured_mesh.frag.slang.DEBUG_HEATMAP=0,USE_ALPHA_TEST=0.json"),
        "textures", rhi::kBindlessDescriptorSet, rhi::kBindlessDescriptorBinding);
    validate_descriptor_binding(
        find_shader_path("textured_mesh.frag.slang.DEBUG_HEATMAP=0,USE_ALPHA_TEST=0.json"),
        "materials", rhi::kMaterialBufferDescriptorSet, rhi::kMaterialBufferDescriptorBinding);
    validate_descriptor_binding(
        find_shader_path("textured_mesh.frag.slang.DEBUG_HEATMAP=0,USE_ALPHA_TEST=0.json"),
        "lights", rhi::kLightBufferDescriptorSet, rhi::kLightBufferDescriptorBinding);
    validate_descriptor_binding(
        find_shader_path("textured_mesh.frag.slang.DEBUG_HEATMAP=0,USE_ALPHA_TEST=0.json"),
        "clusterRanges", rhi::kClusterRangeBufferDescriptorSet,
        rhi::kClusterRangeBufferDescriptorBinding);
    validate_descriptor_binding(
        find_shader_path("textured_mesh.frag.slang.DEBUG_HEATMAP=0,USE_ALPHA_TEST=0.json"),
        "lightIndexList", rhi::kLightIndexListBufferDescriptorSet,
        rhi::kLightIndexListBufferDescriptorBinding);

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

    rhi::ComputePipelineDesc culling_pipeline_desc{};
    culling_pipeline_desc.compute_shader = {
        .stage = rhi::ShaderStage::Compute,
        .spirv = culling_comp_spv,
        .entry_point = "main",
    };
    culling_pipeline_desc.push_constant_size = sizeof(CullingPushConstants);
    const rhi::PipelineHandle culling_pipeline =
        device->create_compute_pipeline(culling_pipeline_desc);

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

        device->render_frame([&](rhi::CommandList& cmd) {
            rg::RenderGraph graph;
            const rg::GraphImageHandle color =
                graph.import_swapchain_image(rhi::ResourceState::ColorAttachmentWrite);
            const rg::GraphImageHandle depth = graph.import_resource(depth_image, depth_state);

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
            color_depth_pass.writes = {
                {.resource = color, .usage = rg::Usage::ColorAttachment},
                {.resource = depth, .usage = rg::Usage::DepthAttachment},
            };
            color_depth_pass.execute = [&](rhi::CommandList& c) {
                const float clear_color[4] = {0.02F, 0.02F, 0.03F, 1.0F};
                c.begin_rendering(clear_color, depth_image, 1.0F);
                const rhi::PipelineHandle active_pipeline =
                    heatmap_enabled ? heatmap_pipeline : pipeline;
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
                {.resource = color, .usage = rg::Usage::ColorAttachment},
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
    device->destroy_pipeline(heatmap_pipeline);
    device->destroy_pipeline(culling_pipeline);
    device->destroy_texture(texture);

    AURORE_LOG_INFO("Sample", "Lighting demo exiting cleanly.");
    return 0;
}
