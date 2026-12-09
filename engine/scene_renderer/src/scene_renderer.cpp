#include <aurore/core/logging.hpp>
#include <aurore/lighting/cluster_config.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>
#include <aurore/shader_system/reflection.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <glm/gtc/matrix_access.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>

#include "shader_file.hpp"

namespace aurore::scene_renderer {

namespace {

// Matches textured_mesh.{vert,frag}.slang's PushConstants exactly (128 B, KI-0004).
struct LitPushConstants {
    float view_projection[16];
    std::uint32_t bindless_texture_index;
    std::uint32_t material_index;
    std::uint32_t _padding[2];
    float camera_position[3];
    float _padding2;
    float camera_forward[3];
    float screen_width;
    float screen_height;
    float near_plane;
    float far_plane;
    float _padding3;
};
static_assert(sizeof(LitPushConstants) == 128);

// Matches environment_background.frag.slang's PushConstants exactly: the camera ray basis.
struct BackgroundPushConstants {
    float forward[3];
    float _pad0;
    float right_scaled[3];
    float _pad1;
    float up_scaled[3];
    float _pad2;
};
static_assert(sizeof(BackgroundPushConstants) == 48);

// Matches post_process.frag.slang's PushConstants exactly (0036:T001; the fog flags and the far
// plane since 0036:T002).
struct PostPushConstants {
    float inverse_view_projection[16];
    float camera_position[3];
    std::uint32_t fog_flags;
    float screen_size[2];
    float far_plane;
    float _pad1;
};
static_assert(sizeof(PostPushConstants) == 96);
constexpr std::uint32_t kPostFogVolume = 1; // post_process.frag.slang's kPostFogVolume

// Matches fog_inject.comp.slang's PushConstants exactly (0036:T002, T002a): the current camera's
// view rays and the previous camera, with the volume size, jitter, flags and noise drift in the
// spare fourth components (128 B, the guaranteed push-constant range).
struct FogInjectPushConstants {
    float camera_position[3];
    std::uint32_t size; // width | height << 16
    float ray_centre[3];
    float jitter;
    float ray_right[3];
    std::uint32_t flags;
    float ray_up[3];
    float noise_offset_x;
    float previous_position[3];
    float noise_offset_y;
    float to_previous_row0[3];
    float noise_offset_z;
    float to_previous_row1[3];
    float near_plane; // the cluster lookup's depth range (0036:T002b)
    float to_previous_row2[3];
    float far_plane;
};
static_assert(sizeof(FogInjectPushConstants) == 128);
constexpr std::uint32_t kFogInjectShadows = 1;     // fog_inject.comp.slang's kFogInjectShadows
constexpr std::uint32_t kFogInjectHistory = 2;     // fog_inject.comp.slang's kFogInjectHistory
constexpr std::uint32_t kFogInjectPointLights = 4; // fog_inject.comp.slang's kFogInjectPointLights

void put_vec3(float (&destination)[3], const glm::vec3& value) noexcept {
    destination[0] = value.x;
    destination[1] = value.y;
    destination[2] = value.z;
}

// Matches fog_integrate.comp.slang's PushConstants exactly (0036:T002).
struct FogIntegratePushConstants {
    std::uint32_t width;
    std::uint32_t height;
    std::uint32_t _pad[2];
};
static_assert(sizeof(FogIntegratePushConstants) == 16);
constexpr std::uint32_t kFogInjectGroupEdge = 4;    // numthreads(4, 4, 4) of fog_inject
constexpr std::uint32_t kFogIntegrateGroupEdge = 8; // numthreads(8, 8, 1) of fog_integrate

[[nodiscard]] std::uint32_t groups_of(std::uint32_t count, std::uint32_t edge) noexcept {
    return (count + edge - 1) / edge;
}

// Matches light_culling.comp.slang's CullingPushConstants exactly (spec 0008 T008/T009).
struct CullingPushConstants {
    float view[16];
    float near_plane;
    float far_plane;
    float tan_half_fov_y;
    float aspect;
    std::uint32_t light_count;
    std::uint32_t _pad[3];
};
static_assert(sizeof(CullingPushConstants) == 96);

// Matches atmosphere_transmittance.comp.slang's PushConstants.
struct TransmittancePushConstants {
    std::uint32_t width;
    std::uint32_t height;
    std::uint32_t steps;
    std::uint32_t _pad;
};
static_assert(sizeof(TransmittancePushConstants) == 16);

// Matches atmosphere_multi_scattering.comp.slang's PushConstants.
struct MultiScatteringPushConstants {
    std::uint32_t size;
    std::uint32_t directions;
    std::uint32_t steps;
    std::uint32_t _pad0;
    float transmittance_width;
    float transmittance_height;
    float _pad1[2];
};
static_assert(sizeof(MultiScatteringPushConstants) == 32);

// Matches atmosphere_sky_view.comp.slang's PushConstants.
struct SkyViewPushConstants {
    std::uint32_t width;
    std::uint32_t height;
    std::uint32_t steps;
    std::uint32_t _pad0;
    float transmittance_width;
    float transmittance_height;
    float multi_scattering_size;
    float _pad1;
};
static_assert(sizeof(SkyViewPushConstants) == 32);

// Matches atmosphere_aerial_perspective.comp.slang's PushConstants: the camera ray basis
// (background_basis) and the volume's sizes.
struct AerialPerspectivePushConstants {
    float forward[3];
    float transmittance_width;
    float right_scaled[3];
    float transmittance_height;
    float up_scaled[3];
    float multi_scattering_size;
    std::uint32_t size;
    std::uint32_t steps_per_slice;
    std::uint32_t _pad0;
    std::uint32_t _pad1;
};
static_assert(sizeof(AerialPerspectivePushConstants) == 64);

constexpr std::uint32_t kAtmosphereWorkgroupEdge = 8; // numthreads(8, 8, 1) of every pass
constexpr rhi::ImageSubresourceRange kSingleSubresource{
    .base_mip = 0, .mip_count = 1, .base_layer = 0, .layer_count = 1};

[[nodiscard]] std::uint32_t atmosphere_groups(std::uint32_t edge) noexcept {
    return (edge + kAtmosphereWorkgroupEdge - 1) / kAtmosphereWorkgroupEdge;
}

// Matches shadow_depth.vert.slang's PushConstants exactly (the cascade's light view-projection).
struct ShadowPushConstants {
    float view_projection[16];
};
static_assert(sizeof(ShadowPushConstants) == 64);

// Matches terrain.vert.slang's SHADOW_DEPTH=1 PushConstants: the cascade's view-projection, then
// the camera position the morph uses.
struct TerrainShadowPushConstants {
    float view_projection[16];
    float camera_position[3];
    float pad;
};
static_assert(sizeof(TerrainShadowPushConstants) == 80);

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

using detail::read_binary_file;

// Fails fast when a shader's descriptor binding drifts from the RHI's fixed layout.
void validate_descriptor_binding(const std::filesystem::path& reflection_json_path,
                                 const std::string& parameter_name, std::uint32_t expected_set,
                                 std::uint32_t expected_binding) {
    std::ifstream stream(reflection_json_path);
    if (!stream.is_open()) {
        AURORE_LOG_FATAL("SceneRenderer", "Failed to open shader reflection JSON: {}",
                         reflection_json_path.string());
        throw std::runtime_error("scene_renderer: failed to open " + reflection_json_path.string());
    }
    std::ostringstream buffer;
    buffer << stream.rdbuf();

    const auto reflection = shader_system::parse_reflection_json(buffer.str());
    const shader_system::ShaderParameter* param = nullptr;
    for (const auto& p : reflection.parameters) {
        if (p.name == parameter_name) {
            param = &p;
            break;
        }
    }
    if (param == nullptr) {
        AURORE_LOG_FATAL("SceneRenderer", "Shader reflection for '{}' has no parameter named '{}'.",
                         reflection_json_path.string(), parameter_name);
        throw std::runtime_error("scene_renderer: shader reflection missing " + parameter_name);
    }
    if (param->set != expected_set || param->binding != expected_binding) {
        AURORE_LOG_FATAL("SceneRenderer",
                         "Shader '{}' parameter '{}' is bound at set={}, binding={}, but the RHI "
                         "expects set={}, binding={}.",
                         reflection_json_path.string(), parameter_name, param->set, param->binding,
                         expected_set, expected_binding);
        throw std::runtime_error("scene_renderer: descriptor binding mismatch for " +
                                 parameter_name);
    }
}

std::string frag_permutation(bool heatmap, bool shadows, bool entity_id) {
    return std::string("textured_mesh.frag.slang.DEBUG_HEATMAP=") + (heatmap ? "1" : "0") +
           ",ENABLE_SHADOWS=" + (shadows ? "1" : "0") +
           ",ENTITY_ID_OUTPUT=" + (entity_id ? "1" : "0") +
           ",INSTANCED_TRANSFORM=1,USE_ALPHA_TEST=0";
}

// The terrain fragment stage's permutation (0037:T002a); INSTANCED_TRANSFORM is always 1 there.
std::string terrain_frag_permutation(bool heatmap, bool shadows, bool entity_id) {
    return std::string("terrain.frag.slang.DEBUG_HEATMAP=") + (heatmap ? "1" : "0") +
           ",ENABLE_SHADOWS=" + (shadows ? "1" : "0") +
           ",ENTITY_ID_OUTPUT=" + (entity_id ? "1" : "0");
}

rhi::VertexAttribute attribute(std::uint32_t location, std::uint32_t binding, rhi::Format format,
                               std::uint32_t offset) {
    return rhi::VertexAttribute{
        .location = location, .binding = binding, .format = format, .offset = offset};
}

} // namespace

std::filesystem::path default_shader_directory() {
    return std::filesystem::path(AURORE_SCENE_RENDERER_SHADERS_DIR);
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

    // The shaders' descriptor bindings must match the RHI's fixed set-0 layout.
    const std::filesystem::path frag_reflection =
        directory / (frag_permutation(false, true, desc.entity_id_output) + ".json");
    validate_descriptor_binding(frag_reflection, "textures", rhi::kBindlessDescriptorSet,
                                rhi::kBindlessDescriptorBinding);
    validate_descriptor_binding(frag_reflection, "materials", rhi::kMaterialBufferDescriptorSet,
                                rhi::kMaterialBufferDescriptorBinding);
    validate_descriptor_binding(frag_reflection, "lights", rhi::kLightBufferDescriptorSet,
                                rhi::kLightBufferDescriptorBinding);
    validate_descriptor_binding(frag_reflection, "clusterRanges",
                                rhi::kClusterRangeBufferDescriptorSet,
                                rhi::kClusterRangeBufferDescriptorBinding);
    validate_descriptor_binding(frag_reflection, "lightIndexList",
                                rhi::kLightIndexListBufferDescriptorSet,
                                rhi::kLightIndexListBufferDescriptorBinding);
    validate_descriptor_binding(frag_reflection, "shadowCascades",
                                rhi::kShadowCascadeBufferDescriptorSet,
                                rhi::kShadowCascadeBufferDescriptorBinding);
    validate_descriptor_binding(frag_reflection, "shadowMap", rhi::kShadowMapArrayDescriptorSet,
                                rhi::kShadowMapArrayDescriptorBinding);
    validate_descriptor_binding(frag_reflection, "environmentSpecular",
                                rhi::kEnvironmentSpecularDescriptorSet,
                                rhi::kEnvironmentSpecularDescriptorBinding);
    validate_descriptor_binding(frag_reflection, "environmentBrdf",
                                rhi::kEnvironmentBrdfLookupDescriptorSet,
                                rhi::kEnvironmentBrdfLookupDescriptorBinding);
    validate_descriptor_binding(frag_reflection, "environmentParams",
                                rhi::kEnvironmentParamsDescriptorSet,
                                rhi::kEnvironmentParamsDescriptorBinding);
    // The post pass (0036:T001): the exposure, the aerial perspective (0035:T002a, moved here from
    // the lit shader: the froxel volume and the atmosphere record) and the pass inputs.
    const std::filesystem::path post_reflection = directory / "post_process.frag.slang.json";
    validate_descriptor_binding(post_reflection, "environmentParams",
                                rhi::kEnvironmentParamsDescriptorSet,
                                rhi::kEnvironmentParamsDescriptorBinding);
    validate_descriptor_binding(post_reflection, "atmosphereAerialPerspective",
                                rhi::kAtmosphereAerialPerspectiveDescriptorSet,
                                rhi::kAtmosphereAerialPerspectiveDescriptorBinding);
    validate_descriptor_binding(post_reflection, "atmosphere", rhi::kAtmosphereParamsDescriptorSet,
                                rhi::kAtmosphereParamsDescriptorBinding);
    validate_descriptor_binding(post_reflection, "sceneColor", rhi::kPassInputDescriptorSet,
                                rhi::kPassInputColorBinding);
    validate_descriptor_binding(post_reflection, "sceneDepth", rhi::kPassInputDescriptorSet,
                                rhi::kPassInputDepthBinding);
    entity_id_output_ = desc.entity_id_output;

    const auto vert_spv =
        read_binary_file(directory / "textured_mesh.vert.slang.INSTANCED_TRANSFORM=1.spv");
    const auto culling_spv = read_binary_file(directory / "light_culling.comp.slang.spv");
    const auto shadow_vert_spv =
        read_binary_file(directory / "shadow_depth.vert.slang.INSTANCED_TRANSFORM=1.spv");

    // Streams: 0 = position (12 B), 1 = normal/uv/tangent attributes (36 B), 2 = per-instance
    // (96 B).
    rhi::GraphicsPipelineDesc base{};
    base.vertex_shader = {
        .stage = rhi::ShaderStage::Vertex, .spirv = vert_spv, .entry_point = "main"};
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
        const auto frag_spv = read_binary_file(
            directory /
            (frag_permutation(mode.heatmap, mode.shadows, desc.entity_id_output) + ".spv"));
        for (std::size_t winding = 0; winding < 2; ++winding) {
            rhi::GraphicsPipelineDesc pipeline = base;
            pipeline.fragment_shader = {
                .stage = rhi::ShaderStage::Fragment, .spirv = frag_spv, .entry_point = "main"};
            pipeline.front_face =
                winding == 0 ? rhi::FrontFace::CounterClockwise : rhi::FrontFace::Clockwise;
            lit_pipelines_[winding][mode.mode] = device_.create_graphics_pipeline(pipeline);
        }
    }

