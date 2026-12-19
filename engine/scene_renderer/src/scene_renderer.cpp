#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>
#include <aurore/gpu_layouts/atmosphere.hpp>
#include <aurore/gpu_layouts/fog.hpp>
#include <aurore/gpu_layouts/frame.hpp>
#include <aurore/gpu_layouts/lighting.hpp>
#include <aurore/gpu_layouts/shadows.hpp>
#include <aurore/gpu_layouts/vegetation.hpp>
#include <aurore/lighting/cluster_config.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <format>
#include <glm/gtc/matrix_access.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <initializer_list>
#include <optional>
#include <stdexcept>
#include <string_view>

namespace aurore::scene_renderer {

namespace {

// The passes' push constants (shaders/layouts/).
using gpu_layouts::AerialPerspectivePushConstants;
using gpu_layouts::BackgroundPushConstants;
using gpu_layouts::CullingPushConstants;
using gpu_layouts::FogInjectPushConstants;
using gpu_layouts::FogIntegratePushConstants;
using gpu_layouts::GrassPushConstants;
using gpu_layouts::kFogInjectHistory;
using gpu_layouts::kFogInjectPointLights;
using gpu_layouts::kFogInjectShadows;
using gpu_layouts::kPostFogVolume;
using gpu_layouts::LitPushConstants;
using gpu_layouts::MultiScatteringPushConstants;
using gpu_layouts::PostPushConstants;
using gpu_layouts::ShadowAlphaPushConstants;
using gpu_layouts::ShadowPushConstants;
using gpu_layouts::SkyViewPushConstants;
using gpu_layouts::TerrainShadowPushConstants;
using gpu_layouts::TransmittancePushConstants;
using gpu_layouts::VegetationCullPushConstants;

void put_vec3(float (&destination)[3], const glm::vec3& value) noexcept {
    destination[0] = value.x;
    destination[1] = value.y;
    destination[2] = value.z;
}

constexpr std::uint32_t kFogInjectGroupEdge = 4;    // numthreads(4, 4, 4) of fog_inject
constexpr std::uint32_t kFogIntegrateGroupEdge = 8; // numthreads(8, 8, 1) of fog_integrate

[[nodiscard]] std::uint32_t groups_of(std::uint32_t count, std::uint32_t edge) noexcept {
    return (count + edge - 1) / edge;
}

constexpr std::uint32_t kAtmosphereWorkgroupEdge = 8; // numthreads(8, 8, 1) of every pass
constexpr rhi::ImageSubresourceRange kSingleSubresource{
    .base_mip = 0, .mip_count = 1, .base_layer = 0, .layer_count = 1};

[[nodiscard]] std::uint32_t atmosphere_groups(std::uint32_t edge) noexcept {
    return (edge + kAtmosphereWorkgroupEdge - 1) / kAtmosphereWorkgroupEdge;
}

constexpr std::uint32_t kPositionStride = 12;

// The lit pipelines' push constants for a frame's camera (the per-draw indices left at 0): the
// reverse-Z view-projection (ADR-0036 section 1), and as the depth range the clustered lights'
// [near, cluster_far] (cluster_range), which the shader's far_plane field carries.
LitPushConstants lit_push_constants(const core::Camera& camera, float cluster_far,
                                    std::uint32_t width, std::uint32_t height) {
    LitPushConstants push{};
    const core::Mat4 view_projection = reverse_z_view_projection(camera);
    std::memcpy(push.view_projection, glm::value_ptr(view_projection),
                sizeof(push.view_projection));
    const core::Vec3 forward = core::normalize(camera.target - camera.position);
    push.camera_position[0] = camera.position.x;
    push.camera_position[1] = camera.position.y;
    push.camera_position[2] = camera.position.z;
    push.camera_forward[0] = forward.x;
    push.camera_forward[1] = forward.y;
    push.camera_forward[2] = forward.z;
    push.screen_width = static_cast<float>(width);
    push.screen_height = static_cast<float>(height);
    push.near_plane = camera.near_plane;
    push.far_plane = cluster_far;
    return push;
}

// Lit pipeline modes (second index of the pipeline table).
constexpr std::size_t kModeShadows = 0;
constexpr std::size_t kModeNoShadows = 1;
constexpr std::size_t kModeHeatmap = 2;

// The permutations of terrain.frag (0037:T002a) and, with USE_ALPHA_TEST added, textured_mesh.frag.
shader_system::ShaderDefines terrain_frag_defines(bool heatmap, bool shadows, bool entity_id) {
    return {{"DEBUG_HEATMAP", heatmap ? "1" : "0"},
            {"ENABLE_SHADOWS", shadows ? "1" : "0"},
            {"ENTITY_ID_OUTPUT", entity_id ? "1" : "0"}};
}

shader_system::ShaderDefines lit_frag_defines(bool heatmap, bool shadows, bool entity_id,
                                              bool alpha_test = false) {
    shader_system::ShaderDefines defines = terrain_frag_defines(heatmap, shadows, entity_id);
    defines.emplace_back("USE_ALPHA_TEST", alpha_test ? "1" : "0");
    return defines;
}

rhi::VertexAttribute attribute(std::uint32_t location, std::uint32_t binding, rhi::Format format,
                               std::uint32_t offset) {
    return rhi::VertexAttribute{
        .location = location, .binding = binding, .format = format, .offset = offset};
}

} // namespace

std::filesystem::path default_shader_directory() {
    return core::path_from_utf8(AURORE_SCENE_RENDERER_SHADERS_DIR);
}

SceneRenderer::SceneRenderer(rhi::Device& device, const SceneRendererDesc& desc) : device_(device) {
    try {
        create_resources(desc);
    } catch (...) {
        destroy_resources();
        throw;
    }
}

SceneRenderer::~SceneRenderer() {
    destroy_resources();
}

void SceneRenderer::create_resources(const SceneRendererDesc& desc) {
    const std::filesystem::path directory =
        desc.shader_directory.empty() ? default_shader_directory() : desc.shader_directory;
    shader_directory_ = directory;

    shader_system::ShaderLibrary shaders(directory, device_.capabilities().shader_format);

    entity_id_output_ = desc.entity_id_output;

    // Streams: 0 = position (12 B), 1 = normal/uv/tangent attributes (36 B), 2 = per-instance
    // (96 B).
    rhi::GraphicsPipelineDesc base{};
    base.vertex_shader = shaders.load("textured_mesh.vert");
    base.vertex_input.bindings = {
        rhi::VertexInputBinding{.binding = 0, .stride = kPositionStride},
        rhi::VertexInputBinding{.binding = 1, .stride = kAttributeStride},
        rhi::VertexInputBinding{.binding = 2,
                                .stride = sizeof(InstanceData),
                                .input_rate = rhi::VertexInputRate::Instance},
    };
    base.vertex_input.attributes = {
        attribute(0, 0, rhi::Format::R32G32B32_SFLOAT, 0),
        attribute(1, 1, rhi::Format::R32G32_SFLOAT, kAttributeUvOffset),
        attribute(2, 1, rhi::Format::R32G32B32_SFLOAT, 0),
        attribute(3, 2, rhi::Format::R32G32B32A32_SFLOAT, offsetof(InstanceData, model) + 0),
        attribute(4, 2, rhi::Format::R32G32B32A32_SFLOAT, offsetof(InstanceData, model) + 16),
        attribute(5, 2, rhi::Format::R32G32B32A32_SFLOAT, offsetof(InstanceData, model) + 32),
        attribute(6, 2, rhi::Format::R32G32B32A32_SFLOAT, offsetof(InstanceData, model) + 48),
        attribute(7, 2, rhi::Format::R32G32B32A32_SFLOAT, offsetof(InstanceData, color)),
        attribute(8, 2, rhi::Format::R32G32_UINT, offsetof(InstanceData, entity_index)),
        attribute(9, 2, rhi::Format::R32G32_UINT, offsetof(InstanceData, flags)),
        attribute(10, 1, rhi::Format::R32G32B32A32_SFLOAT, kAttributeTangentOffset),
    };
    base.topology = rhi::PrimitiveTopology::TriangleList;
    base.polygon_mode = rhi::PolygonMode::Fill;
    base.cull_mode = rhi::CullMode::Back;
    base.depth_test_enable = true;
    base.depth_write_enable = true;
    base.depth_compare = rhi::CompareOp::Greater; // reverse-Z (ADR-0036 section 1)
    base.depth_attachment_format = kDepthFormat;
    base.color_attachment_format = kHdrColorFormat;
    if (desc.entity_id_output) {
        base.auxiliary_color_attachment_format = rhi::Format::R32G32_UINT;
    }
    base.push_constant_size = sizeof(LitPushConstants);

    struct ModeSpec {
        std::size_t mode;
        bool heatmap;
        bool shadows;
    };
    constexpr ModeSpec kModes[] = {
        {kModeShadows, false, true},
        {kModeNoShadows, false, false},
        {kModeHeatmap, true, false}, // heatmap returns before shadows are used; compiled out
    };
    for (const ModeSpec& mode : kModes) {
        // [alpha-tested]: masked materials draw with the USE_ALPHA_TEST = 1 stage (0038:T001), the
        // others keep the discard-free one and its early depth test.
        const std::array<rhi::ShaderModuleDesc, 2> fragments = {
            shaders.load("textured_mesh.frag", lit_frag_defines(mode.heatmap, mode.shadows,
                                                                desc.entity_id_output, false)),
            shaders.load("textured_mesh.frag", lit_frag_defines(mode.heatmap, mode.shadows,
                                                                desc.entity_id_output, true))};
        for (std::size_t variant = 0; variant < kLitVariantCount; ++variant) {
            rhi::GraphicsPipelineDesc pipeline = base;
            pipeline.fragment_shader = fragments[lit_variant_alpha_masked(variant) ? 1 : 0];
            pipeline.front_face = lit_variant_winding(variant) == WindingVariant::CounterClockwise
                                      ? rhi::FrontFace::CounterClockwise
                                      : rhi::FrontFace::Clockwise;
            // A double-sided material shows both faces (the fragment stage flips the back
            // face's normal); the front face still decides which side is the back.
            if (lit_variant_double_sided(variant)) {
                pipeline.cull_mode = rhi::CullMode::None;
            }
            lit_pipelines_[variant][mode.mode] = device_.create_graphics_pipeline(pipeline);
            if (desc.light_culling) {
                pipeline.vertex_shader = shaders.load("foliage_mesh.vert");
                foliage_lit_pipelines_[variant][mode.mode] =
                    device_.create_graphics_pipeline(pipeline);
            }
        }
        // The grass blades (0038:T003b): the strip (stream 0: height fraction and side) and the
        // generated blades (stream 1, per instance, GrassBlade), both faces drawn (the vertex stage
        // turns the normal to the viewer), with the opaque lit fragment stage.
        if (desc.light_culling) {
            rhi::GraphicsPipelineDesc grass = base;
            grass.vertex_shader = shaders.load("grass.vert");
            grass.vertex_input.bindings = {
                rhi::VertexInputBinding{.binding = 0, .stride = 2 * sizeof(float)},
                rhi::VertexInputBinding{.binding = 1,
                                        .stride = sizeof(GrassBlade),
                                        .input_rate = rhi::VertexInputRate::Instance},
            };
            grass.vertex_input.attributes = {
                attribute(0, 0, rhi::Format::R32G32_SFLOAT, 0),
                attribute(1, 1, rhi::Format::R32G32B32A32_SFLOAT, offsetof(GrassBlade, position)),
                attribute(2, 1, rhi::Format::R32G32_SFLOAT, offsetof(GrassBlade, width)),
                attribute(3, 1, rhi::Format::R32G32_UINT, offsetof(GrassBlade, normal)),
            };
            grass.fragment_shader = fragments[0];
            grass.cull_mode = rhi::CullMode::None;
            grass_pipelines_[mode.mode] = device_.create_graphics_pipeline(grass);
        }
    }

    light_culling_ = desc.light_culling;
    if (light_culling_) {
        rhi::ComputePipelineDesc culling_desc{};
        culling_desc.compute_shader = shaders.load("light_culling.comp");
        culling_desc.push_constant_size = sizeof(CullingPushConstants);
        culling_pipeline_ = device_.create_compute_pipeline(culling_desc);
    }

    // The vegetation culling pass (ADR-0037 section 3, 0038:T003). Only the scene's renderer (the
    // one that culls lights) draws vegetation; a preview renderer creates no culling pipeline.
    if (light_culling_) {
        rhi::ComputePipelineDesc vegetation_desc{};
        vegetation_desc.compute_shader = shaders.load("vegetation_cull.comp");
        vegetation_desc.push_constant_size = sizeof(VegetationCullPushConstants);
        vegetation_pipeline_ = device_.create_compute_pipeline(vegetation_desc);

        // The grass generation pass (ADR-0037 section 1, 0038:T003b): the same record.
        rhi::ComputePipelineDesc grass_desc{};
        grass_desc.compute_shader = shaders.load("grass_generate.comp");
        grass_desc.push_constant_size = sizeof(GrassPushConstants);
        grass_generate_pipeline_ = device_.create_compute_pipeline(grass_desc);

        const std::array<float, kGrassBladeVertexCount * 2> strip = grass_blade_vertices();
        grass_strip_vertices_ = device_.create_buffer(
            {.size = sizeof(strip),
             .usage = rhi::BufferUsage::VertexBuffer | rhi::BufferUsage::TransferDst,
             .memory = rhi::MemoryUsage::GpuOnly});
        device_.upload_buffer_data(grass_strip_vertices_, 0, strip.data(), sizeof(strip));
        const std::array<std::uint32_t, kGrassBladeIndexCount> indices = grass_blade_indices();
        grass_strip_indices_ = device_.create_buffer(
            {.size = sizeof(indices),
             .usage = rhi::BufferUsage::IndexBuffer | rhi::BufferUsage::TransferDst,
             .memory = rhi::MemoryUsage::GpuOnly});
        device_.upload_buffer_data(grass_strip_indices_, 0, indices.data(), sizeof(indices));
    }

    // The optional environment background (ADR-0023 section 7, 0024:T005): one full-screen
    // pipeline over the same attachments as the lit ones, with no vertex input, no depth test
    // and no depth write.
    if (desc.environment_background) {
        const shader_system::ShaderDefines defines = {
            {"ENTITY_ID_OUTPUT", desc.entity_id_output ? "1" : "0"}};
        rhi::GraphicsPipelineDesc background{};
        background.vertex_shader = shaders.load("environment_background.vert");
        background.fragment_shader = shaders.load("environment_background.frag", defines);
        background.topology = rhi::PrimitiveTopology::TriangleList;
        background.polygon_mode = rhi::PolygonMode::Fill;
        background.cull_mode = rhi::CullMode::None;
        background.depth_test_enable = false;
        background.depth_write_enable = false;
        background.depth_attachment_format = kDepthFormat;
        background.color_attachment_format = kHdrColorFormat;
        if (desc.entity_id_output) {
            background.auxiliary_color_attachment_format = rhi::Format::R32G32_UINT;
        }
        background.push_constant_size = sizeof(BackgroundPushConstants);
        background_pipeline_ = device_.create_graphics_pipeline(background);
    }

    // The atmosphere passes (ADR-0033 sections 1 and 3): the settings-dependent lookups
    // (0035:T001a), the per-frame sky view (0035:T002) and aerial perspective (0035:T002a), four
    // compute pipelines whose pass block names everything they read and write.
    if (desc.atmosphere) {
        rhi::ComputePipelineDesc transmittance{};
        transmittance.compute_shader = shaders.load("atmosphere_transmittance.comp");
        transmittance.push_constant_size = sizeof(TransmittancePushConstants);
        transmittance_pipeline_ = device_.create_compute_pipeline(transmittance);

        rhi::ComputePipelineDesc multi_scattering{};
        multi_scattering.compute_shader = shaders.load("atmosphere_multi_scattering.comp");
        multi_scattering.push_constant_size = sizeof(MultiScatteringPushConstants);
        multi_scattering_pipeline_ = device_.create_compute_pipeline(multi_scattering);

        rhi::ComputePipelineDesc sky_view{};
        sky_view.compute_shader = shaders.load("atmosphere_sky_view.comp");
        sky_view.push_constant_size = sizeof(SkyViewPushConstants);
        sky_view_pipeline_ = device_.create_compute_pipeline(sky_view);

        rhi::ComputePipelineDesc aerial_perspective{};
        aerial_perspective.compute_shader = shaders.load("atmosphere_aerial_perspective.comp");
        aerial_perspective.push_constant_size = sizeof(AerialPerspectivePushConstants);
        aerial_perspective_pipeline_ = device_.create_compute_pipeline(aerial_perspective);

        // The volumetric fog (ADR-0034 section 1, 0036:T002): the injection and integration passes.
        rhi::ComputePipelineDesc fog_inject{};
        fog_inject.compute_shader = shaders.load("fog_inject.comp");
        fog_inject.push_constant_size = sizeof(FogInjectPushConstants);
        fog_inject_pipeline_ = device_.create_compute_pipeline(fog_inject);

        rhi::ComputePipelineDesc fog_integrate{};
        fog_integrate.compute_shader = shaders.load("fog_integrate.comp");
        fog_integrate.push_constant_size = sizeof(FogIntegratePushConstants);
        fog_integrate_pipeline_ = device_.create_compute_pipeline(fog_integrate);
    }

    // The post pass (ADR-0034 section 2): a full-screen triangle over the caller's output, with no
    // vertex input, no depth attachment and no auxiliary attachment.
    {
        rhi::GraphicsPipelineDesc post{};
        post.vertex_shader = shaders.load("environment_background.vert");
        post.fragment_shader = shaders.load("post_process.frag");
        post.topology = rhi::PrimitiveTopology::TriangleList;
        post.polygon_mode = rhi::PolygonMode::Fill;
        post.cull_mode = rhi::CullMode::None;
        post.depth_test_enable = false;
        post.depth_write_enable = false;
        post.color_attachment_format = desc.color_format;
        post.push_constant_size = sizeof(PostPushConstants);
        post_pipeline_ = device_.create_graphics_pipeline(post);
    }

    // Depth-only shadow caster pipeline: position stream 0 + the model matrix columns of stream 2.
    rhi::GraphicsPipelineDesc shadow{};
    shadow.vertex_shader = shaders.load("shadow_depth.vert");
    shadow.vertex_input.bindings = {
        rhi::VertexInputBinding{.binding = 0, .stride = kPositionStride},
        rhi::VertexInputBinding{.binding = 2,
                                .stride = sizeof(InstanceData),
                                .input_rate = rhi::VertexInputRate::Instance},
    };
    shadow.vertex_input.attributes = {
        attribute(0, 0, rhi::Format::R32G32B32_SFLOAT, 0),
        attribute(3, 2, rhi::Format::R32G32B32A32_SFLOAT, offsetof(InstanceData, model) + 0),
        attribute(4, 2, rhi::Format::R32G32B32A32_SFLOAT, offsetof(InstanceData, model) + 16),
        attribute(5, 2, rhi::Format::R32G32B32A32_SFLOAT, offsetof(InstanceData, model) + 32),
        attribute(6, 2, rhi::Format::R32G32B32A32_SFLOAT, offsetof(InstanceData, model) + 48),
    };
    shadow.topology = rhi::PrimitiveTopology::TriangleList;
    shadow.polygon_mode = rhi::PolygonMode::Fill;
    shadow.cull_mode = rhi::CullMode::None;
    shadow.front_face = rhi::FrontFace::CounterClockwise;
    shadow.depth_test_enable = true;
    shadow.depth_write_enable = true;
    shadow.depth_attachment_format = rhi::Format::D32_SFLOAT;
    shadow.depth_only = true;
    shadow.push_constant_size = sizeof(ShadowPushConstants);
    shadow_pipeline_ = device_.create_graphics_pipeline(shadow);

    // The alpha-tested caster (0038:T001): the same depth state plus the UV of stream 1 and a
    // fragment stage that discards a masked material's cut-out texels. Culling stays off, as for
    // every caster.
    rhi::GraphicsPipelineDesc shadow_alpha = shadow;
    shadow_alpha.vertex_shader = shaders.load("shadow_alpha.vert");
    shadow_alpha.fragment_shader = shaders.load("shadow_alpha.frag");
    shadow_alpha.vertex_input.bindings.insert(
        shadow_alpha.vertex_input.bindings.begin() + 1,
        rhi::VertexInputBinding{.binding = 1, .stride = kAttributeStride});
    shadow_alpha.vertex_input.attributes.push_back(
        attribute(1, 1, rhi::Format::R32G32_SFLOAT, kAttributeUvOffset));
    shadow_alpha.push_constant_size = sizeof(ShadowAlphaPushConstants);
    shadow_alpha_pipeline_ = device_.create_graphics_pipeline(shadow_alpha);

    // The culled plants' casters (0038:T003a): the same pipelines with the FOLIAGE vertex stages,
    // which also read the foliage word (stream 2, location 9).
    if (desc.light_culling) {
        const rhi::VertexAttribute flags =
            attribute(9, 2, rhi::Format::R32G32_UINT, offsetof(InstanceData, flags));
        rhi::GraphicsPipelineDesc foliage_shadow = shadow;
        foliage_shadow.vertex_shader = shaders.load("foliage_shadow.vert");
        foliage_shadow.vertex_input.attributes.push_back(flags);
        foliage_shadow_pipeline_ = device_.create_graphics_pipeline(foliage_shadow);
        rhi::GraphicsPipelineDesc foliage_shadow_alpha = shadow_alpha;
        foliage_shadow_alpha.vertex_shader = shaders.load("foliage_shadow_alpha.vert");
        foliage_shadow_alpha.vertex_input.attributes.push_back(flags);
        foliage_shadow_alpha_pipeline_ = device_.create_graphics_pipeline(foliage_shadow_alpha);
    }
    // The grass blades' caster (0038:T005b): the depth state of the casters with the grass streams
    // (the strip and the generated blades) and the grass caster vertex stage.
    if (desc.light_culling) {
        rhi::GraphicsPipelineDesc grass_shadow = shadow;
        grass_shadow.vertex_shader = shaders.load("grass_shadow.vert");
        grass_shadow.vertex_input.bindings = {
            rhi::VertexInputBinding{.binding = 0, .stride = 2 * sizeof(float)},
            rhi::VertexInputBinding{.binding = 1,
                                    .stride = sizeof(GrassBlade),
                                    .input_rate = rhi::VertexInputRate::Instance},
        };
        grass_shadow.vertex_input.attributes = {
            attribute(0, 0, rhi::Format::R32G32_SFLOAT, 0),
            attribute(1, 1, rhi::Format::R32G32B32A32_SFLOAT, offsetof(GrassBlade, position)),
            attribute(2, 1, rhi::Format::R32G32_SFLOAT, offsetof(GrassBlade, width)),
            attribute(3, 1, rhi::Format::R32G32_UINT, offsetof(GrassBlade, normal)),
        };
        grass_shadow_pipeline_ = device_.create_graphics_pipeline(grass_shadow);
    }

    // The terrain pipelines (0037:T002): stream 0 is the 16 B position + morph height stream, the
    // attribute and instance streams are the meshes'. The lit ones shade with the layered terrain
    // fragment stage (0037:T002a).
    rhi::GraphicsPipelineDesc terrain = base;
    terrain.vertex_shader = shaders.load("terrain.vert", {{"SHADOW_DEPTH", "0"}});
    terrain.vertex_input.bindings[0].stride = kTerrainVertexStride;
    terrain.vertex_input.attributes[0] = attribute(0, 0, rhi::Format::R32G32B32A32_SFLOAT, 0);
    // The terrain fragment stage builds its own frames: no tangent (location 10, the last one).
    terrain.vertex_input.attributes.pop_back();
    terrain.front_face = rhi::FrontFace::CounterClockwise;
    for (const ModeSpec& mode : kModes) {
        rhi::GraphicsPipelineDesc pipeline = terrain;
        pipeline.fragment_shader =
            shaders.load("terrain.frag",
                         terrain_frag_defines(mode.heatmap, mode.shadows, desc.entity_id_output));
        terrain_lit_pipelines_[mode.mode] = device_.create_graphics_pipeline(pipeline);
    }
    rhi::GraphicsPipelineDesc terrain_shadow = shadow;
    terrain_shadow.vertex_shader = shaders.load("terrain.vert", {{"SHADOW_DEPTH", "1"}});
    terrain_shadow.vertex_input.bindings[0].stride = kTerrainVertexStride;
    terrain_shadow.vertex_input.attributes[0] =
        attribute(0, 0, rhi::Format::R32G32B32A32_SFLOAT, 0);
    terrain_shadow.vertex_input.attributes.push_back(
        attribute(9, 2, rhi::Format::R32G32_UINT, offsetof(InstanceData, flags)));
    terrain_shadow.push_constant_size = sizeof(TerrainShadowPushConstants);
    terrain_shadow_pipeline_ = device_.create_graphics_pipeline(terrain_shadow);

    create_instance_buffers(desc.instance_capacity == 0 ? 1U : desc.instance_capacity);
    create_frame_resources(desc);
}

void SceneRenderer::create_frame_resources(const SceneRendererDesc& desc) {
    // Each record starts at an offset the device can bind.
    const std::size_t alignment =
        std::max<std::size_t>(device_.capabilities().storage_buffer_offset_alignment, 1);
    const auto place = [this, alignment](std::size_t size) {
        const std::size_t offset = record_offsets_.stride;
        record_offsets_.stride = (offset + size + alignment - 1) / alignment * alignment;
        return offset;
    };
    record_offsets_ = {};
    record_offsets_.cascades = place(sizeof(cascades_));
    record_offsets_.environment = place(sizeof(lighting::EnvironmentParams));
    record_offsets_.atmosphere = place(sizeof(lighting::AtmosphereParams));
    record_offsets_.fog = place(sizeof(lighting::FogParams));
    record_offsets_.terrain = place(sizeof(TerrainParams));
    record_offsets_.vegetation = place(sizeof(VegetationParams));
    record_offsets_.lights = place(lighting::kMaxLights * sizeof(lighting::LightData));
    record_offsets_.materials =
        place(gpu_layouts::kMaxMaterials * sizeof(gpu_layouts::MaterialParams));
    frame_record_bytes_.assign(record_offsets_.stride, std::byte{0});
    frame_records_ =
        device_.create_buffer({.size = record_offsets_.stride * device_.frames_in_flight(),
                               .usage = rhi::BufferUsage::StorageBuffer,
                               .memory = rhi::MemoryUsage::CpuToGpu});

    // The clusters start empty, and stay so without a culling dispatch: no cluster then names a
    // slice of the index list.
    const auto create_storage = [this](std::size_t size) {
        return device_.create_buffer(
            {.size = size,
             .usage = rhi::BufferUsage::StorageBuffer | rhi::BufferUsage::TransferDst,
             .memory = rhi::MemoryUsage::GpuOnly});
    };
    const std::vector<gpu_layouts::ClusterLightRange> empty_clusters(lighting::kClusterCount);
    const std::size_t cluster_bytes = std::span(empty_clusters).size_bytes();
    cluster_ranges_ = create_storage(cluster_bytes);
    device_.upload_buffer_data(cluster_ranges_, 0, empty_clusters.data(), cluster_bytes);
    light_indices_ = create_storage((desc.light_culling ? lighting::kLightIndexListCapacity : 1U) *
                                    sizeof(std::uint32_t));

    has_shadow_map_ = desc.shadows;
    rhi::ImageDesc shadow_map{};
    shadow_map.width = desc.shadows ? shadows::kShadowMapResolution : 1U;
    shadow_map.height = shadow_map.width;
    shadow_map.format = rhi::Format::D32_SFLOAT;
    shadow_map.usage = rhi::ImageUsage::DepthStencilAttachment | rhi::ImageUsage::Sampled;
    shadow_map.memory = rhi::MemoryUsage::GpuOnly;
    shadow_map.array_layers = shadows::kCascadeCount;
    shadow_map_ = device_.create_image(shadow_map);

    const auto create_black = [this](const rhi::SampledImageDesc& image) {
        const std::vector<std::byte> zeros(rhi::sampled_image_data_bytes(image));
        const rhi::ImageHandle created = device_.create_sampled_image(image, zeros);
        if (!created.valid()) {
            throw std::runtime_error("scene_renderer: the device cannot create the black images");
        }
        return created;
    };
    black_image_ = create_black({.width = 1, .height = 1});
    black_cube_ =
        create_black({.width = 1, .height = 1, .array_layers = rhi::kCubeFaceCount, .cube = true});
    black_volume_ = create_black({.width = 1, .height = 1, .depth = 2}); // the smallest 3D image
}

void SceneRenderer::create_instance_buffers(std::uint32_t capacity) {
    std::vector<rhi::BufferHandle> created(device_.frames_in_flight());
    if (created.empty()) {
        throw std::logic_error("scene_renderer: device reported zero frames in flight");
    }
    try {
        for (auto& buffer : created) {
            rhi::BufferDesc buffer_desc{};
            buffer_desc.size = static_cast<std::size_t>(capacity) * sizeof(InstanceData);
            buffer_desc.usage = rhi::BufferUsage::VertexBuffer;
            buffer_desc.memory = rhi::MemoryUsage::CpuToGpu;
            buffer = device_.create_buffer(buffer_desc);
        }
    } catch (...) {
        for (const auto& buffer : created) {
            if (buffer.valid()) {
                device_.destroy_buffer(buffer);
            }
        }
        throw;
    }
    // Only now retire the old buffers (the device defers the destruction past in-flight frames).
    for (auto& buffer : instance_buffers_) {
        if (buffer.valid()) {
            device_.destroy_buffer(buffer);
        }
    }
    instance_buffers_.swap(created);
    instance_capacity_ = capacity;
    stats_.instance_capacity = capacity;
}

void SceneRenderer::destroy_resources() noexcept {
    // Device::destroy_* defer past in-flight frames; invalid handles are skipped.
    for (rhi::PipelineHandle& pipeline : grass_pipelines_) {
        if (pipeline.valid()) {
            device_.destroy_pipeline(pipeline);
            pipeline = {};
        }
    }
    for (auto* pipelines : {&lit_pipelines_, &foliage_lit_pipelines_}) {
        for (auto& per_winding : *pipelines) {
            for (auto& pipeline : per_winding) {
                if (pipeline.valid()) {
                    device_.destroy_pipeline(pipeline);
                    pipeline = {};
                }
            }
        }
    }
    for (rhi::PipelineHandle* pipeline :
         {&shadow_pipeline_, &shadow_alpha_pipeline_, &foliage_shadow_pipeline_,
          &foliage_shadow_alpha_pipeline_, &grass_shadow_pipeline_, &terrain_shadow_pipeline_,
          &terrain_lit_pipelines_[0], &terrain_lit_pipelines_[1], &terrain_lit_pipelines_[2]}) {
        if (pipeline->valid()) {
            device_.destroy_pipeline(*pipeline);
            *pipeline = {};
        }
    }
    if (culling_pipeline_.valid()) {
        device_.destroy_pipeline(culling_pipeline_);
        culling_pipeline_ = {};
    }
    if (vegetation_pipeline_.valid()) {
        device_.destroy_pipeline(vegetation_pipeline_);
        vegetation_pipeline_ = {};
    }
    if (vegetation_buffer_.valid()) {
        device_.destroy_buffer(vegetation_buffer_);
        vegetation_buffer_ = {};
    }
    if (grass_generate_pipeline_.valid()) {
        device_.destroy_pipeline(grass_generate_pipeline_);
        grass_generate_pipeline_ = {};
    }
    for (rhi::BufferHandle* buffer :
         {&grass_buffer_, &grass_strip_vertices_, &grass_strip_indices_}) {
        if (buffer->valid()) {
            device_.destroy_buffer(*buffer);
            *buffer = {};
        }
    }
    for (rhi::PipelineHandle* pipeline : {&background_pipeline_, &post_pipeline_}) {
        if (pipeline->valid()) {
            device_.destroy_pipeline(*pipeline);
            *pipeline = {};
        }
    }
    for (SceneTargets& targets : targets_) {
        for (const rhi::ImageHandle image : {targets.hdr, targets.depth}) {
            if (image.valid()) {
                device_.destroy_image(image);
            }
        }
    }
    targets_.clear();
    frame_targets_.reset();
    for (rhi::PipelineHandle* pipeline :
         {&transmittance_pipeline_, &multi_scattering_pipeline_, &sky_view_pipeline_,
          &aerial_perspective_pipeline_, &fog_inject_pipeline_, &fog_integrate_pipeline_}) {
        if (pipeline->valid()) {
            device_.destroy_pipeline(*pipeline);
            *pipeline = {};
        }
    }
    // The sky environment: the map, the builder (its pipelines and lookup) and the buffer.
    sky_map_.reset();
    sky_builder_.reset();
    for (rhi::BufferHandle* buffer :
         {&sky_diffuse_buffer_, &frame_records_, &cluster_ranges_, &light_indices_}) {
        if (buffer->valid()) {
            device_.destroy_buffer(*buffer);
            *buffer = {};
        }
    }
    for (rhi::ImageHandle* image :
         {&transmittance_image_, &multi_scattering_image_, &sky_view_image_,
          &aerial_perspective_image_, &fog_injected_images_[0], &fog_injected_images_[1],
          &fog_integrated_image_, &shadow_map_, &black_image_, &black_cube_, &black_volume_}) {
        if (image->valid()) {
            device_.destroy_image(*image);
            *image = {};
        }
    }
    for (auto& buffer : instance_buffers_) {
        if (buffer.valid()) {
            device_.destroy_buffer(buffer);
            buffer = {};
        }
    }
}

rhi::PipelineHandle SceneRenderer::lit_pipeline(std::size_t variant) const noexcept {
    const std::size_t mode =
        heatmap_ ? kModeHeatmap : (shadows_active_ ? kModeShadows : kModeNoShadows);
    return lit_pipelines_[variant][mode];
}

rhi::PipelineHandle SceneRenderer::foliage_lit_pipeline(std::size_t variant) const noexcept {
    const std::size_t mode =
        heatmap_ ? kModeHeatmap : (shadows_active_ ? kModeShadows : kModeNoShadows);
    return foliage_lit_pipelines_[variant][mode];
}

void SceneRenderer::begin_frame(const FrameInput& input) {
    camera_ = input.camera;
    render_width_ = input.render_width;
    render_height_ = input.render_height;
    heatmap_ = input.debug_heatmap;
    scene_recorded_ = false;
    preview_frame_ = !input.upload_lights && !input.upload_environment;
    select_targets(render_width_, render_height_);

    light_set_ = prepare_lights(input.lights);
    cluster_range_ = cluster_range(camera_, light_set_.lights);
    background_fog_distance_ = background_fog_distance(camera_, input.background_fog_distance);

    // A preview frame has no sky. With one, the sun light reaching the scene is attenuated by the
    // atmosphere (ADR-0033 section 5), and the record carries the frame's sun and camera.
    std::optional<lighting::AtmosphereParams> sky;
    stats_.sun_transmittance = core::Vec3{0.0F};
    if (input.upload_environment && usable_atmosphere(input.atmosphere)) {
        sky = lighting::make_atmosphere_params(*input.atmosphere);
        stats_.sun_transmittance = couple_sun_to_atmosphere(light_set_, *sky, camera_.position);
    }
    // With a sky its environment lights the frame (ADR-0033 section 4): rebuilt first, from the
    // sky view the previous frame wrote, when that frame's sun or settings changed.
    stats_.sky_environment_rebuilt = false;
    if (sky.has_value() && !sky_last_frame_ && sky_environment_params_.has_value() &&
        !same_sky_lighting(*sky_environment_params_, *sky)) {
        // A sky that returns (or a new scene's) with another sun or medium: the kept environment
        // and the last sky view belong to the old one, so this frame has the constant ambient term
        // and the next one builds from this frame's sky view.
        sky_map_.reset();
        sky_environment_params_.reset();
        sky_view_params_.reset();
    }
    if (input.upload_environment) {
        sky_last_frame_ = sky.has_value();
    }
    if (sky.has_value()) {
        sync_sky_environment();
    }

    shadows_active_ =
        has_shadow_map_ && input.upload_lights && input.shadows_enabled && light_set_.has_sun;
    if (shadows_active_) {
        const lighting::LightData& sun = light_set_.lights[0];
        const core::Vec3 direction{sun.position_or_direction[0], sun.position_or_direction[1],
                                   sun.position_or_direction[2]};
        cascades_ = fit_shadow_cascades(camera_, direction, input.shadow_distance);
    }

    environment_record_ = {};
    sky_diffuse_ = false;
    if (input.upload_environment) {
        // With a sky the sky's environment replaces the image one, and until it is built the frame
        // has the constant ambient term; its diffuse coefficients come from a GPU buffer.
        const bool sky_lit =
            sky.has_value() && sky_map_.has_value() && sky_map_->valid() && sky_builder_ != nullptr;
        EnvironmentFrame environment_frame = input.environment;
        if (sky.has_value()) {
            environment_frame = {};
            if (sky_lit) {
                environment_frame = {.map = &*sky_map_,
                                     .brdf_lookup = sky_builder_->brdf_lookup(),
                                     .intensity = 1.0F,
                                     .yaw_degrees = 0.0F,
                                     .background = false};
            }
        }
        sky_diffuse_ = sky_lit;
        environment_record_ = prepare_environment(environment_frame);
        // With a sky the sky is the background (ADR-0033 section 1), never the environment's.
        sky_background_ = sky.has_value() && input.sky_background;
        const bool wanted = sky.has_value()
                                ? sky_background_
                                : environment_record_.active && environment_record_.background;
        background_active_ = wanted && background_pipeline_.valid() && !input.debug_heatmap;
        sky_background_ = sky_background_ && background_active_;
    } else {
        background_active_ = false;
        sky_background_ = false;
    }
    stats_.sky_environment_active = sky_diffuse_;
    stats_.environment_active = environment_record_.active;
    // The exposure rides on the environment record with or without an environment.
    environment_record_.params.ev100_offset =
        std::isfinite(input.ev100)
            ? std::clamp(input.ev100, core::kMinEv100, core::kMaxEv100) - core::kDefaultEv100
            : 0.0F;
    stats_.background_active = background_active_;

    stats_.atmosphere_active = false;
    stats_.aerial_perspective_active = false;
    sky_view_recorded_ = false; // set by this frame's record_sky_view
    prepare_atmosphere_frame(sky.has_value() ? &*sky : nullptr);
    stats_.atmosphere_rebuild = stats_.atmosphere_active && atmosphere_rebuild_;

    stats_.fog_active = false;
    stats_.fog_volume_bound = false;
    stats_.fog_volume_recorded = false;
    stats_.fog_history_used = false;
    stats_.fog_jitter = 0.0F;
    fog_record_ = {};
    if (input.upload_environment) {
        prepare_fog_frame(input);
    }

    materials_.assign(input.materials.begin(), input.materials.end());
    if (materials_.size() > gpu_layouts::kMaxMaterials) {
        throw std::invalid_argument("scene_renderer: more than kMaxMaterials materials");
    }
    plan_ = plan_draws(input.draws);

    // The terrain's chunks follow the draws in the instance stream (0037:T002).
    terrain_chunks_.clear();
    terrain_plan_ = {};
    terrain_record_ = {};
    if (input.terrain != nullptr && is_drawable(*input.terrain)) {
        const TerrainInput& terrain = *input.terrain;
        terrain_chunks_.assign(terrain.chunks.begin(), terrain.chunks.end());
        terrain_index_buffers_ = terrain.index_buffers;
        terrain_index_counts_ = terrain.index_counts;
        terrain_record_ = make_terrain_params(terrain.material); // its layers (0037:T002a)
        TerrainInput copied = terrain;
        copied.chunks = terrain_chunks_;
        copied.casts_shadow = terrain.casts_shadow && shadows_active_;
        terrain_plan_ = plan_terrain(copied, camera_, cascades_,
                                     static_cast<std::uint32_t>(plan_.instances.size()));
        plan_.instances.insert(plan_.instances.end(), terrain_plan_.instances.begin(),
                               terrain_plan_.instances.end());
    }
    // The vegetation (0038:T003): drawn by the scene's renderer only.
    vegetation_active_ = false;
    grass_active_ = false;
    vegetation_params_ = {};
    stats_.vegetation_instances = 0;
    stats_.vegetation_uploaded = false;
    stats_.grass_cells = 0;
    stats_.grass_uploaded = false;
    stats_.grass_shadow_cascades = 0;
    if (input.upload_environment) {
        prepare_vegetation(input.vegetation, input.time_seconds);
    }
    stats_.terrain_chunks_drawn = static_cast<std::uint32_t>(terrain_plan_.view.size());
    stats_.terrain_chunks_culled = terrain_plan_.culled;
    stats_.terrain_shadow_chunks = 0;
    for (const auto& cascade : terrain_plan_.cascades) {
        stats_.terrain_shadow_chunks += static_cast<std::uint32_t>(cascade.size());
    }

    stats_.draws_submitted = static_cast<std::uint32_t>(plan_.draws.size());
    stats_.draws_skipped = plan_.skipped;
    stats_.has_sun = light_set_.has_sun;
    stats_.ignored_directional = light_set_.ignored_directional;
    stats_.ignored_point = light_set_.ignored_point;
    stats_.shadows_active = shadows_active_;
    frame_uploaded_ = false;
}

bool SceneRenderer::ensure_fog_volumes(std::uint32_t width, std::uint32_t height) {
    const bool same_size = fog_volume_width_ == width && fog_volume_height_ == height;
    if (same_size && fog_volume_failed_) {
        // 0036:T002c (KI-0021): a size whose creation failed is not retried every frame; the post
        // pass keeps the analytic fog until the render size changes.
        return false;
    }
    if (same_size && fog_injected_images_[0].valid() && fog_injected_images_[1].valid() &&
        fog_integrated_image_.valid()) {
        return true;
    }
    // A new size: retire the old volumes (deferred past in-flight frames).
    const auto retire = [this] {
        for (rhi::ImageHandle* image :
             {&fog_injected_images_[0], &fog_injected_images_[1], &fog_integrated_image_}) {
            if (image->valid()) {
                device_.destroy_image(*image);
                *image = {};
            }
        }
    };
    retire();
    fog_volume_width_ = width;
    fog_volume_height_ = height;
    fog_history_key_.reset(); // the history belonged to the old volumes
    const rhi::SampledImageDesc desc{.width = width,
                                     .height = height,
                                     .usage = rhi::ImageUsage::Sampled | rhi::ImageUsage::Storage,
                                     .depth = lighting::kFogVolumeSliceCount};
    // Created one by one, stopping at the first failure, so a refused size costs one device error.
    bool created = true;
    for (std::size_t i = 0; created && i < fog_injected_images_.size(); ++i) {
        fog_injected_images_[i] = device_.create_sampled_image(desc, {});
        fog_injected_states_[i] = rhi::ResourceState::Undefined;
        created = fog_injected_images_[i].valid();
    }
    if (created) {
        fog_integrated_image_ = device_.create_sampled_image(desc, {});
        created = fog_integrated_image_.valid();
    }
    fog_integrated_state_ = rhi::ResourceState::Undefined;
    fog_volume_failed_ = !created;
    if (!created) {
        retire();
        AURORE_LOG_WARN("SceneRenderer",
                        "The fog volumes ({}x{}x{}) could not be created; the analytic fog applies "
                        "until the render size changes.",
                        width, height, lighting::kFogVolumeSliceCount);
    }
    return created;
}

void SceneRenderer::prepare_fog_frame(const FrameInput& input) {
    const lighting::FogSettings* settings = input.fog;
    const bool usable = settings != nullptr && fog_inject_pipeline_.valid() &&
                        fog_integrate_pipeline_.valid() &&
                        lighting::fog_settings_error(*settings) == nullptr;
    if (!usable) {
        // No fog: the black volume and the zeroed record (flags 0). The volumes are kept for a
        // later frame of the same size.
        fog_history_key_.reset(); // a frame without fog breaks the history
        return;
    }
    // The frame has a record even without a volume (a zero render size or a failed creation): the
    // post pass then applies the analytic fog along the whole ray.
    fog_record_ = lighting::make_fog_params(*settings);
    const std::uint32_t width = groups_of(render_width_, lighting::kFogVolumeTileSize);
    const std::uint32_t height = groups_of(render_height_, lighting::kFogVolumeTileSize);
    const bool volumes = width > 0 && height > 0 && ensure_fog_volumes(width, height);
    // The frame block names the integrated volume only once a frame has written it: with a new one
    // this frame keeps the black volume, record_fog writes the new one and the next frame samples
    // it.
    const bool bound = volumes && fog_integrated_state_ == rhi::ResourceState::ShaderReadOnly;
    stats_.fog_active = true;
    stats_.fog_volume_bound = bound;

    // The temporal part (ADR-0034 section 5): this frame's jitter and noise drift, and whether the
    // previous fog frame's injected volume may be blended in (lighting::fog_history_usable; the
    // volume the last fog frame wrote must also be resting in its read state).
    stats_.fog_jitter = lighting::fog_frame_jitter(fog_frame_index_);
    fog_noise_offset_ = lighting::fog_noise_offset(
        fog_record_, std::isfinite(input.time_seconds) ? input.time_seconds : 0.0);
    fog_frame_key_ = lighting::FogHistoryKey{
        .settings = *settings,
        .ev100 = std::isfinite(input.ev100)
                     ? std::clamp(input.ev100, core::kMinEv100, core::kMaxEv100)
                     : core::kDefaultEv100,
        .width = width,
        .height = height,
        .camera_position = camera_.position,
        .camera_forward = glm::normalize(camera_.target - camera_.position),
    };
    stats_.fog_history_used =
        volumes &&
        fog_injected_states_[fog_history_index_] == rhi::ResourceState::ComputeShaderReadOnly &&
        lighting::fog_history_usable(fog_history_key_, fog_frame_key_, input.reset_fog_history);
}

bool SceneRenderer::ensure_atmosphere_images() {
    if (transmittance_image_.valid() && multi_scattering_image_.valid() &&
        sky_view_image_.valid() && aerial_perspective_image_.valid()) {
        return true;
    }
    const auto create = [&](std::uint32_t width, std::uint32_t height, std::uint32_t depth = 1) {
        const rhi::SampledImageDesc desc{.width = width,
                                         .height = height,
                                         .usage =
                                             rhi::ImageUsage::Sampled | rhi::ImageUsage::Storage,
                                         .depth = depth};
        return device_.create_sampled_image(desc, {});
    };
    if (!transmittance_image_.valid()) {
        transmittance_image_ = create(lighting::kAtmosphereTransmittanceWidth,
                                      lighting::kAtmosphereTransmittanceHeight);
    }
    if (!multi_scattering_image_.valid()) {
        multi_scattering_image_ = create(lighting::kAtmosphereMultiScatteringSize,
                                         lighting::kAtmosphereMultiScatteringSize);
    }
    if (!sky_view_image_.valid()) {
        sky_view_image_ =
            create(lighting::kAtmosphereSkyViewWidth, lighting::kAtmosphereSkyViewHeight);
    }
    if (!aerial_perspective_image_.valid()) {
        aerial_perspective_image_ = create(lighting::kAtmosphereAerialPerspectiveSize,
                                           lighting::kAtmosphereAerialPerspectiveSize,
                                           lighting::kAtmosphereAerialPerspectiveSize);
    }
    // New images are undefined until a frame records the passes.
    lookup_state_ = rhi::ResourceState::Undefined;
    lookups_built_ = false;
    sky_view_state_ = rhi::ResourceState::Undefined;
    aerial_perspective_state_ = rhi::ResourceState::Undefined;
    return transmittance_image_.valid() && multi_scattering_image_.valid() &&
           sky_view_image_.valid() && aerial_perspective_image_.valid();
}

bool SceneRenderer::usable_atmosphere(const lighting::AtmosphereSettings* settings) {
    return settings != nullptr && transmittance_pipeline_.valid() &&
           multi_scattering_pipeline_.valid() && sky_view_pipeline_.valid() &&
           aerial_perspective_pipeline_.valid() &&
           lighting::atmosphere_settings_error(*settings) == nullptr && ensure_atmosphere_images();
}

void SceneRenderer::prepare_atmosphere_frame(const lighting::AtmosphereParams* sky) {
    if (sky == nullptr) {
        // No sky: a zeroed record (flags 0). The lookups are kept, still holding `lookup_params_`,
        // for a later frame with the same medium.
        atmosphere_record_ = {};
        return;
    }
    lighting::AtmosphereParams params = *sky;
    frame_sky_params_ = params;
    if (!lookups_built_ || !lighting::same_atmosphere_medium(params, lookup_params_)) {
        lookup_params_ = params;
        lookups_built_ = true;
        atmosphere_rebuild_ = true;
    }
    // The post pass is told to apply the volume only once a frame has written it; before that the
    // frame block names the black one, so nothing samples an undefined image.
    const bool aerial_perspective = aerial_perspective_state_ == rhi::ResourceState::ShaderReadOnly;
    if (aerial_perspective) {
        params.flags |= lighting::kAtmosphereFlagAerialPerspective;
    }
    atmosphere_record_ = params;
    stats_.atmosphere_active = true;
    stats_.aerial_perspective_active = aerial_perspective;
}

void SceneRenderer::record_atmosphere_lookups(rhi::CommandList& cmd) {
    if (!stats_.atmosphere_active || !atmosphere_rebuild_) {
        return;
    }
    ensure_frame_uploaded();
    // Nothing is recorded when a bind is refused (it throws before recording); the error is
    // logged and the frame goes on with the lookups as they were.
    atmosphere_rebuild_ = false;
    try {
        cmd.bind_pipeline(transmittance_pipeline_);
        cmd.bind_group(transmittance_pipeline_, "pass",
                       {{"atmosphere", atmosphere_range_},
                        {"destination", rhi::StorageTextureView{.image = transmittance_image_}}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Atmosphere transmittance pass not recorded: {}",
                         error.what());
        lookups_built_ = false; // retried by the next frame with a sky
        return;
    }
    {
        const rhi::ScopedLabel label(cmd, "Transmittance");
        cmd.transition_image(transmittance_image_, kSingleSubresource, lookup_state_,
                             rhi::ResourceState::ComputeWrite);
        const TransmittancePushConstants transmittance_push{
            .width = lighting::kAtmosphereTransmittanceWidth,
            .height = lighting::kAtmosphereTransmittanceHeight,
            .steps = lighting::kAtmosphereTransmittanceSteps};
        cmd.push_constants(transmittance_pipeline_, &transmittance_push,
                           sizeof(transmittance_push));
        cmd.dispatch(atmosphere_groups(lighting::kAtmosphereTransmittanceWidth),
                     atmosphere_groups(lighting::kAtmosphereTransmittanceHeight), 1);
        cmd.transition_image(transmittance_image_, kSingleSubresource,
                             rhi::ResourceState::ComputeWrite,
                             rhi::ResourceState::ComputeShaderReadOnly);
    }

    bool multi_scattering_bound = true;
    try {
        cmd.bind_pipeline(multi_scattering_pipeline_);
        cmd.bind_group(multi_scattering_pipeline_, "pass",
                       {{"atmosphere", atmosphere_range_},
                        {"transmittance", rhi::SampledTextureView{.image = transmittance_image_}},
                        {"destination", rhi::StorageTextureView{.image = multi_scattering_image_}},
                        {"linear_clamp", rhi::StaticSampler::LinearClamp}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Atmosphere multiple-scattering pass not recorded: {}",
                         error.what());
        multi_scattering_bound = false;
    }
    if (multi_scattering_bound) {
        const rhi::ScopedLabel label(cmd, "Multiple scattering");
        cmd.transition_image(multi_scattering_image_, kSingleSubresource, lookup_state_,
                             rhi::ResourceState::ComputeWrite);
        const MultiScatteringPushConstants multi_push{
            .size = lighting::kAtmosphereMultiScatteringSize,
            .directions = lighting::kAtmosphereMultiScatteringDirections,
            .steps = lighting::kAtmosphereMultiScatteringSteps,
            .transmittance_width = static_cast<float>(lighting::kAtmosphereTransmittanceWidth),
            .transmittance_height = static_cast<float>(lighting::kAtmosphereTransmittanceHeight)};
        cmd.push_constants(multi_scattering_pipeline_, &multi_push, sizeof(multi_push));
        cmd.dispatch(atmosphere_groups(lighting::kAtmosphereMultiScatteringSize),
                     atmosphere_groups(lighting::kAtmosphereMultiScatteringSize), 1);
        cmd.transition_image(multi_scattering_image_, kSingleSubresource,
                             rhi::ResourceState::ComputeWrite, rhi::ResourceState::ShaderReadOnly);
    } else {
        // The multiple-scattering lookup no longer matches the record: the next frame with a sky
        // rebuilds both. An unbuilt image is still moved to the read state, so both lookups stay
        // in one known state.
        if (lookup_state_ == rhi::ResourceState::Undefined) {
            cmd.transition_image(multi_scattering_image_, kSingleSubresource,
                                 rhi::ResourceState::Undefined, rhi::ResourceState::ShaderReadOnly);
        }
        lookups_built_ = false;
    }
    cmd.transition_image(transmittance_image_, kSingleSubresource,
                         rhi::ResourceState::ComputeShaderReadOnly,
                         rhi::ResourceState::ShaderReadOnly);
    lookup_state_ = rhi::ResourceState::ShaderReadOnly;
}

void SceneRenderer::record_sky_view(rhi::CommandList& cmd) {
    // The sky view samples the settings-dependent lookups, which must have been written and must
    // hold this frame's medium (a refused lookup pass leaves lookups_built_ false).
    if (!stats_.atmosphere_active || !lookups_built_ ||
        lookup_state_ != rhi::ResourceState::ShaderReadOnly) {
        return;
    }
    ensure_frame_uploaded();
    try {
        cmd.bind_pipeline(sky_view_pipeline_);
        cmd.bind_group(
            sky_view_pipeline_, "pass",
            {{"atmosphere", atmosphere_range_},
             {"transmittance", rhi::SampledTextureView{.image = transmittance_image_}},
             {"multi_scattering", rhi::SampledTextureView{.image = multi_scattering_image_}},
             {"linear_clamp", rhi::StaticSampler::LinearClamp},
             {"destination", rhi::StorageTextureView{.image = sky_view_image_}}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Atmosphere sky-view pass not recorded: {}",
                         error.what());
        return; // the previous sky view (if any) stays in ShaderReadOnly
    }
    const rhi::ScopedLabel label(cmd, "Sky view");
    // The lookups are read by this compute pass, then by fragment shaders again.
    for (const rhi::ImageHandle lookup : {transmittance_image_, multi_scattering_image_}) {
        cmd.transition_image(lookup, kSingleSubresource, rhi::ResourceState::ShaderReadOnly,
                             rhi::ResourceState::ComputeShaderReadOnly);
    }
    cmd.transition_image(sky_view_image_, kSingleSubresource, sky_view_state_,
                         rhi::ResourceState::ComputeWrite);
    const SkyViewPushConstants push{
        .width = lighting::kAtmosphereSkyViewWidth,
        .height = lighting::kAtmosphereSkyViewHeight,
        .steps = lighting::kAtmosphereSkyViewSteps,
        .transmittance_width = static_cast<float>(lighting::kAtmosphereTransmittanceWidth),
        .transmittance_height = static_cast<float>(lighting::kAtmosphereTransmittanceHeight),
        .multi_scattering_size = static_cast<float>(lighting::kAtmosphereMultiScatteringSize)};
    cmd.push_constants(sky_view_pipeline_, &push, sizeof(push));
    cmd.dispatch(atmosphere_groups(lighting::kAtmosphereSkyViewWidth),
                 atmosphere_groups(lighting::kAtmosphereSkyViewHeight), 1);
    cmd.transition_image(sky_view_image_, kSingleSubresource, rhi::ResourceState::ComputeWrite,
                         rhi::ResourceState::ShaderReadOnly);
    for (const rhi::ImageHandle lookup : {transmittance_image_, multi_scattering_image_}) {
        cmd.transition_image(lookup, kSingleSubresource, rhi::ResourceState::ComputeShaderReadOnly,
                             rhi::ResourceState::ShaderReadOnly);
    }
    sky_view_state_ = rhi::ResourceState::ShaderReadOnly;
    sky_view_recorded_ = true;
    sky_view_params_ = frame_sky_params_;
}

void SceneRenderer::sync_sky_environment() {
    if (!sky_view_params_.has_value() || sky_view_state_ != rhi::ResourceState::ShaderReadOnly ||
        !sky_view_image_.valid()) {
        return; // no frame has written the sky view yet
    }
    const lighting::AtmosphereParams written = *sky_view_params_;
    if (sky_environment_params_.has_value() &&
        same_sky_lighting(*sky_environment_params_, written)) {
        return;
    }
    // Not retried until the sun or the settings change, whatever the outcome.
    sky_environment_params_ = written;
    try {
        if (sky_builder_ == nullptr) {
            sky_builder_ = std::make_unique<EnvironmentBuilder>(device_, shader_directory_);
        }
        if (!sky_diffuse_buffer_.valid()) {
            sky_diffuse_buffer_ =
                device_.create_buffer({.size = lighting::kEnvironmentDiffuseShSize,
                                       .usage = rhi::BufferUsage::StorageBuffer,
                                       .memory = rhi::MemoryUsage::GpuOnly});
            if (!sky_diffuse_buffer_.valid()) {
                AURORE_LOG_ERROR("SceneRenderer", "Sky environment diffuse buffer not created");
                return;
            }
        }
        EnvironmentBuildResult built =
            sky_builder_->build_sky({.sky_view = sky_view_image_,
                                     .params = written,
                                     .diffuse_output = sky_diffuse_buffer_});
        if (!built.map.has_value()) {
            return; // the builder logged the cause; the previous environment (if any) stays
        }
        sky_map_ = std::move(built.map);
        stats_.sky_environment_rebuilt = true;
        AURORE_LOG_INFO("SceneRenderer", "Sky environment built: {} compute jobs, {:.1f} ms",
                        built.stats.jobs, built.stats.job_milliseconds);
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Sky environment not built: {}", error.what());
    }
}

void SceneRenderer::record_aerial_perspective(rhi::CommandList& cmd) {
    // Like the sky view, the volume samples the settings-dependent lookups, which must hold this
    // frame's medium.
    if (!stats_.atmosphere_active || !lookups_built_ ||
        lookup_state_ != rhi::ResourceState::ShaderReadOnly) {
        return;
    }
    ensure_frame_uploaded();
    try {
        cmd.bind_pipeline(aerial_perspective_pipeline_);
        cmd.bind_group(
            aerial_perspective_pipeline_, "pass",
            {{"atmosphere", atmosphere_range_},
             {"transmittance", rhi::SampledTextureView{.image = transmittance_image_}},
             {"multi_scattering", rhi::SampledTextureView{.image = multi_scattering_image_}},
             {"linear_clamp", rhi::StaticSampler::LinearClamp},
             {"destination", rhi::StorageTextureView{.image = aerial_perspective_image_}}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Atmosphere aerial-perspective pass not recorded: {}",
                         error.what());
        return; // the volume (if ever written) stays in ShaderReadOnly as it was
    }
    const rhi::ScopedLabel label(cmd, "Aerial perspective");
    for (const rhi::ImageHandle lookup : {transmittance_image_, multi_scattering_image_}) {
        cmd.transition_image(lookup, kSingleSubresource, rhi::ResourceState::ShaderReadOnly,
                             rhi::ResourceState::ComputeShaderReadOnly);
    }
    cmd.transition_image(aerial_perspective_image_, kSingleSubresource, aerial_perspective_state_,
                         rhi::ResourceState::ComputeWrite);
    const BackgroundBasis basis = background_basis(camera_);
    AerialPerspectivePushConstants push{};
    std::memcpy(push.forward, glm::value_ptr(basis.forward), sizeof(push.forward));
    std::memcpy(push.right_scaled, glm::value_ptr(basis.right_scaled), sizeof(push.right_scaled));
    std::memcpy(push.up_scaled, glm::value_ptr(basis.up_scaled), sizeof(push.up_scaled));
    push.transmittance_width = static_cast<float>(lighting::kAtmosphereTransmittanceWidth);
    push.transmittance_height = static_cast<float>(lighting::kAtmosphereTransmittanceHeight);
    push.multi_scattering_size = static_cast<float>(lighting::kAtmosphereMultiScatteringSize);
    push.size = lighting::kAtmosphereAerialPerspectiveSize;
    push.steps_per_slice = lighting::kAtmosphereAerialPerspectiveStepsPerSlice;
    cmd.push_constants(aerial_perspective_pipeline_, &push, sizeof(push));
    cmd.dispatch(atmosphere_groups(lighting::kAtmosphereAerialPerspectiveSize),
                 atmosphere_groups(lighting::kAtmosphereAerialPerspectiveSize), 1);
    cmd.transition_image(aerial_perspective_image_, kSingleSubresource,
                         rhi::ResourceState::ComputeWrite, rhi::ResourceState::ShaderReadOnly);
    for (const rhi::ImageHandle lookup : {transmittance_image_, multi_scattering_image_}) {
        cmd.transition_image(lookup, kSingleSubresource, rhi::ResourceState::ComputeShaderReadOnly,
                             rhi::ResourceState::ShaderReadOnly);
    }
    aerial_perspective_state_ = rhi::ResourceState::ShaderReadOnly;
}

void SceneRenderer::ensure_frame_uploaded() {
    if (frame_uploaded_) {
        return;
    }
    if (plan_.instances.size() > instance_capacity_) {
        std::uint32_t capacity = instance_capacity_;
        while (capacity < plan_.instances.size()) {
            capacity *= 2;
        }
        create_instance_buffers(capacity);
    }
    const std::size_t slot =
        static_cast<std::size_t>(uploaded_frames_++ % instance_buffers_.size());
    current_instance_buffer_ = instance_buffers_[slot];
    if (!plan_.instances.empty()) {
        device_.upload_buffer_data(current_instance_buffer_, 0, plan_.instances.data(),
                                   plan_.instances.size() * sizeof(InstanceData));
    }
    upload_frame_records(slot);
    frame_uploaded_ = true;
}

void SceneRenderer::upload_frame_records(std::size_t slot) {
    const std::size_t base = slot * record_offsets_.stride;
    // The records up to the lights in use go up together; then the materials in use.
    const auto put = [this](std::size_t offset, const void* data, std::size_t size) {
        std::memcpy(frame_record_bytes_.data() + offset, data, size);
    };
    put(record_offsets_.cascades, cascades_.data(), sizeof(cascades_));
    put(record_offsets_.environment, &environment_record_.params,
        sizeof(environment_record_.params));
    put(record_offsets_.atmosphere, &atmosphere_record_, sizeof(atmosphere_record_));
    put(record_offsets_.fog, &fog_record_, sizeof(fog_record_));
    put(record_offsets_.terrain, &terrain_record_, sizeof(terrain_record_));
    put(record_offsets_.vegetation, &vegetation_params_, sizeof(vegetation_params_));
    const std::size_t light_bytes = std::span(light_set_.lights).size_bytes();
    put(record_offsets_.lights, light_set_.lights.data(), light_bytes);
    device_.upload_buffer_data(frame_records_, base, frame_record_bytes_.data(),
                               record_offsets_.lights + light_bytes);
    if (!materials_.empty()) {
        device_.upload_buffer_data(frame_records_, base + record_offsets_.materials,
                                   materials_.data(), std::span(materials_).size_bytes());
    }

    const auto record = [this, base](std::size_t offset, std::size_t size) {
        return rhi::BufferRange{.buffer = frame_records_, .offset = base + offset, .size = size};
    };
    const auto image_or = [](bool present, rhi::ImageHandle image, rhi::ImageHandle black,
                             std::uint32_t mip_count = 1) {
        return present ? rhi::SampledTextureView{.image = image, .mip_count = mip_count}
                       : rhi::SampledTextureView{.image = black};
    };
    const EnvironmentRecord& environment = environment_record_;
    const bool sky = stats_.atmosphere_active;
    lights_range_ =
        record(record_offsets_.lights, lighting::kMaxLights * sizeof(lighting::LightData));
    atmosphere_range_ = record(record_offsets_.atmosphere, sizeof(lighting::AtmosphereParams));
    fog_range_ = record(record_offsets_.fog, sizeof(lighting::FogParams));
    vegetation_range_ = record(record_offsets_.vegetation, sizeof(VegetationParams));
    frame_block_ = {
        {"lights", lights_range_},
        {"cluster_ranges", rhi::BufferRange{.buffer = cluster_ranges_}},
        {"light_indices", rhi::BufferRange{.buffer = light_indices_}},
        {"shadow_cascades", record(record_offsets_.cascades, sizeof(cascades_))},
        {"shadow_map", rhi::SampledTextureView{.image = shadow_map_}},
        {"shadow_sampler", rhi::StaticSampler::ShadowCompare},
        {"environment", record(record_offsets_.environment, sizeof(lighting::EnvironmentParams))},
        {"environment_diffuse",
         sky_diffuse_ ? rhi::BufferRange{.buffer = sky_diffuse_buffer_}
                      : record(record_offsets_.environment, lighting::kEnvironmentDiffuseShSize)},
        {"environment_specular",
         image_or(environment.active, environment.cube, black_cube_, environment.mip_count)},
        {"environment_brdf", image_or(environment.active, environment.brdf_lookup, black_image_)},
        {"atmosphere", atmosphere_range_},
        {"atmosphere_transmittance", image_or(sky, transmittance_image_, black_image_)},
        {"atmosphere_multi_scattering", image_or(sky, multi_scattering_image_, black_image_)},
        {"atmosphere_sky_view", image_or(sky, sky_view_image_, black_image_)},
        {"atmosphere_aerial_perspective",
         image_or(stats_.aerial_perspective_active, aerial_perspective_image_, black_volume_)},
        {"fog", fog_range_},
        {"fog_volume", image_or(stats_.fog_volume_bound, fog_integrated_image_, black_volume_)},
        {"linear_clamp", rhi::StaticSampler::LinearClamp}};
    scene_block_ = {
        {"materials", record(record_offsets_.materials,
                             gpu_layouts::kMaxMaterials * sizeof(gpu_layouts::MaterialParams))},
        {"terrain", record(record_offsets_.terrain, sizeof(TerrainParams))},
        {"vegetation", vegetation_range_}};
}

std::span<const rhi::BindGroupResource> SceneRenderer::frame_block() {
    ensure_frame_uploaded();
    return frame_block_;
}

std::span<const rhi::BindGroupResource> SceneRenderer::scene_block() {
    ensure_frame_uploaded();
    return scene_block_;
}

void SceneRenderer::bind_lit_pipeline(rhi::CommandList& cmd, rhi::PipelineHandle pipeline) {
    cmd.bind_pipeline(pipeline);
    cmd.bind_group(pipeline, "scene", scene_block());
    cmd.bind_group(pipeline, "frame", frame_block());
}

void SceneRenderer::record_shadow_cascade(rhi::CommandList& cmd, std::uint32_t cascade_index) {
    ensure_frame_uploaded();
    if (!shadows_active_ || cascade_index >= shadows::kCascadeCount) {
        return;
    }
    const rhi::ScopedLabel label(cmd, std::format("Shadow cascade {}", cascade_index));
    cmd.begin_shadow_rendering(shadow_map_, cascade_index, shadows::kShadowMapResolution, 1.0F);
    cmd.bind_pipeline(shadow_pipeline_);

    ShadowPushConstants push{};
    std::memcpy(push.view_projection, cascades_[cascade_index].view_projection,
                sizeof(push.view_projection));
    cmd.push_constants(shadow_pipeline_, &push, sizeof(push));

    const rhi::BufferHandle instance_buffer[1] = {current_instance_buffer_};
    const std::uint64_t zero_offset[1] = {0};
    cmd.bind_vertex_buffers(2, instance_buffer, zero_offset);

    rhi::BufferHandle bound_position{};
    rhi::BufferHandle bound_index{};
    bool any_masked = false;
    for (std::size_t i = 0; i < plan_.draws.size(); ++i) {
        const Draw& record = plan_.draws[i];
        if (!record.casts_shadow) {
            continue;
        }
        if (record.alpha_masked) {
            any_masked = true;
            continue;
        }
        if (!(record.position_buffer == bound_position)) {
            cmd.bind_vertex_buffer(record.position_buffer); // binding 0
            bound_position = record.position_buffer;
        }
        if (!(record.index_buffer == bound_index)) {
            cmd.bind_index_buffer(record.index_buffer);
            bound_index = record.index_buffer;
        }
        cmd.draw_indexed(record.index_count, record.first_index, 1, static_cast<std::uint32_t>(i));
    }
    if (any_masked) {
        draw_masked_shadow(cmd, cascade_index);
    }
    draw_vegetation(cmd, cascade_index + 1);
    draw_grass_shadow(cmd, cascade_index);
    draw_terrain_shadow(cmd, cascade_index);
    cmd.end_rendering();
}

void SceneRenderer::draw_masked_shadow(rhi::CommandList& cmd, std::uint32_t cascade_index) {
    cmd.bind_pipeline(shadow_alpha_pipeline_);
    cmd.bind_group(shadow_alpha_pipeline_, "scene", scene_block());
    ShadowAlphaPushConstants push{};
    std::memcpy(push.view_projection, cascades_[cascade_index].view_projection,
                sizeof(push.view_projection));
    const std::uint64_t zero_offsets[3] = {0, 0, 0};
    rhi::BufferHandle bound_position{};
    rhi::BufferHandle bound_attribute{};
    rhi::BufferHandle bound_index{};
    for (std::size_t i = 0; i < plan_.draws.size(); ++i) {
        const Draw& record = plan_.draws[i];
        if (!record.casts_shadow || !record.alpha_masked) {
            continue;
        }
        if (!(record.position_buffer == bound_position) ||
            !(record.attribute_buffer == bound_attribute)) {
            const rhi::BufferHandle buffers[3] = {record.position_buffer, record.attribute_buffer,
                                                  current_instance_buffer_};
            cmd.bind_vertex_buffers(0, buffers, zero_offsets);
            bound_position = record.position_buffer;
            bound_attribute = record.attribute_buffer;
        }
        if (!(record.index_buffer == bound_index)) {
            cmd.bind_index_buffer(record.index_buffer);
            bound_index = record.index_buffer;
        }
        push.material_index = record.material_index;
        push.bindless_texture_index = record.bindless_texture_index;
        cmd.push_constants(shadow_alpha_pipeline_, &push, sizeof(push));
        cmd.draw_indexed(record.index_count, record.first_index, 1, static_cast<std::uint32_t>(i));
    }
}

void SceneRenderer::draw_terrain_shadow(rhi::CommandList& cmd, std::uint32_t cascade_index) {
    const auto& chunks = terrain_plan_.cascades[cascade_index];
    if (chunks.empty()) {
        return;
    }
    cmd.bind_pipeline(terrain_shadow_pipeline_);
    TerrainShadowPushConstants push{};
    std::memcpy(push.view_projection, cascades_[cascade_index].view_projection,
                sizeof(push.view_projection));
    push.camera_position[0] = camera_.position.x;
    push.camera_position[1] = camera_.position.y;
    push.camera_position[2] = camera_.position.z;
    cmd.push_constants(terrain_shadow_pipeline_, &push, sizeof(push));
    const rhi::BufferHandle instance_buffer[1] = {current_instance_buffer_};
    const std::uint64_t zero_offset[1] = {0};
    cmd.bind_vertex_buffers(2, instance_buffer, zero_offset);
    for (const TerrainChunkDraw& chunk : chunks) {
        cmd.bind_vertex_buffer(terrain_chunks_[chunk.chunk].lods[chunk.lod].vertex_buffer);
        cmd.bind_index_buffer(terrain_index_buffers_[chunk.lod]);
        cmd.draw_indexed(terrain_index_counts_[chunk.lod], 0, 1, chunk.instance);
    }
}

void SceneRenderer::prepare_vegetation(const VegetationInput* input, double time_seconds) {
    if (input == nullptr || !vegetation_pipeline_.valid()) {
        if (vegetation_buffer_.valid()) {
            device_.destroy_buffer(vegetation_buffer_); // deferred past the frames in flight
            vegetation_buffer_ = {};
        }
        vegetation_has_revision_ = false;
        vegetation_draws_.clear();
        prepare_grass(nullptr);
        return;
    }
    if (!vegetation_has_revision_ || input->revision != vegetation_revision_) {
        vegetation_has_revision_ = true;
        vegetation_revision_ = input->revision;
        if (vegetation_buffer_.valid()) {
            device_.destroy_buffer(vegetation_buffer_);
            vegetation_buffer_ = {};
        }
        vegetation_draws_.clear();
        vegetation_draw_casts_.clear();
        const std::string error = vegetation_input_error(*input);
        if (!error.empty()) {
            AURORE_LOG_WARN("SceneRenderer", "Vegetation not drawn: {}", error);
        } else if (!input->instances.empty() && !input->draws.empty()) {
            create_vegetation_buffer(*input);
        }
    }
    const bool grass = prepare_grass(input->grass);
    const bool plants = vegetation_buffer_.valid();
    if (!plants && !grass) {
        return;
    }
    const std::span<const shadows::ShadowCascadeData> cascades =
        shadows_active_ ? std::span<const shadows::ShadowCascadeData>(cascades_)
                        : std::span<const shadows::ShadowCascadeData>{};
    // The counts of the buffer's revision, not of this frame's spans.
    VegetationInput counts = *input;
    counts.instances = {};
    counts.types = {};
    counts.draws = {};
    vegetation_params_ =
        make_vegetation_params(counts, plants ? vegetation_layout_ : VegetationBufferLayout{},
                               camera_.view_projection(), cascades, camera_.position, time_seconds);
    vegetation_params_.flags = 0;
    if (plants) {
        vegetation_params_.instance_count = vegetation_instance_count_;
        vegetation_params_.type_count = vegetation_type_count_;
        vegetation_params_.draw_count = static_cast<std::uint32_t>(vegetation_draws_.size());
        vegetation_params_.flags = kVegetationFlagActive;
        stats_.vegetation_instances = vegetation_instance_count_;
    }
    if (grass) {
        // The grass casts the sun's shadows when the cascades are drawn (0038:T005b).
        float shadow_margin = 0.0F;
        if (shadows_active_ && grass_shadow_pipeline_.valid()) {
            const lighting::LightData& sun = light_set_.lights[0];
            shadow_margin = grass_shadow_margin(input->grass->height_max,
                                                core::Vec3{sun.position_or_direction[0],
                                                           sun.position_or_direction[1],
                                                           sun.position_or_direction[2]});
        }
        fill_grass_params(vegetation_params_, *input->grass, grass_layout_, camera_.position,
                          shadow_margin);
        stats_.grass_cells = static_cast<std::uint32_t>(vegetation_params_.grass_grid[2]) *
                             static_cast<std::uint32_t>(vegetation_params_.grass_grid[3]);
    }
    vegetation_active_ = plants;
    grass_active_ = grass && stats_.grass_cells > 0;
}

void SceneRenderer::create_vegetation_buffer(const VegetationInput& input) {
    vegetation_layout_ = build_vegetation_buffer(input, vegetation_slot_bases_);
    try {
        vegetation_buffer_ = device_.create_buffer(
            {.size = static_cast<std::size_t>(vegetation_layout_.total_size),
             .usage = rhi::BufferUsage::VertexBuffer | rhi::BufferUsage::StorageBuffer |
                      rhi::BufferUsage::IndirectBuffer | rhi::BufferUsage::TransferDst,
             .memory = rhi::MemoryUsage::GpuOnly});
        device_.upload_buffer_data(vegetation_buffer_, 0, vegetation_layout_.initial_bytes.data(),
                                   vegetation_layout_.initial_bytes.size());
    } catch (const std::exception& failure) {
        AURORE_LOG_ERROR("SceneRenderer", "Vegetation buffer not created: {}", failure.what());
        if (vegetation_buffer_.valid()) {
            device_.destroy_buffer(vegetation_buffer_);
            vegetation_buffer_ = {};
        }
        return;
    }
    vegetation_layout_.initial_bytes.clear();
    vegetation_layout_.initial_bytes.shrink_to_fit();
    vegetation_draws_.assign(input.draws.begin(), input.draws.end());
    vegetation_draw_casts_.assign(vegetation_draws_.size(), 0);
    for (const VegetationTypeInput& type : input.types) {
        for (std::uint32_t d = type.first_draw; d < type.first_draw + type.draw_count; ++d) {
            vegetation_draw_casts_[d] = type.cast_shadows ? 1 : 0;
        }
    }
    vegetation_instance_count_ = static_cast<std::uint32_t>(input.instances.size());
    vegetation_type_count_ = static_cast<std::uint32_t>(input.types.size());
    stats_.vegetation_uploaded = true;
}

bool SceneRenderer::prepare_grass(const GrassInput* input) {
    const auto release = [this] {
        if (grass_buffer_.valid()) {
            device_.destroy_buffer(grass_buffer_); // deferred past the frames in flight
            grass_buffer_ = {};
        }
        grass_has_revision_ = false;
    };
    const bool wanted = input != nullptr && grass_generate_pipeline_.valid() &&
                        std::ranges::any_of(input->layer_density, [](float d) { return d > 0.0F; });
    if (!wanted) {
        release();
        grass_warning_.clear();
        return false;
    }
    const std::string error = grass_input_error(*input);
    if (!error.empty()) {
        if (error != grass_warning_) {
            AURORE_LOG_WARN("SceneRenderer", "Grass not drawn: {}", error);
            grass_warning_ = error;
        }
        release();
        return false;
    }
    grass_warning_.clear();
    if (!grass_has_revision_ || input->terrain_revision != grass_revision_ ||
        input->sample_count != grass_sample_count_) {
        release();
        grass_has_revision_ = true;
        grass_revision_ = input->terrain_revision;
        grass_sample_count_ = input->sample_count;
        grass_layout_ = build_grass_buffer(*input);
        try {
            grass_buffer_ = device_.create_buffer(
                {.size = static_cast<std::size_t>(grass_layout_.total_size),
                 .usage = rhi::BufferUsage::VertexBuffer | rhi::BufferUsage::StorageBuffer |
                          rhi::BufferUsage::IndirectBuffer | rhi::BufferUsage::TransferDst,
                 .memory = rhi::MemoryUsage::GpuOnly});
            device_.upload_buffer_data(grass_buffer_, 0, grass_layout_.initial_bytes.data(),
                                       grass_layout_.initial_bytes.size());
        } catch (const std::exception& failure) {
            AURORE_LOG_ERROR("SceneRenderer", "Grass buffer not created: {}", failure.what());
            if (grass_buffer_.valid()) {
                device_.destroy_buffer(grass_buffer_);
                grass_buffer_ = {};
            }
        }
        grass_layout_.initial_bytes.clear();
        grass_layout_.initial_bytes.shrink_to_fit();
        stats_.grass_uploaded = grass_buffer_.valid();
    }
    grass_material_index_ = input->material_index;
    grass_texture_index_ = input->bindless_texture_index;
    return grass_buffer_.valid();
}

void SceneRenderer::record_vegetation(rhi::CommandList& cmd) {
    vegetation_recorded_ = false;
    if (!vegetation_active_) {
        return;
    }
    ensure_frame_uploaded();
    try {
        cmd.bind_pipeline(vegetation_pipeline_);
        cmd.bind_group(vegetation_pipeline_, "pass",
                       {{"params", vegetation_range_},
                        {"vegetation", rhi::BufferRange{.buffer = vegetation_buffer_}}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Vegetation culling not recorded: {}", error.what());
        return;
    }
    const auto groups = [](std::uint64_t threads) {
        return static_cast<std::uint32_t>((threads + kVegetationGroupSize - 1) /
                                          kVegetationGroupSize);
    };
    const rhi::ScopedLabel label(cmd, "Vegetation culling");
    // The previous frame's indirect and instance reads of the buffer come first.
    cmd.memory_barrier(rhi::ResourceState::IndirectArgumentRead, rhi::ResourceState::ComputeWrite);
    cmd.memory_barrier(rhi::ResourceState::VertexBufferRead, rhi::ResourceState::ComputeWrite);
    VegetationCullPushConstants push{.mode = 0, .view = 0};
    cmd.push_constants(vegetation_pipeline_, &push, sizeof(push));
    cmd.dispatch(
        groups(std::uint64_t{vegetation_params_.view_count} * vegetation_params_.draw_count), 1, 1);
    for (std::uint32_t view = 0; view < vegetation_params_.view_count; ++view) {
        // The buffer is one storage binding: every dispatch reads and writes the whole range.
        cmd.memory_barrier(rhi::ResourceState::ComputeWrite, rhi::ResourceState::ComputeWrite);
        cmd.memory_barrier(rhi::ResourceState::ComputeWrite,
                           rhi::ResourceState::ComputeShaderReadOnly);
        push.mode = 1;
        push.view = view;
        cmd.push_constants(vegetation_pipeline_, &push, sizeof(push));
        cmd.dispatch(groups(vegetation_params_.instance_count), 1, 1);
    }
    cmd.memory_barrier(rhi::ResourceState::ComputeWrite, rhi::ResourceState::IndirectArgumentRead);
    cmd.memory_barrier(rhi::ResourceState::ComputeWrite, rhi::ResourceState::VertexBufferRead);
    vegetation_recorded_ = true;
}

void SceneRenderer::draw_vegetation(rhi::CommandList& cmd, std::uint32_t view) {
    if (!vegetation_recorded_ || view >= vegetation_params_.view_count) {
        return;
    }
    const auto draw_count = static_cast<std::uint32_t>(vegetation_draws_.size());
    if (view == 0) {
        LitPushConstants push =
            lit_push_constants(camera_, cluster_range_, render_width_, render_height_);
        rhi::PipelineHandle bound_pipeline{};
        for (std::uint32_t d = 0; d < draw_count; ++d) {
            const VegetationDrawInput& draw = vegetation_draws_[d];
            Draw variant_of{};
            variant_of.model = draw.part_transform;
            variant_of.alpha_masked = draw.alpha_masked;
            variant_of.double_sided = draw.double_sided;
            const rhi::PipelineHandle pipeline = foliage_lit_pipeline(lit_variant(variant_of));
            if (!(pipeline == bound_pipeline)) {
                bind_lit_pipeline(cmd, pipeline);
                bound_pipeline = pipeline;
            }
            const rhi::BufferHandle buffers[3] = {draw.position_buffer, draw.attribute_buffer,
                                                  vegetation_buffer_};
            const std::uint64_t offsets[3] = {
                0, 0, vegetation_output_offset(vegetation_layout_, 0, vegetation_slot_bases_[d])};
            cmd.bind_vertex_buffers(0, buffers, offsets);
            cmd.bind_index_buffer(draw.index_buffer);
            push.bindless_texture_index = draw.bindless_texture_index;
            push.material_index = draw.material_index;
            cmd.push_constants(pipeline, &push, sizeof(push));
            cmd.draw_indexed_indirect(vegetation_buffer_,
                                      vegetation_args_offset(vegetation_layout_, draw_count, 0, d),
                                      1, rhi::kDrawIndexedIndirectCommandSize);
        }
        return;
    }
    const std::uint32_t cascade = view - 1;
    rhi::PipelineHandle bound_pipeline{};
    const auto bind_caster = [&](rhi::PipelineHandle pipeline) {
        if (!(pipeline == bound_pipeline)) {
            cmd.bind_pipeline(pipeline);
            cmd.bind_group(pipeline, "scene", scene_block());
            bound_pipeline = pipeline;
        }
    };
    for (std::uint32_t d = 0; d < draw_count; ++d) {
        const VegetationDrawInput& draw = vegetation_draws_[d];
        if (vegetation_draw_casts_[d] == 0) {
            continue;
        }
        const std::uint64_t instance_offset =
            vegetation_output_offset(vegetation_layout_, view, vegetation_slot_bases_[d]);
        if (draw.alpha_masked) {
            bind_caster(foliage_shadow_alpha_pipeline_);
            ShadowAlphaPushConstants push{};
            std::memcpy(push.view_projection, cascades_[cascade].view_projection,
                        sizeof(push.view_projection));
            push.material_index = draw.material_index;
            push.bindless_texture_index = draw.bindless_texture_index;
            cmd.push_constants(foliage_shadow_alpha_pipeline_, &push, sizeof(push));
            const rhi::BufferHandle buffers[3] = {draw.position_buffer, draw.attribute_buffer,
                                                  vegetation_buffer_};
            const std::uint64_t offsets[3] = {0, 0, instance_offset};
            cmd.bind_vertex_buffers(0, buffers, offsets);
        } else {
            bind_caster(foliage_shadow_pipeline_);
            ShadowPushConstants push{};
            std::memcpy(push.view_projection, cascades_[cascade].view_projection,
                        sizeof(push.view_projection));
            cmd.push_constants(foliage_shadow_pipeline_, &push, sizeof(push));
            const rhi::BufferHandle position[1] = {draw.position_buffer};
            const std::uint64_t zero[1] = {0};
            cmd.bind_vertex_buffers(0, position, zero);
            const rhi::BufferHandle instances[1] = {vegetation_buffer_};
            const std::uint64_t offset[1] = {instance_offset};
            cmd.bind_vertex_buffers(2, instances, offset);
        }
        cmd.bind_index_buffer(draw.index_buffer);
        cmd.draw_indexed_indirect(vegetation_buffer_,
                                  vegetation_args_offset(vegetation_layout_, draw_count, view, d),
                                  1, rhi::kDrawIndexedIndirectCommandSize);
    }
}

void SceneRenderer::record_grass(rhi::CommandList& cmd) {
    grass_recorded_ = false;
    if (!grass_active_) {
        return;
    }
    ensure_frame_uploaded();
    try {
        cmd.bind_pipeline(grass_generate_pipeline_);
        cmd.bind_group(
            grass_generate_pipeline_, "pass",
            {{"params", vegetation_range_}, {"grass", rhi::BufferRange{.buffer = grass_buffer_}}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Grass generation not recorded: {}", error.what());
        return;
    }
    const rhi::ScopedLabel label(cmd, "Grass generation");
    // The previous frame's indirect and instance reads of the buffer come first.
    cmd.memory_barrier(rhi::ResourceState::IndirectArgumentRead, rhi::ResourceState::ComputeWrite);
    cmd.memory_barrier(rhi::ResourceState::VertexBufferRead, rhi::ResourceState::ComputeWrite);
    GrassPushConstants push{.mode = 0};
    cmd.push_constants(grass_generate_pipeline_, &push, sizeof(push));
    cmd.dispatch(1, 1, 1);
    // The buffer is one storage binding: every dispatch reads and writes the whole range.
    cmd.memory_barrier(rhi::ResourceState::ComputeWrite, rhi::ResourceState::ComputeWrite);
    push.mode = 1;
    cmd.push_constants(grass_generate_pipeline_, &push, sizeof(push));
    const auto groups = [](std::int32_t cells) {
        return (static_cast<std::uint32_t>(cells) + kGrassGroupSide - 1) / kGrassGroupSide;
    };
    cmd.dispatch(groups(vegetation_params_.grass_grid[2]), groups(vegetation_params_.grass_grid[3]),
                 1);
    cmd.memory_barrier(rhi::ResourceState::ComputeWrite, rhi::ResourceState::ComputeWrite);
    push.mode = 2;
    cmd.push_constants(grass_generate_pipeline_, &push, sizeof(push));
    cmd.dispatch(1, 1, 1);
    cmd.memory_barrier(rhi::ResourceState::ComputeWrite, rhi::ResourceState::IndirectArgumentRead);
    cmd.memory_barrier(rhi::ResourceState::ComputeWrite, rhi::ResourceState::VertexBufferRead);
    grass_recorded_ = true;
}

void SceneRenderer::draw_grass(rhi::CommandList& cmd) {
    if (!grass_recorded_) {
        return;
    }
    const std::size_t mode =
        heatmap_ ? kModeHeatmap : (shadows_active_ ? kModeShadows : kModeNoShadows);
    const rhi::PipelineHandle pipeline = grass_pipelines_[mode];
    bind_lit_pipeline(cmd, pipeline);
    LitPushConstants push =
        lit_push_constants(camera_, cluster_range_, render_width_, render_height_);
    push.bindless_texture_index = grass_texture_index_;
    push.material_index = grass_material_index_;
    cmd.push_constants(pipeline, &push, sizeof(push));
    const rhi::BufferHandle buffers[2] = {grass_strip_vertices_, grass_buffer_};
    const std::uint64_t offsets[2] = {0, grass_layout_.output_offset};
    cmd.bind_vertex_buffers(0, buffers, offsets);
    cmd.bind_index_buffer(grass_strip_indices_);
    cmd.draw_indexed_indirect(grass_buffer_, grass_layout_.args_offset, 1,
                              rhi::kDrawIndexedIndirectCommandSize);
}

void SceneRenderer::draw_grass_shadow(rhi::CommandList& cmd, std::uint32_t cascade_index) {
    if (!grass_recorded_ || !grass_shadow_pipeline_.valid()) {
        return;
    }
    // The cascade selects its receivers by view depth from the previous cascade's far split; a
    // blade (no deeper than its horizontal distance, at most the draw distance) shades a receiver
    // at most the margin away, so a cascade starting beyond both has no grass shadow.
    if (cascade_index > 0 &&
        cascades_[cascade_index - 1].far_split_depth >
            vegetation_params_.grass_view[0] + vegetation_params_.grass_shadow_margin) {
        return;
    }
    cmd.bind_pipeline(grass_shadow_pipeline_);
    cmd.bind_group(grass_shadow_pipeline_, "scene", scene_block());
    ShadowPushConstants push{};
    std::memcpy(push.view_projection, cascades_[cascade_index].view_projection,
                sizeof(push.view_projection));
    cmd.push_constants(grass_shadow_pipeline_, &push, sizeof(push));
    const rhi::BufferHandle buffers[2] = {grass_strip_vertices_, grass_buffer_};
    const std::uint64_t offsets[2] = {0, grass_layout_.output_offset};
    cmd.bind_vertex_buffers(0, buffers, offsets);
    cmd.bind_index_buffer(grass_strip_indices_);
    cmd.draw_indexed_indirect(grass_buffer_, grass_layout_.args_offset, 1,
                              rhi::kDrawIndexedIndirectCommandSize);
    ++stats_.grass_shadow_cascades;
}

void SceneRenderer::record_light_culling(rhi::CommandList& cmd) {
    if (!light_culling_) {
        return;
    }
    ensure_frame_uploaded();
    const rhi::ScopedLabel label(cmd, "Light culling");
    cmd.bind_pipeline(culling_pipeline_);
    cmd.bind_group(culling_pipeline_, "pass",
                   {{"lights", lights_range_},
                    {"cluster_ranges", rhi::BufferRange{.buffer = cluster_ranges_}},
                    {"light_indices", rhi::BufferRange{.buffer = light_indices_}}});
    // Every frame uses the same cluster buffers: the previous one's fragment shaders and fog
    // injection may still be reading them, so this frame's compute writes come after those reads.
    cmd.memory_barrier(rhi::ResourceState::ShaderReadOnly, rhi::ResourceState::ComputeWrite);
    cmd.memory_barrier(rhi::ResourceState::ComputeShaderReadOnly, rhi::ResourceState::ComputeWrite);

    CullingPushConstants push{};
    const core::Mat4 view = camera_.view();
    std::memcpy(push.view, glm::value_ptr(view), sizeof(push.view));
    push.near_plane = camera_.near_plane;
    push.far_plane = cluster_range_; // the clusters' depth range (ADR-0036 section 4)
    push.tan_half_fov_y = std::tan(camera_.fov_radians * 0.5F);
    push.aspect = camera_.aspect;
    push.light_count = static_cast<std::uint32_t>(light_set_.lights.size());
    cmd.push_constants(culling_pipeline_, &push, sizeof(push));

    cmd.dispatch(lighting::kClusterGridX, lighting::kClusterGridY, lighting::kClusterGridZ);

    // Explicit compute-write -> fragment-read barrier (the render graph does not track these
    // GPU-internal buffers, spec 0008 T006).
    cmd.memory_barrier(rhi::ResourceState::ComputeWrite, rhi::ResourceState::ShaderReadOnly);
}

void SceneRenderer::record_fog(rhi::CommandList& cmd) {
    if (!stats_.fog_active || !fog_injected_images_[0].valid() ||
        !fog_injected_images_[1].valid() || !fog_integrated_image_.valid() ||
        fog_volume_width_ == 0 || fog_volume_height_ == 0) {
        return;
    }
    // The injected volumes are used in turn: this frame writes the one the last fog frame did not,
    // and reads the other as its history when it is usable.
    const std::uint32_t history_index = fog_history_index_;
    const std::uint32_t target_index = history_index ^ 1U;
    const rhi::ImageHandle target = fog_injected_images_[target_index];
    const rhi::ImageHandle history = fog_injected_images_[history_index];
    const bool use_history = stats_.fog_history_used;
    try {
        cmd.bind_pipeline(fog_inject_pipeline_);
        cmd.bind_group(fog_inject_pipeline_, "frame", frame_block());
        cmd.bind_group(fog_inject_pipeline_, "pass",
                       {{"history", rhi::SampledTextureView{.image = history}},
                        {"destination", rhi::StorageTextureView{.image = target}},
                        {"linear_clamp", rhi::StaticSampler::LinearClamp}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Fog injection pass not recorded: {}", error.what());
        return;
    }
    {
        const rhi::ScopedLabel label(cmd, "Fog injection");
        // The shadow map is sampled by the injection (one comparison per froxel). Without active
        // shadows it is still moved, from whatever this renderer last left it in (its content is
        // not read: the push constants say so), so the descriptor's layout always matches.
        cmd.transition_image(shadow_map_, shadow_map_state_,
                             rhi::ResourceState::ComputeShaderReadOnly);
        cmd.transition_image(target, kSingleSubresource, fog_injected_states_[target_index],
                             rhi::ResourceState::ComputeWrite);
        // A history nothing has written yet is bound all the same (the push constants say not to
        // read it), so its layout must match too.
        if (fog_injected_states_[history_index] == rhi::ResourceState::Undefined) {
            cmd.transition_image(history, kSingleSubresource, rhi::ResourceState::Undefined,
                                 rhi::ResourceState::ComputeShaderReadOnly);
            fog_injected_states_[history_index] = rhi::ResourceState::ComputeShaderReadOnly;
        }

        const lighting::FogViewRays rays =
            lighting::fog_view_rays(glm::inverse(camera_.view_projection()), camera_.position);
        FogInjectPushConstants inject{};
        put_vec3(inject.camera_position, rays.position);
        put_vec3(inject.ray_centre, rays.centre);
        put_vec3(inject.ray_right, rays.right);
        put_vec3(inject.ray_up, rays.up);
        inject.size = fog_volume_width_ | (fog_volume_height_ << 16U);
        inject.jitter = stats_.fog_jitter;
        // The point lights (ADR-0034 section 4, 0036:T002b) come from the clusters the culling pass
        // wrote just before; without that pass the cluster buffers are not this frame's.
        const bool point_lights = light_culling_;
        if (point_lights) {
            // record_light_culling ordered its writes before the fragment reads only.
            cmd.memory_barrier(rhi::ResourceState::ComputeWrite,
                               rhi::ResourceState::ComputeShaderReadOnly);
        }
        inject.flags = (shadows_active_ ? kFogInjectShadows : 0U) |
                       (use_history ? kFogInjectHistory : 0U) |
                       (point_lights ? kFogInjectPointLights : 0U);
        inject.near_plane = camera_.near_plane;
        inject.far_plane = cluster_range_; // the lit shader's cluster range (ADR-0036 section 4)
        inject.noise_offset_x = fog_noise_offset_.x;
        inject.noise_offset_y = fog_noise_offset_.y;
        inject.noise_offset_z = fog_noise_offset_.z;
        if (use_history) {
            const glm::mat3 to_previous = lighting::fog_reprojection_matrix(fog_history_rays_);
            put_vec3(inject.previous_position, fog_history_rays_.position);
            put_vec3(inject.to_previous_row0, glm::row(to_previous, 0));
            put_vec3(inject.to_previous_row1, glm::row(to_previous, 1));
            put_vec3(inject.to_previous_row2, glm::row(to_previous, 2));
        }
        cmd.push_constants(fog_inject_pipeline_, &inject, sizeof(inject));
        cmd.dispatch(groups_of(fog_volume_width_, kFogInjectGroupEdge),
                     groups_of(fog_volume_height_, kFogInjectGroupEdge),
                     groups_of(lighting::kFogVolumeSliceCount, kFogInjectGroupEdge));
        cmd.transition_image(target, kSingleSubresource, rhi::ResourceState::ComputeWrite,
                             rhi::ResourceState::ComputeShaderReadOnly);
        fog_injected_states_[target_index] = rhi::ResourceState::ComputeShaderReadOnly;
        cmd.transition_image(shadow_map_, rhi::ResourceState::ComputeShaderReadOnly,
                             rhi::ResourceState::ShaderReadOnly);
        shadow_map_state_ = rhi::ResourceState::ShaderReadOnly;
        // This frame is the next one's history.
        fog_history_index_ = target_index;
        fog_history_key_ = fog_frame_key_;
        fog_history_rays_ = rays;
        ++fog_frame_index_;
    }
    try {
        cmd.bind_pipeline(fog_integrate_pipeline_);
        cmd.bind_group(fog_integrate_pipeline_, "pass",
                       {{"fog", fog_range_},
                        {"injected", rhi::SampledTextureView{.image = target}},
                        {"destination", rhi::StorageTextureView{.image = fog_integrated_image_}},
                        {"linear_clamp", rhi::StaticSampler::LinearClamp}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Fog integration pass not recorded: {}", error.what());
        return;
    }
    const rhi::ScopedLabel label(cmd, "Fog integration");
    cmd.transition_image(fog_integrated_image_, kSingleSubresource, fog_integrated_state_,
                         rhi::ResourceState::ComputeWrite);
    const FogIntegratePushConstants integrate{.width = fog_volume_width_,
                                              .height = fog_volume_height_};
    cmd.push_constants(fog_integrate_pipeline_, &integrate, sizeof(integrate));
    cmd.dispatch(groups_of(fog_volume_width_, kFogIntegrateGroupEdge),
                 groups_of(fog_volume_height_, kFogIntegrateGroupEdge), 1);
    cmd.transition_image(fog_integrated_image_, kSingleSubresource,
                         rhi::ResourceState::ComputeWrite, rhi::ResourceState::ShaderReadOnly);
    fog_integrated_state_ = rhi::ResourceState::ShaderReadOnly;
    stats_.fog_volume_recorded = true;
}

void SceneRenderer::record_prepasses(rhi::CommandList& cmd) {
    ensure_frame_uploaded();
    // Before the cascades, which draw the culled shadow casters.
    record_vegetation(cmd);
    record_grass(cmd);
    record_atmosphere_lookups(cmd);
    record_sky_view(cmd);
    record_aerial_perspective(cmd);
    if (shadows_active_) {
        cmd.transition_image(shadow_map_, shadow_map_state_,
                             rhi::ResourceState::DepthAttachmentWrite);
        for (std::uint32_t cascade = 0; cascade < shadows::kCascadeCount; ++cascade) {
            record_shadow_cascade(cmd, cascade);
        }
        cmd.transition_image(shadow_map_, rhi::ResourceState::DepthAttachmentWrite,
                             rhi::ResourceState::ShaderReadOnly);
        shadow_map_state_ = rhi::ResourceState::ShaderReadOnly;
    }
    record_light_culling(cmd);
    // After the cascades (ADR-0034 section 4): the injection samples the shadow map.
    record_fog(cmd);
}

void SceneRenderer::select_targets(std::uint32_t width, std::uint32_t height) {
    frame_targets_.reset();
    if (width == 0 || height == 0) {
        return;
    }
    ++target_frames_;
    for (std::size_t i = 0; i < targets_.size(); ++i) {
        if (targets_[i].width == width && targets_[i].height == height) {
            targets_[i].last_used = target_frames_;
            frame_targets_ = i;
            return;
        }
    }
    SceneTargets created{.width = width, .height = height, .last_used = target_frames_};
    try {
        rhi::ImageDesc hdr{};
        hdr.width = width;
        hdr.height = height;
        hdr.format = kHdrColorFormat;
        hdr.usage = rhi::ImageUsage::ColorAttachment | rhi::ImageUsage::Sampled;
        hdr.memory = rhi::MemoryUsage::GpuOnly;
        created.hdr = device_.create_image(hdr);
        rhi::ImageDesc depth = hdr;
        depth.format = kDepthFormat;
        depth.usage = rhi::ImageUsage::DepthStencilAttachment | rhi::ImageUsage::Sampled;
        created.depth = device_.create_image(depth);
    } catch (...) {
        if (created.hdr.valid()) {
            device_.destroy_image(created.hdr);
        }
        throw;
    }
    if (targets_.size() < kTargetCacheCapacity) {
        targets_.push_back(created);
        frame_targets_ = targets_.size() - 1;
        return;
    }
    // Retire the least recently used size (the device defers the destruction past in-flight
    // frames).
    const auto oldest = std::ranges::min_element(
        targets_, {}, [](const SceneTargets& targets) { return targets.last_used; });
    device_.destroy_image(oldest->hdr);
    device_.destroy_image(oldest->depth);
    *oldest = created;
    frame_targets_ = static_cast<std::size_t>(oldest - targets_.begin());
}

rhi::ImageHandle SceneRenderer::hdr_target() const noexcept {
    return frame_targets_ ? targets_[*frame_targets_].hdr : rhi::ImageHandle{};
}

rhi::ImageHandle SceneRenderer::depth_target() const noexcept {
    return frame_targets_ ? targets_[*frame_targets_].depth : rhi::ImageHandle{};
}

void SceneRenderer::record_scene(rhi::CommandList& cmd, const ScenePassTargets& targets) {
    if (entity_id_output_ && !targets.entity_id.valid()) {
        throw std::invalid_argument("SceneRenderer::record_scene: the renderer writes entity ids, "
                                    "but no id target is given");
    }
    if (!frame_targets_) {
        return;
    }
    const rhi::ScopedLabel label(cmd, preview_frame_ ? "Preview scene HDR" : "Scene HDR");
    SceneTargets& frame = targets_[*frame_targets_];
    cmd.transition_image(frame.hdr, frame.hdr_state, rhi::ResourceState::ColorAttachmentWrite);
    cmd.transition_image(frame.depth, frame.depth_state, rhi::ResourceState::DepthAttachmentWrite);
    rhi::OffscreenRenderingDesc rendering{
        .color_image = frame.hdr,
        .depth_image = frame.depth,
        .clear_color = {targets.clear_color[0], targets.clear_color[1], targets.clear_color[2],
                        0.0F},
        .clear_depth = kSceneDepthClear, // the far plane under reverse-Z (ADR-0036 section 1)
    };
    if (entity_id_output_) {
        rendering.auxiliary_color_image = targets.entity_id;
        rendering.auxiliary_clear_color = targets.entity_id_clear;
    }
    cmd.begin_offscreen_rendering(rendering);
    draw_scene(cmd);
    cmd.end_rendering();
    cmd.transition_image(frame.hdr, rhi::ResourceState::ColorAttachmentWrite,
                         rhi::ResourceState::ShaderReadOnly);
    cmd.transition_image(frame.depth, rhi::ResourceState::DepthAttachmentWrite,
                         rhi::ResourceState::ShaderReadOnly);
    frame.hdr_state = rhi::ResourceState::ShaderReadOnly;
    frame.depth_state = rhi::ResourceState::ShaderReadOnly;
    scene_recorded_ = true;
}

void SceneRenderer::draw_post(rhi::CommandList& cmd) {
    if (!scene_recorded_ || !frame_targets_) {
        return;
    }
    const rhi::ScopedLabel label(cmd, preview_frame_ ? "Preview post" : "Post");
    const SceneTargets& frame = targets_[*frame_targets_];
    PostPushConstants push{};
    // The depth target holds reverse-Z depth (ADR-0036 section 1).
    const core::Mat4 inverse_view_projection = glm::inverse(reverse_z_view_projection(camera_));
    std::memcpy(push.inverse_view_projection, glm::value_ptr(inverse_view_projection),
                sizeof(push.inverse_view_projection));
    push.camera_position[0] = camera_.position.x;
    push.camera_position[1] = camera_.position.y;
    push.camera_position[2] = camera_.position.z;
    push.screen_size[0] = static_cast<float>(frame.width);
    push.screen_size[1] = static_cast<float>(frame.height);
    // The volume is sampled only when the frame block names it and this frame rewrote it.
    push.fog_flags = stats_.fog_volume_bound && stats_.fog_volume_recorded ? kPostFogVolume : 0U;
    push.far_plane = background_fog_distance_; // the background's fog distance (ADR-0036)
    cmd.bind_pipeline(post_pipeline_);
    cmd.bind_group(post_pipeline_, "frame", frame_block());
    cmd.bind_group(post_pipeline_, "pass",
                   {{"scene_color", rhi::SampledTextureView{.image = frame.hdr}},
                    {"scene_depth", rhi::SampledTextureView{.image = frame.depth}}});
    cmd.push_constants(post_pipeline_, &push, sizeof(push));
    cmd.draw(3);
}

void SceneRenderer::draw_terrain(rhi::CommandList& cmd) {
    if (terrain_plan_.view.empty()) {
        return;
    }
    const std::size_t mode =
        heatmap_ ? kModeHeatmap : (shadows_active_ ? kModeShadows : kModeNoShadows);
    const rhi::PipelineHandle pipeline = terrain_lit_pipelines_[mode];
    bind_lit_pipeline(cmd, pipeline);
    // The terrain fragment stage reads its material from the terrain record, not from the push
    // constants' material and texture indices.
    const LitPushConstants push =
        lit_push_constants(camera_, cluster_range_, render_width_, render_height_);
    cmd.push_constants(pipeline, &push, sizeof(push));
    const std::uint64_t zero_offsets[3] = {0, 0, 0};
    for (const TerrainChunkDraw& chunk : terrain_plan_.view) {
        const TerrainLodMesh& mesh = terrain_chunks_[chunk.chunk].lods[chunk.lod];
        const rhi::BufferHandle buffers[3] = {mesh.vertex_buffer, mesh.attribute_buffer,
                                              current_instance_buffer_};
        cmd.bind_vertex_buffers(0, buffers, zero_offsets);
        cmd.bind_index_buffer(terrain_index_buffers_[chunk.lod]);
        cmd.draw_indexed(terrain_index_counts_[chunk.lod], 0, 1, chunk.instance);
    }
}

void SceneRenderer::draw_scene(rhi::CommandList& cmd) {
    ensure_frame_uploaded();
    // The environment background first (ADR-0023 section 7): a full-screen triangle with no
    // depth test and no depth write, so every mesh drawn after it simply overwrites it, and its
    // id is the null entity. The sky is drawn only once a frame has written its sky view.
    if (background_active_ && (!sky_background_ || sky_view_recorded_)) {
        const BackgroundBasis basis = background_basis(camera_);
        BackgroundPushConstants background_push{};
        std::memcpy(background_push.forward, glm::value_ptr(basis.forward),
                    sizeof(background_push.forward));
        std::memcpy(background_push.right_scaled, glm::value_ptr(basis.right_scaled),
                    sizeof(background_push.right_scaled));
        std::memcpy(background_push.up_scaled, glm::value_ptr(basis.up_scaled),
                    sizeof(background_push.up_scaled));
        cmd.bind_pipeline(background_pipeline_);
        cmd.bind_group(background_pipeline_, "frame", frame_block());
        cmd.push_constants(background_pipeline_, &background_push, sizeof(background_push));
        cmd.draw(3);
    }
    // The terrain first: a large occluder in front of most meshes; then the plants on it.
    draw_terrain(cmd);
    draw_vegetation(cmd, 0);
    draw_grass(cmd);
    if (plan_.draws.empty()) {
        return;
    }

    LitPushConstants push =
        lit_push_constants(camera_, cluster_range_, render_width_, render_height_);

    const std::uint64_t zero_offsets[3] = {0, 0, 0};
    rhi::BufferHandle bound_position{};
    rhi::BufferHandle bound_attribute{};
    rhi::BufferHandle bound_index{};

    for (std::size_t variant = 0; variant < kLitVariantCount; ++variant) {
        const std::size_t begin = plan_.variant_begin[variant];
        const std::size_t end = plan_.variant_begin[variant + 1];
        if (begin >= end) {
            continue;
        }
        const rhi::PipelineHandle pipeline = lit_pipeline(variant);
        bind_lit_pipeline(cmd, pipeline);
        for (std::size_t i = begin; i < end; ++i) {
            const Draw& record = plan_.draws[i];
            if (!(record.position_buffer == bound_position) ||
                !(record.attribute_buffer == bound_attribute)) {
                const rhi::BufferHandle buffers[3] = {
                    record.position_buffer, record.attribute_buffer, current_instance_buffer_};
                cmd.bind_vertex_buffers(0, buffers, zero_offsets);
                bound_position = record.position_buffer;
                bound_attribute = record.attribute_buffer;
            }
            if (!(record.index_buffer == bound_index)) {
                cmd.bind_index_buffer(record.index_buffer);
                bound_index = record.index_buffer;
            }
            push.bindless_texture_index = record.bindless_texture_index;
            push.material_index = record.material_index;
            cmd.push_constants(pipeline, &push, sizeof(push));
            cmd.draw_indexed(record.index_count, record.first_index, 1,
                             static_cast<std::uint32_t>(i));
        }
    }
}

} // namespace aurore::scene_renderer
