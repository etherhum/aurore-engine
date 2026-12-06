// samples/lighting_demo — M8 (spec 0008-lighting) R6/R7/T009/T013: proves
// the clustered forward-shading light-culling compute pass by rendering
// a grid of PBR objects lit by dozens of animated point lights plus the
// always-on directional light, sharing the SAME BRDF fragment shader as
// samples/pbr_demo (extended in T010 to read culled per-cluster light
// lists instead of a single hardcoded light).
//
// 0021:T001a (ADR-0020): the lit pipelines, light culling, cascade
// fitting/shadow passes and instance feed now live in the reusable
// aurore::scene_renderer module (the same renderer the editor will use);
// this sample keeps its scene (the sphere grid, the ground, the animated
// lights), the render-graph scheduling of the passes and the Key::H/Key::G
// toggles, and records the renderer's passes from its graph passes.

#include <aurore/core/camera.hpp>
#include <aurore/core/light_units.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/lighting/cluster_config.hpp>
#include <aurore/lighting/light_data.hpp>
#include <aurore/materials/material_instance.hpp>
#include <aurore/platform/application.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>
#include <aurore/shadows/cascade_data.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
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
namespace sr = aurore::scene_renderer;

namespace {

// Position stream (binding 0) and normal/uv/tangent attribute stream (binding 1) of the
// renderer's vertex layout (ADR-0020 section 3, ADR-0021 section 5); the attribute stream
// matches assets::MeshAttributeVertex.
struct PositionVertex {
    float pos[3];
};
struct AttributeVertex {
    float normal[3];
    float uv[2];
    float tangent[4];
};
static_assert(sizeof(PositionVertex) == 12);
static_assert(sizeof(AttributeVertex) == 36);

struct MeshStreams {
    std::vector<PositionVertex> positions;
    std::vector<AttributeVertex> attributes;
};

// Small, self-contained UV sphere generator (spec 0007 T008, reused
// here unchanged per plan.md's guidance).
void append_uv_sphere(MeshStreams& mesh, std::vector<std::uint32_t>& indices, core::Vec3 center,
                      float radius, std::uint32_t rings, std::uint32_t sectors) {
    const std::uint32_t base_index = static_cast<std::uint32_t>(mesh.positions.size());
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

            PositionVertex position{};
            position.pos[0] = center.x + radius * x;
            position.pos[1] = center.y + radius * y;
            position.pos[2] = center.z + radius * z;
            AttributeVertex attribute{};
            attribute.normal[0] = x;
            attribute.normal[1] = y;
            attribute.normal[2] = z;
            attribute.uv[0] = static_cast<float>(s) / static_cast<float>(sectors);
            attribute.uv[1] = static_cast<float>(r) / static_cast<float>(rings);
            // u grows with phi, so the tangent is dP/dphi; v grows southward while glTF's
            // bitangent points north and cross(N, T) points south, so the handedness is -1.
            attribute.tangent[0] = -std::sin(phi);
            attribute.tangent[2] = std::cos(phi);
            attribute.tangent[3] = -1.0F;
            mesh.positions.push_back(position);
            mesh.attributes.push_back(attribute);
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
void append_ground_plane(MeshStreams& mesh, std::vector<std::uint32_t>& indices, float y,
                         float half_extent, float uv_repeat) {
    const std::uint32_t base_index = static_cast<std::uint32_t>(mesh.positions.size());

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
        PositionVertex position{};
        position.pos[0] = corner.x;
        position.pos[1] = y;
        position.pos[2] = corner.z;
        AttributeVertex attribute{};
        attribute.normal[0] = 0.0F;
        attribute.normal[1] = 1.0F;
        attribute.normal[2] = 0.0F;
        attribute.uv[0] = corner.u;
        attribute.uv[1] = corner.v;
        // u grows along +X and v along +Z; glTF's bitangent points toward decreasing v (-Z) and
        // cross(+Y, +X) = -Z, so the handedness is +1.
        attribute.tangent[0] = 1.0F;
        attribute.tangent[3] = 1.0F;
        mesh.positions.push_back(position);
        mesh.attributes.push_back(attribute);
    }

    indices.push_back(base_index + 0);
    indices.push_back(base_index + 1);
    indices.push_back(base_index + 2);
    indices.push_back(base_index + 0);
    indices.push_back(base_index + 2);
    indices.push_back(base_index + 3);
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

    // The renderer owns the lit pipelines (shadows on/off, heatmap, both windings), the
    // light-culling and shadow pipelines and the instance buffers; it validates the shaders'
    // descriptor bindings against the RHI layout at construction.
    auto renderer = std::make_unique<sr::SceneRenderer>(*device, sr::SceneRendererDesc{});

    // Grid of PBR spheres (spec 0008 R6) - the point of this sample is
    // proving light culling, not material variety, so a small fixed
    // roughness/metallic grid is enough (reuses M7's mesh generator).
    constexpr std::uint32_t kRings = 20;
    constexpr std::uint32_t kSectors = 28;
    constexpr float kSphereRadius = 0.55F;
    constexpr int kGridDim = 3; // 3x3 = 9 spheres.
    constexpr float kSpacing = 2.2F;

    MeshStreams mesh;
    std::vector<std::uint32_t> all_indices;
    std::vector<std::uint32_t> sphere_index_offsets;
    std::vector<std::uint32_t> sphere_index_counts;
    std::vector<aurore::materials::MaterialInstance> materials;
    materials.reserve(kGridDim * kGridDim + 1);

    for (int row = 0; row < kGridDim; ++row) {
        for (int col = 0; col < kGridDim; ++col) {
            const core::Vec3 center{
                (static_cast<float>(col) - 1.0F) * kSpacing,
                0.0F,
                (static_cast<float>(row) - 1.0F) * kSpacing,
            };
            sphere_index_offsets.push_back(static_cast<std::uint32_t>(all_indices.size()));
            append_uv_sphere(mesh, all_indices, center, kSphereRadius, kRings, kSectors);
            sphere_index_counts.push_back(static_cast<std::uint32_t>(all_indices.size()) -
                                          sphere_index_offsets.back());

            aurore::materials::MaterialParams params{};
            params.albedo[0] = 1.0F;
            params.albedo[1] = 1.0F;
            params.albedo[2] = 1.0F;
            params.albedo[3] = 1.0F;
            params.roughness = 0.45F;
            params.metallic = 0.0F;
            materials.emplace_back(*device, rhi::PipelineHandle{}, params);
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
        append_ground_plane(mesh, all_indices, -kSphereRadius, kGroundHalfExtent, kGroundUvRepeat);
        sphere_index_counts.push_back(static_cast<std::uint32_t>(all_indices.size()) -
                                      sphere_index_offsets.back());

        aurore::materials::MaterialParams ground_params{};
        ground_params.albedo[0] = 0.6F;
        ground_params.albedo[1] = 0.6F;
        ground_params.albedo[2] = 0.65F;
        ground_params.albedo[3] = 1.0F;
        ground_params.roughness = 0.8F;
        ground_params.metallic = 0.0F;
        materials.emplace_back(*device, rhi::PipelineHandle{}, ground_params);
    }

    rhi::BufferDesc position_desc{};
    position_desc.size = mesh.positions.size() * sizeof(PositionVertex);
    position_desc.usage = rhi::BufferUsage::VertexBuffer | rhi::BufferUsage::TransferDst;
    position_desc.memory = rhi::MemoryUsage::GpuOnly;
    const rhi::BufferHandle position_buffer = device->create_buffer(position_desc);
    device->upload_buffer_data(position_buffer, 0, mesh.positions.data(),
                               static_cast<std::size_t>(position_desc.size));

    rhi::BufferDesc attribute_desc{};
    attribute_desc.size = mesh.attributes.size() * sizeof(AttributeVertex);
    attribute_desc.usage = rhi::BufferUsage::VertexBuffer | rhi::BufferUsage::TransferDst;
    attribute_desc.memory = rhi::MemoryUsage::GpuOnly;
    const rhi::BufferHandle attribute_buffer = device->create_buffer(attribute_desc);
    device->upload_buffer_data(attribute_buffer, 0, mesh.attributes.data(),
                               static_cast<std::size_t>(attribute_desc.size));

    rhi::BufferDesc ibo_desc{};
    ibo_desc.size = all_indices.size() * sizeof(std::uint32_t);
    ibo_desc.usage = rhi::BufferUsage::IndexBuffer | rhi::BufferUsage::TransferDst;
    ibo_desc.memory = rhi::MemoryUsage::GpuOnly;
    const rhi::BufferHandle index_buffer = device->create_buffer(ibo_desc);
    device->upload_buffer_data(index_buffer, 0, all_indices.data(),
                               static_cast<std::size_t>(ibo_desc.size));

    // The draw list: every sphere and the ground are world-space meshes, drawn with an identity
    // model matrix; the renderer pushes each draw's material and the shared debug texture.
    std::vector<sr::Draw> draws(materials.size());
    for (std::size_t i = 0; i < materials.size(); ++i) {
        draws[i].position_buffer = position_buffer;
        draws[i].attribute_buffer = attribute_buffer;
        draws[i].index_buffer = index_buffer;
        draws[i].first_index = sphere_index_offsets[i];
        draws[i].index_count = sphere_index_counts[i];
        draws[i].material_index = materials[i].material_index();
        draws[i].bindless_texture_index = texture.bindless_index;
    }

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
    lights[0].intensity =
        0.6F * core::kRelativeIntensityScale; // lux (ADR-0033 section 5), dimmer than pbr_demo's
                                              // sun - point lights carry this scene.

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
        lights[1 + i].intensity = 6.0F * core::kRelativeIntensityScale; // candela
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
    // is Undefined until this sample's first frame writes to it. The
    // render graph schedules the shadow passes here (the renderer records them
    // without transitioning the map: the graph owns the transitions on this path).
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

        // CPU stage: the renderer builds the light array, fits this frame's cascades to the
        // camera and the sun (lights[0]) and queues the light/cascade uploads. Recomputed every
        // frame (no caching, per spec 0009's non-goals) since the camera moves.
        sr::FrameInput frame_input;
        frame_input.camera = camera;
        frame_input.render_width = static_cast<std::uint32_t>(cur_width);
        frame_input.render_height = static_cast<std::uint32_t>(cur_height);
        frame_input.lights = lights;
        frame_input.draws = draws;
        frame_input.shadows_enabled = shadows_enabled;
        frame_input.debug_heatmap = heatmap_enabled;
        renderer->begin_frame(frame_input);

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
                    renderer->record_shadow_cascade(c, cascade_index);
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
            // this is an ordinary PassDesc whose execute() records the
            // renderer's culling dispatch and its barriers.
            rg::PassDesc culling_pass{};
            culling_pass.name = "light_culling";
            culling_pass.execute = [&](rhi::CommandList& c) { renderer->record_light_culling(c); };
            graph.add_pass(std::move(culling_pass));

            rg::PassDesc color_depth_pass{};
            color_depth_pass.name = "color_depth";
            color_depth_pass.reads = {
                // Spec 0009 T010: declares the color pass's dependency
                // on all 4 shadow cascades being written first (the
                // render graph derives the DepthAttachmentWrite ->
                // ShaderReadOnly barrier from this + the writes above).
                {.resource = shadow_map, .usage = rg::Usage::SampledArray, .layer = std::nullopt},
            };
            color_depth_pass.writes = {
                {.resource = color, .usage = rg::Usage::ColorAttachment, .layer = std::nullopt},
                {.resource = depth, .usage = rg::Usage::DepthAttachment, .layer = std::nullopt},
            };
            color_depth_pass.execute = [&](rhi::CommandList& c) {
                const float clear_color[4] = {0.02F, 0.02F, 0.03F, 1.0F};
                c.begin_rendering(clear_color, depth_image, 1.0F);
                renderer->draw(c);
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
    renderer.reset();
    materials.clear();
    device->destroy_image(depth_image);
    device->destroy_buffer(index_buffer);
    device->destroy_buffer(attribute_buffer);
    device->destroy_buffer(position_buffer);
    device->destroy_texture(texture);

    AURORE_LOG_INFO("Sample", "Lighting demo exiting cleanly.");
    return 0;
}