    light_culling_ = desc.light_culling;
    if (light_culling_) {
        rhi::ComputePipelineDesc culling_desc{};
        culling_desc.compute_shader = {
            .stage = rhi::ShaderStage::Compute, .spirv = culling_spv, .entry_point = "main"};
        culling_desc.push_constant_size = sizeof(CullingPushConstants);
        culling_pipeline_ = device_.create_compute_pipeline(culling_desc);
    }

    // The optional environment background (ADR-0023 section 7, 0024:T005): one full-screen
    // pipeline over the same attachments as the lit ones, with no vertex input, no depth test
    // and no depth write.
    if (desc.environment_background) {
        const std::string id_suffix = desc.entity_id_output ? "1" : "0";
        const std::string frag_name =
            "environment_background.frag.slang.ENTITY_ID_OUTPUT=" + id_suffix;
        validate_descriptor_binding(directory / (frag_name + ".json"), "environmentSpecular",
                                    rhi::kEnvironmentSpecularDescriptorSet,
                                    rhi::kEnvironmentSpecularDescriptorBinding);
        validate_descriptor_binding(directory / (frag_name + ".json"), "environmentParams",
                                    rhi::kEnvironmentParamsDescriptorSet,
                                    rhi::kEnvironmentParamsDescriptorBinding);
        // The sky (0035:T002): the record, the transmittance and the sky-view lookups.
        validate_descriptor_binding(directory / (frag_name + ".json"), "atmosphere",
                                    rhi::kAtmosphereParamsDescriptorSet,
                                    rhi::kAtmosphereParamsDescriptorBinding);
        validate_descriptor_binding(directory / (frag_name + ".json"), "atmosphereTransmittance",
                                    rhi::kAtmosphereTransmittanceDescriptorSet,
                                    rhi::kAtmosphereTransmittanceDescriptorBinding);
        validate_descriptor_binding(directory / (frag_name + ".json"), "atmosphereSkyView",
                                    rhi::kAtmosphereSkyViewDescriptorSet,
                                    rhi::kAtmosphereSkyViewDescriptorBinding);
        const auto background_vert =
            read_binary_file(directory / "environment_background.vert.slang.spv");
        const auto background_frag = read_binary_file(directory / (frag_name + ".spv"));
        rhi::GraphicsPipelineDesc background{};
        background.vertex_shader = {
            .stage = rhi::ShaderStage::Vertex, .spirv = background_vert, .entry_point = "main"};
        background.fragment_shader = {
            .stage = rhi::ShaderStage::Fragment, .spirv = background_frag, .entry_point = "main"};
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
        background_pipeline_ = device_.create_graphics_pipeline(background);
    }

    // The atmosphere passes (ADR-0033 sections 1 and 3): the settings-dependent lookups
    // (0035:T001a), the per-frame sky view (0035:T002) and aerial perspective (0035:T002a), four
    // compute pipelines reading the device-global record and writing through the compute set.
    if (desc.atmosphere) {
        const auto validate_record = [&](const char* file) {
            validate_descriptor_binding(directory / (std::string(file) + ".json"), "atmosphere",
                                        rhi::kAtmosphereParamsDescriptorSet,
                                        rhi::kAtmosphereParamsDescriptorBinding);
        };
        validate_record("atmosphere_transmittance.comp.slang");
        validate_record("atmosphere_multi_scattering.comp.slang");
        for (const char* file :
             {"atmosphere_sky_view.comp.slang", "atmosphere_aerial_perspective.comp.slang"}) {
            validate_record(file);
            validate_descriptor_binding(directory / (std::string(file) + ".json"),
                                        "atmosphereTransmittance",
                                        rhi::kAtmosphereTransmittanceDescriptorSet,
                                        rhi::kAtmosphereTransmittanceDescriptorBinding);
            validate_descriptor_binding(directory / (std::string(file) + ".json"),
                                        "atmosphereMultiScattering",
                                        rhi::kAtmosphereMultiScatteringDescriptorSet,
                                        rhi::kAtmosphereMultiScatteringDescriptorBinding);
        }
        rhi::ComputePipelineDesc transmittance{};
        const auto transmittance_spv =
            read_binary_file(directory / "atmosphere_transmittance.comp.slang.spv");
        transmittance.compute_shader = {
            .stage = rhi::ShaderStage::Compute, .spirv = transmittance_spv, .entry_point = "main"};
        transmittance.push_constant_size = sizeof(TransmittancePushConstants);
        transmittance_pipeline_ = device_.create_compute_pipeline(transmittance);

        rhi::ComputePipelineDesc multi_scattering{};
        const auto multi_scattering_spv =
            read_binary_file(directory / "atmosphere_multi_scattering.comp.slang.spv");
        multi_scattering.compute_shader = {.stage = rhi::ShaderStage::Compute,
                                           .spirv = multi_scattering_spv,
                                           .entry_point = "main"};
        multi_scattering.push_constant_size = sizeof(MultiScatteringPushConstants);
        multi_scattering_pipeline_ = device_.create_compute_pipeline(multi_scattering);

        rhi::ComputePipelineDesc sky_view{};
        const auto sky_view_spv =
            read_binary_file(directory / "atmosphere_sky_view.comp.slang.spv");
        sky_view.compute_shader = {
            .stage = rhi::ShaderStage::Compute, .spirv = sky_view_spv, .entry_point = "main"};
        sky_view.push_constant_size = sizeof(SkyViewPushConstants);
        sky_view_pipeline_ = device_.create_compute_pipeline(sky_view);

        rhi::ComputePipelineDesc aerial_perspective{};
        const auto aerial_perspective_spv =
            read_binary_file(directory / "atmosphere_aerial_perspective.comp.slang.spv");
        aerial_perspective.compute_shader = {.stage = rhi::ShaderStage::Compute,
                                             .spirv = aerial_perspective_spv,
                                             .entry_point = "main"};
        aerial_perspective.push_constant_size = sizeof(AerialPerspectivePushConstants);
        aerial_perspective_pipeline_ = device_.create_compute_pipeline(aerial_perspective);

        // The volumetric fog (ADR-0034 section 1, 0036:T002): the injection and integration
        // passes read the device-global fog record and write through the compute set.
        for (const char* file : {"fog_inject.comp.slang", "fog_integrate.comp.slang"}) {
            validate_descriptor_binding(directory / (std::string(file) + ".json"), "fog",
                                        rhi::kFogParamsDescriptorSet,
                                        rhi::kFogParamsDescriptorBinding);
        }
        const auto inject_json = directory / "fog_inject.comp.slang.json";
        validate_descriptor_binding(inject_json, "lights", 0, rhi::kLightBufferDescriptorBinding);
        validate_descriptor_binding(inject_json, "shadowCascades", 0,
                                    rhi::kShadowCascadeBufferDescriptorBinding);
        validate_descriptor_binding(inject_json, "shadowMap", 0,
                                    rhi::kShadowMapArrayDescriptorBinding);
        validate_descriptor_binding(inject_json, "environmentParams", 0,
                                    rhi::kEnvironmentParamsDescriptorBinding);
        rhi::ComputePipelineDesc fog_inject{};
        const auto fog_inject_spv = read_binary_file(directory / "fog_inject.comp.slang.spv");
        fog_inject.compute_shader = {
            .stage = rhi::ShaderStage::Compute, .spirv = fog_inject_spv, .entry_point = "main"};
        fog_inject.push_constant_size = sizeof(FogInjectPushConstants);
        fog_inject_pipeline_ = device_.create_compute_pipeline(fog_inject);

        rhi::ComputePipelineDesc fog_integrate{};
        const auto fog_integrate_spv = read_binary_file(directory / "fog_integrate.comp.slang.spv");
        fog_integrate.compute_shader = {
            .stage = rhi::ShaderStage::Compute, .spirv = fog_integrate_spv, .entry_point = "main"};
        fog_integrate.push_constant_size = sizeof(FogIntegratePushConstants);
        fog_integrate_pipeline_ = device_.create_compute_pipeline(fog_integrate);
    }

    // The post pass (ADR-0034 section 2): a full-screen triangle over the caller's output, with no
    // vertex input, no depth attachment and no auxiliary attachment.
    {
        const auto post_vert =
            read_binary_file(directory / "environment_background.vert.slang.spv");
        const auto post_frag = read_binary_file(directory / "post_process.frag.slang.spv");
        rhi::GraphicsPipelineDesc post{};
        post.vertex_shader = {
            .stage = rhi::ShaderStage::Vertex, .spirv = post_vert, .entry_point = "main"};
        post.fragment_shader = {
            .stage = rhi::ShaderStage::Fragment, .spirv = post_frag, .entry_point = "main"};
        post.topology = rhi::PrimitiveTopology::TriangleList;
        post.polygon_mode = rhi::PolygonMode::Fill;
        post.cull_mode = rhi::CullMode::None;
        post.depth_test_enable = false;
        post.depth_write_enable = false;
        post.color_attachment_format = desc.color_format;
        post_pipeline_ = device_.create_graphics_pipeline(post);
    }

    // Depth-only shadow caster pipeline: position stream 0 + the model matrix columns of stream 2.
    rhi::GraphicsPipelineDesc shadow{};
    shadow.vertex_shader = {
        .stage = rhi::ShaderStage::Vertex, .spirv = shadow_vert_spv, .entry_point = "main"};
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
    shadow_pipeline_ = device_.create_graphics_pipeline(shadow);

    // The terrain pipelines (0037:T002): stream 0 is the 16 B position + morph height stream, the
    // attribute and instance streams are the meshes'. The lit ones shade with the layered terrain
    // fragment stage (0037:T002a), which reads the terrain record at set 0 binding 17.
    const std::filesystem::path terrain_reflection =
        directory / (terrain_frag_permutation(false, true, desc.entity_id_output) + ".json");
    validate_descriptor_binding(terrain_reflection, "terrain", rhi::kTerrainParamsDescriptorSet,
                                rhi::kTerrainParamsDescriptorBinding);
    validate_descriptor_binding(terrain_reflection, "textures", rhi::kBindlessDescriptorSet,
                                rhi::kBindlessDescriptorBinding);
    validate_descriptor_binding(terrain_reflection, "lights", rhi::kLightBufferDescriptorSet,
                                rhi::kLightBufferDescriptorBinding);
    validate_descriptor_binding(terrain_reflection, "shadowMap", rhi::kShadowMapArrayDescriptorSet,
                                rhi::kShadowMapArrayDescriptorBinding);
    validate_descriptor_binding(terrain_reflection, "environmentParams",
                                rhi::kEnvironmentParamsDescriptorSet,
                                rhi::kEnvironmentParamsDescriptorBinding);
    const auto terrain_vert_spv =
        read_binary_file(directory / "terrain.vert.slang.SHADOW_DEPTH=0.spv");
    const auto terrain_shadow_spv =
        read_binary_file(directory / "terrain.vert.slang.SHADOW_DEPTH=1.spv");
    rhi::GraphicsPipelineDesc terrain = base;
    terrain.vertex_shader = {
        .stage = rhi::ShaderStage::Vertex, .spirv = terrain_vert_spv, .entry_point = "main"};
    terrain.vertex_input.bindings[0].stride = kTerrainVertexStride;
    terrain.vertex_input.attributes[0] = attribute(0, 0, rhi::Format::R32G32B32A32_SFLOAT, 0);
    // The terrain fragment stage builds its own frames: no tangent (location 10, the last one).
    terrain.vertex_input.attributes.pop_back();
    terrain.front_face = rhi::FrontFace::CounterClockwise;
    for (const ModeSpec& mode : kModes) {
        const auto frag_spv = read_binary_file(
            directory /
            (terrain_frag_permutation(mode.heatmap, mode.shadows, desc.entity_id_output) + ".spv"));
        rhi::GraphicsPipelineDesc pipeline = terrain;
        pipeline.fragment_shader = {
            .stage = rhi::ShaderStage::Fragment, .spirv = frag_spv, .entry_point = "main"};
        terrain_lit_pipelines_[mode.mode] = device_.create_graphics_pipeline(pipeline);
    }
    rhi::GraphicsPipelineDesc terrain_shadow = shadow;
    terrain_shadow.vertex_shader = {
        .stage = rhi::ShaderStage::Vertex, .spirv = terrain_shadow_spv, .entry_point = "main"};
    terrain_shadow.vertex_input.bindings[0].stride = kTerrainVertexStride;
    terrain_shadow.vertex_input.attributes[0] =
        attribute(0, 0, rhi::Format::R32G32B32A32_SFLOAT, 0);
    terrain_shadow.vertex_input.attributes.push_back(
        attribute(9, 2, rhi::Format::R32G32_UINT, offsetof(InstanceData, flags)));
    terrain_shadow_pipeline_ = device_.create_graphics_pipeline(terrain_shadow);

    create_instance_buffers(desc.instance_capacity == 0 ? 1U : desc.instance_capacity);
}

void SceneRenderer::create_instance_buffers(std::uint32_t capacity) {
    std::array<rhi::BufferHandle, kInstanceSlots> created{};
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
    instance_buffers_ = created;
    instance_capacity_ = capacity;
    stats_.instance_capacity = capacity;
}

void SceneRenderer::destroy_resources() noexcept {
    // Device::destroy_* defer past in-flight frames; invalid handles are skipped.
    for (auto& per_winding : lit_pipelines_) {
        for (auto& pipeline : per_winding) {
            if (pipeline.valid()) {
                device_.destroy_pipeline(pipeline);
                pipeline = {};
            }
        }
    }
    for (rhi::PipelineHandle* pipeline :
         {&shadow_pipeline_, &terrain_shadow_pipeline_, &terrain_lit_pipelines_[0],
          &terrain_lit_pipelines_[1], &terrain_lit_pipelines_[2]}) {
        if (pipeline->valid()) {
            device_.destroy_pipeline(*pipeline);
            *pipeline = {};
        }
    }
    if (culling_pipeline_.valid()) {
        device_.destroy_pipeline(culling_pipeline_);
        culling_pipeline_ = {};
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
    // The sky environment: unbind its diffuse source first, then release the map, the builder
    // (its pipelines and lookup, deferred by the device) and the buffer.
    if (sky_diffuse_bound_) {
        device_.bind_environment_diffuse({}, 0);
        sky_diffuse_bound_ = false;
    }
    sky_map_.reset();
    sky_builder_.reset();
    if (sky_diffuse_buffer_.valid()) {
        device_.destroy_buffer(sky_diffuse_buffer_);
        sky_diffuse_buffer_ = {};
    }
    // Destroying a bound lookup restores its placeholder (Device::bind_atmosphere); the record this
    // renderer made active is zeroed too, so no later frame reads "has atmosphere" without lookups.
    if (atmosphere_record_active_) {
        const lighting::AtmosphereParams none{};
        try {
            device_.update_atmosphere(&none, sizeof(none));
        } catch (const std::exception& error) {
            AURORE_LOG_ERROR("SceneRenderer", "Atmosphere record not cleared: {}", error.what());
        }
        atmosphere_record_active_ = false;
    }
    // The fog likewise (0036:T002): its record is zeroed so no later frame reads "has fog".
    if (fog_record_active_) {
        const lighting::FogParams none{};
        try {
            device_.update_fog(&none, sizeof(none));
        } catch (const std::exception& error) {
            AURORE_LOG_ERROR("SceneRenderer", "Fog record not cleared: {}", error.what());
        }
        fog_record_active_ = false;
    }
    for (rhi::ImageHandle* image :
         {&transmittance_image_, &multi_scattering_image_, &sky_view_image_,
          &aerial_perspective_image_, &fog_injected_images_[0], &fog_injected_images_[1],
          &fog_integrated_image_}) {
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

rhi::PipelineHandle SceneRenderer::lit_pipeline(WindingVariant variant) const noexcept {
    const std::size_t mode =
        heatmap_ ? kModeHeatmap : (shadows_active_ ? kModeShadows : kModeNoShadows);
    return lit_pipelines_[static_cast<std::size_t>(variant)][mode];
}

void SceneRenderer::begin_frame(const FrameInput& input) {
    camera_ = input.camera;
    render_width_ = input.render_width;
    render_height_ = input.render_height;
    heatmap_ = input.debug_heatmap;
    scene_recorded_ = false;
    select_targets(render_width_, render_height_);

    light_set_ = prepare_lights(input.lights);
    cluster_range_ = cluster_range(camera_, light_set_.lights);
    background_fog_distance_ = background_fog_distance(camera_, input.background_fog_distance);

    // The sky is device-global like the environment, so a preview frame leaves it alone. With one,
    // the sun light reaching the scene is attenuated by the atmosphere before it is uploaded
    // (ADR-0033 section 5), and the record carries the frame's sun and camera.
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

    // A preview frame leaves the device-global light and cascade state to the scene's renderer.
    if (input.upload_lights) {
        device_.update_lights(light_set_.lights.data(),
                              static_cast<std::uint32_t>(light_set_.lights.size()));
    }

    shadows_active_ = input.upload_lights && input.shadows_enabled && light_set_.has_sun;
    if (shadows_active_) {
        const lighting::LightData& sun = light_set_.lights[0];
        const core::Vec3 direction{sun.position_or_direction[0], sun.position_or_direction[1],
                                   sun.position_or_direction[2]};
        cascades_ = fit_shadow_cascades(camera_, direction, input.shadow_distance);
        device_.update_shadow_cascades(cascades_.data(), shadows::kCascadeCount);
    }

    // A preview frame leaves the device-global environment to the scene's renderer too. Binding
    // and uploading are queued like the lights, and a repeated binding does not drain the GPU.
    stats_.environment_active = false;
    if (input.upload_environment) {
        // With a sky the sky's environment replaces the image one, and until it is built the frame
        // has the constant ambient term; its diffuse coefficients come from the GPU buffer.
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
        if (sky_lit != sky_diffuse_bound_) {
            device_.bind_environment_diffuse(sky_lit ? sky_diffuse_buffer_ : rhi::BufferHandle{},
                                             0);
            sky_diffuse_bound_ = sky_lit;
        }
        stats_.sky_environment_active = sky_lit;
        EnvironmentRecord environment = prepare_environment(environment_frame);
        // The exposure rides on the environment record with or without an environment.
        environment.params.ev100_offset =
            std::isfinite(input.ev100)
                ? std::clamp(input.ev100, core::kMinEv100, core::kMaxEv100) - core::kDefaultEv100
                : 0.0F;
        device_.bind_environment(environment.cube, environment.brdf_lookup);
        device_.update_environment(&environment.params, sizeof(environment.params));
        stats_.environment_active = environment.active;
        // With a sky the sky is the background (ADR-0033 section 1), never the environment's.
        sky_background_ = sky.has_value() && input.sky_background;
        const bool wanted =
            sky.has_value() ? sky_background_ : environment.active && environment.background;
        background_active_ = wanted && background_pipeline_.valid() && !input.debug_heatmap;
        sky_background_ = sky_background_ && background_active_;
    } else {
        background_active_ = false;
        sky_background_ = false;
        stats_.sky_environment_active = false;
    }
    stats_.background_active = background_active_;

    stats_.atmosphere_active = false;
    stats_.aerial_perspective_active = false;
    sky_view_recorded_ = false; // set by this frame's record_sky_view
    if (input.upload_environment) {
        bind_atmosphere_frame(sky.has_value() ? &*sky : nullptr);
    }
    stats_.atmosphere_rebuild = stats_.atmosphere_active && atmosphere_rebuild_;

    stats_.fog_active = false;
    stats_.fog_volume_bound = false;
    stats_.fog_volume_recorded = false;
    stats_.fog_history_used = false;
    stats_.fog_jitter = 0.0F;
    if (input.upload_environment) {
        bind_fog_frame(input);
    }

    plan_ = plan_draws(input.draws);

    // The terrain's chunks follow the draws in the instance stream (0037:T002).
    terrain_chunks_.clear();
    terrain_plan_ = {};
    if (input.terrain != nullptr && is_drawable(*input.terrain)) {
        const TerrainInput& terrain = *input.terrain;
        terrain_chunks_.assign(terrain.chunks.begin(), terrain.chunks.end());
        terrain_index_buffers_ = terrain.index_buffers;
        terrain_index_counts_ = terrain.index_counts;
        // The terrain's layered material (0037:T002a): its record, read by the terrain fragment
        // stage at set 0 binding 17, is uploaded every frame the terrain is drawn.
        const TerrainParams params = make_terrain_params(terrain.material);
        device_.update_terrain(&params, sizeof(params));
        TerrainInput copied = terrain;
        copied.chunks = terrain_chunks_;
        copied.casts_shadow = terrain.casts_shadow && shadows_active_;
        terrain_plan_ = plan_terrain(copied, camera_, cascades_,
                                     static_cast<std::uint32_t>(plan_.instances.size()));
        plan_.instances.insert(plan_.instances.end(), terrain_plan_.instances.begin(),
                               terrain_plan_.instances.end());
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
    instances_uploaded_ = false;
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

void SceneRenderer::bind_fog_frame(const FrameInput& input) {
    const lighting::FogSettings* settings = input.fog;
    const bool usable = settings != nullptr && fog_inject_pipeline_.valid() &&
                        fog_integrate_pipeline_.valid() &&
                        lighting::fog_settings_error(*settings) == nullptr;
    if (!usable) {
        // No fog: the placeholder and a zeroed record (flags 0). The volumes are kept for a later
        // frame of the same size.
        const lighting::FogParams none{};
        device_.bind_fog({});
        device_.update_fog(&none, sizeof(none));
        fog_record_active_ = false;
        fog_history_key_.reset(); // a frame without fog breaks the history
        return;
    }
    // The record is uploaded even without a volume (a zero render size or a failed creation): the
    // post pass then applies the analytic fog along the whole ray.
    const lighting::FogParams params = lighting::make_fog_params(*settings);
    const std::uint32_t width = groups_of(render_width_, lighting::kFogVolumeTileSize);
    const std::uint32_t height = groups_of(render_height_, lighting::kFogVolumeTileSize);
    const bool volumes = width > 0 && height > 0 && ensure_fog_volumes(width, height);
    // The integrated volume is bound only once a frame has written it: a new one keeps the
    // placeholder this frame, which record_fog writes and the next frame samples.
    const bool bound = volumes && fog_integrated_state_ == rhi::ResourceState::ShaderReadOnly;
    device_.bind_fog(bound ? fog_integrated_image_ : rhi::ImageHandle{});
    device_.update_fog(&params, sizeof(params));
    fog_record_active_ = true;
    stats_.fog_active = true;
    stats_.fog_volume_bound = bound;

    // The temporal part (ADR-0034 section 5): this frame's jitter and noise drift, and whether the
    // previous fog frame's injected volume may be blended in (lighting::fog_history_usable; the
    // volume the last fog frame wrote must also be resting in its read state).
    stats_.fog_jitter = lighting::fog_frame_jitter(fog_frame_index_);
    fog_noise_offset_ = lighting::fog_noise_offset(
        params, std::isfinite(input.time_seconds) ? input.time_seconds : 0.0);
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

void SceneRenderer::bind_atmosphere_frame(const lighting::AtmosphereParams* sky) {
    if (sky == nullptr) {
        // No sky: the placeholders and a zeroed record (flags 0). The lookups are kept, still
        // holding `lookup_params_`, for a later frame with the same medium.
        const lighting::AtmosphereParams none{};
        device_.bind_atmosphere({});
        device_.update_atmosphere(&none, sizeof(none));
        atmosphere_record_active_ = false;
        return;
    }
    lighting::AtmosphereParams params = *sky;
    frame_sky_params_ = params;
    if (!lookups_built_ || !lighting::same_atmosphere_medium(params, lookup_params_)) {
        lookup_params_ = params;
        lookups_built_ = true;
        atmosphere_rebuild_ = true;
    }
    // The volume is bound, and the lit shader told to apply it, only once a frame has written it:
    // before that its binding keeps the placeholder, so nothing samples an undefined image.
    const bool aerial_perspective = aerial_perspective_state_ == rhi::ResourceState::ShaderReadOnly;
    if (aerial_perspective) {
        params.flags |= lighting::kAtmosphereFlagAerialPerspective;
    }
    device_.bind_atmosphere({.transmittance = transmittance_image_,
                             .multi_scattering = multi_scattering_image_,
                             .sky_view = sky_view_image_,
                             .aerial_perspective = aerial_perspective ? aerial_perspective_image_
                                                                      : rhi::ImageHandle{}});
    device_.update_atmosphere(&params, sizeof(params));
    atmosphere_record_active_ = true;
    stats_.atmosphere_active = true;
    stats_.aerial_perspective_active = aerial_perspective;
}

void SceneRenderer::record_atmosphere_lookups(rhi::CommandList& cmd) {
    if (!stats_.atmosphere_active || !atmosphere_rebuild_) {
        return;
    }
    // Nothing is recorded when a bind is refused (it throws before recording); the error is
    // logged and the frame goes on with the lookups as they were.
    atmosphere_rebuild_ = false;
    try {
        cmd.bind_pipeline(transmittance_pipeline_);
        cmd.bind_compute_resources(transmittance_pipeline_,
                                   {.storage = {.image = transmittance_image_}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Atmosphere transmittance pass not recorded: {}",
                         error.what());
        lookups_built_ = false; // retried by the next frame with a sky
        return;
    }
    cmd.transition_image(transmittance_image_, kSingleSubresource, lookup_state_,
                         rhi::ResourceState::ComputeWrite);
    const TransmittancePushConstants transmittance_push{
        .width = lighting::kAtmosphereTransmittanceWidth,
        .height = lighting::kAtmosphereTransmittanceHeight,
        .steps = lighting::kAtmosphereTransmittanceSteps,
        ._pad = 0};
    cmd.push_constants(transmittance_pipeline_, &transmittance_push, sizeof(transmittance_push));
    cmd.dispatch(atmosphere_groups(lighting::kAtmosphereTransmittanceWidth),
                 atmosphere_groups(lighting::kAtmosphereTransmittanceHeight), 1);
    cmd.transition_image(transmittance_image_, kSingleSubresource, rhi::ResourceState::ComputeWrite,
                         rhi::ResourceState::ComputeShaderReadOnly);

    bool multi_scattering_bound = true;
    try {
        cmd.bind_pipeline(multi_scattering_pipeline_);
        cmd.bind_compute_resources(multi_scattering_pipeline_,
                                   {.sampled_array = {.image = transmittance_image_},
                                    .storage = {.image = multi_scattering_image_}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Atmosphere multiple-scattering pass not recorded: {}",
                         error.what());
        multi_scattering_bound = false;
    }
    if (multi_scattering_bound) {
        cmd.transition_image(multi_scattering_image_, kSingleSubresource, lookup_state_,
                             rhi::ResourceState::ComputeWrite);
        const MultiScatteringPushConstants multi_push{
            .size = lighting::kAtmosphereMultiScatteringSize,
            .directions = lighting::kAtmosphereMultiScatteringDirections,
            .steps = lighting::kAtmosphereMultiScatteringSteps,
            ._pad0 = 0,
            .transmittance_width = static_cast<float>(lighting::kAtmosphereTransmittanceWidth),
            .transmittance_height = static_cast<float>(lighting::kAtmosphereTransmittanceHeight),
            ._pad1 = {0.0F, 0.0F}};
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
    try {
        cmd.bind_pipeline(sky_view_pipeline_);
        cmd.bind_compute_resources(sky_view_pipeline_, {.storage = {.image = sky_view_image_}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Atmosphere sky-view pass not recorded: {}",
                         error.what());
        return; // the previous sky view (if any) stays in ShaderReadOnly
    }
    // The lookups are read at set 0 by this compute pass, then by fragment shaders again.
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
        ._pad0 = 0,
        .transmittance_width = static_cast<float>(lighting::kAtmosphereTransmittanceWidth),
        .transmittance_height = static_cast<float>(lighting::kAtmosphereTransmittanceHeight),
        .multi_scattering_size = static_cast<float>(lighting::kAtmosphereMultiScatteringSize),
        ._pad1 = 0.0F};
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
            sky_diffuse_buffer_ = device_.create_buffer({.size = rhi::kEnvironmentDiffuseShSize,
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
    try {
        cmd.bind_pipeline(aerial_perspective_pipeline_);
        cmd.bind_compute_resources(aerial_perspective_pipeline_,
                                   {.storage_volume = {.image = aerial_perspective_image_}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Atmosphere aerial-perspective pass not recorded: {}",
                         error.what());
        return; // the volume (if ever written) stays in ShaderReadOnly as it was
    }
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

void SceneRenderer::ensure_instances_uploaded() {
    if (instances_uploaded_) {
        return;
    }
    if (plan_.instances.size() > instance_capacity_) {
        std::uint32_t capacity = instance_capacity_;
        while (capacity < plan_.instances.size()) {
            capacity *= 2;
        }
        create_instance_buffers(capacity);
    }
    const std::size_t slot = static_cast<std::size_t>(uploaded_frames_++ % kInstanceSlots);
    current_instance_buffer_ = instance_buffers_[slot];
    if (!plan_.instances.empty()) {
        device_.upload_buffer_data(current_instance_buffer_, 0, plan_.instances.data(),
                                   plan_.instances.size() * sizeof(InstanceData));
    }
    instances_uploaded_ = true;
}

void SceneRenderer::record_shadow_cascade(rhi::CommandList& cmd, std::uint32_t cascade_index) {
    ensure_instances_uploaded();
    if (!shadows_active_ || cascade_index >= shadows::kCascadeCount) {
        return;
    }
    cmd.begin_shadow_rendering(device_.shadow_map_image(), cascade_index,
                               shadows::kShadowMapResolution, 1.0F);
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
    for (std::size_t i = 0; i < plan_.draws.size(); ++i) {
        const Draw& record = plan_.draws[i];
        if (!record.casts_shadow) {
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
    draw_terrain_shadow(cmd, cascade_index);
    cmd.end_rendering();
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

void SceneRenderer::record_light_culling(rhi::CommandList& cmd) {
    if (!light_culling_) {
        return;
    }
    cmd.bind_pipeline(culling_pipeline_);
    // The cluster buffers are device-global: the previous frame's fragment shaders may still be
    // reading them, so order this frame's compute writes after those reads.
    cmd.memory_barrier(rhi::ResourceState::ShaderReadOnly, rhi::ResourceState::ComputeWrite);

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
    const bool use_history = stats_.fog_history_used;
    rhi::ComputeJobDesc inject_resources{.storage_volume = {.image = target}};
    if (use_history) {
        inject_resources.sampled_volume = {.image = fog_injected_images_[history_index]};
    }
    try {
        cmd.bind_pipeline(fog_inject_pipeline_);
        cmd.bind_compute_resources(fog_inject_pipeline_, inject_resources);
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Fog injection pass not recorded: {}", error.what());
        return;
    }
    // The shadow map is sampled by the injection (one comparison per froxel). Without active
    // shadows it is still moved, from whatever this renderer last left it in (its content is not
    // read: the push constants say so), so the descriptor's layout always matches.
    const rhi::ImageHandle shadow_map = device_.shadow_map_image();
    cmd.transition_image(shadow_map, shadow_map_state_, rhi::ResourceState::ComputeShaderReadOnly);
    cmd.transition_image(target, kSingleSubresource, fog_injected_states_[target_index],
                         rhi::ResourceState::ComputeWrite);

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
    cmd.transition_image(shadow_map, rhi::ResourceState::ComputeShaderReadOnly,
                         rhi::ResourceState::ShaderReadOnly);
    shadow_map_state_ = rhi::ResourceState::ShaderReadOnly;
    // This frame is the next one's history.
    fog_history_index_ = target_index;
    fog_history_key_ = fog_frame_key_;
    fog_history_rays_ = rays;
    ++fog_frame_index_;

    try {
        cmd.bind_pipeline(fog_integrate_pipeline_);
        cmd.bind_compute_resources(fog_integrate_pipeline_,
                                   {.sampled_volume = {.image = target},
                                    .storage_volume = {.image = fog_integrated_image_}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Fog integration pass not recorded: {}", error.what());
        return;
    }
    cmd.transition_image(fog_integrated_image_, kSingleSubresource, fog_integrated_state_,
                         rhi::ResourceState::ComputeWrite);
    const FogIntegratePushConstants integrate{
        .width = fog_volume_width_, .height = fog_volume_height_, ._pad = {}};
    cmd.push_constants(fog_integrate_pipeline_, &integrate, sizeof(integrate));
    cmd.dispatch(groups_of(fog_volume_width_, kFogIntegrateGroupEdge),
                 groups_of(fog_volume_height_, kFogIntegrateGroupEdge), 1);
    cmd.transition_image(fog_integrated_image_, kSingleSubresource,
                         rhi::ResourceState::ComputeWrite, rhi::ResourceState::ShaderReadOnly);
    fog_integrated_state_ = rhi::ResourceState::ShaderReadOnly;
    stats_.fog_volume_recorded = true;
}

void SceneRenderer::record_prepasses(rhi::CommandList& cmd) {
    ensure_instances_uploaded();
    record_atmosphere_lookups(cmd);
    record_sky_view(cmd);
    record_aerial_perspective(cmd);
    if (shadows_active_) {
        const rhi::ImageHandle shadow_map = device_.shadow_map_image();
        cmd.transition_image(shadow_map, shadow_map_state_,
                             rhi::ResourceState::DepthAttachmentWrite);
        for (std::uint32_t cascade = 0; cascade < shadows::kCascadeCount; ++cascade) {
            record_shadow_cascade(cmd, cascade);
        }
        cmd.transition_image(shadow_map, rhi::ResourceState::DepthAttachmentWrite,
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
    // The volume is sampled only when it was bound at begin_frame and this frame rewrote it.
    push.fog_flags = stats_.fog_volume_bound && stats_.fog_volume_recorded ? kPostFogVolume : 0U;
    push.far_plane = background_fog_distance_; // the background's fog distance (ADR-0036)
    cmd.bind_pipeline(post_pipeline_);
    cmd.bind_pass_inputs(post_pipeline_, rhi::PassInputs{.color = frame.hdr, .depth = frame.depth});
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
    cmd.bind_pipeline(pipeline);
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
    ensure_instances_uploaded();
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
        cmd.push_constants(background_pipeline_, &background_push, sizeof(background_push));
        cmd.draw(3);
    }
    // The terrain first: a large occluder in front of most meshes.
    draw_terrain(cmd);
    if (plan_.draws.empty()) {
        return;
    }

    LitPushConstants push =
        lit_push_constants(camera_, cluster_range_, render_width_, render_height_);

    const std::uint64_t zero_offsets[3] = {0, 0, 0};
    rhi::BufferHandle bound_position{};
    rhi::BufferHandle bound_attribute{};
    rhi::BufferHandle bound_index{};

    const std::array<WindingVariant, 2> variants = {WindingVariant::CounterClockwise,
                                                    WindingVariant::Clockwise};
    for (const WindingVariant variant : variants) {
        const bool clockwise = variant == WindingVariant::Clockwise;
        const std::size_t begin = clockwise ? plan_.clockwise_begin : 0;
        const std::size_t end = clockwise ? plan_.draws.size() : plan_.clockwise_begin;
        if (begin >= end) {
            continue;
        }
        const rhi::PipelineHandle pipeline = lit_pipeline(variant);
        cmd.bind_pipeline(pipeline);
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
