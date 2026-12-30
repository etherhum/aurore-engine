#pragma once

// Pure, device-free parts of the scene renderer (ADR-0020 sections 1-3, 0021:T001a):
// the draw/instance data model and the CPU decisions that must be testable as behavior
// (instance layout, winding variant per draw, light-array construction, cascade fitting).

#include <aurore/core/camera.hpp>
#include <aurore/core/light_units.hpp>
#include <aurore/core/math.hpp>
#include <aurore/gpu_layouts/shadows.hpp>
#include <aurore/gpu_layouts/terrain.hpp>
#include <aurore/gpu_layouts/vegetation.hpp>
#include <aurore/lighting/atmosphere.hpp>
#include <aurore/lighting/environment.hpp>
#include <aurore/lighting/light_data.hpp>
#include <aurore/lighting/night_sky.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/handles.hpp>
#include <aurore/scene_renderer/quality.hpp>
#include <aurore/shadows/cascade_data.hpp>
#include <aurore/shadows/cascade_math.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <optional>
#include <span>
#include <vector>

namespace aurore::scene_renderer {

// Instance flag bits (InstanceData::flags). Bit 0 = unlit: the fragment shader outputs the
// albedo directly (the editor's unlit view); the unlit path is a flag, not a second pipeline.
// Bit 1 = preview rig (ADR-0022 section 2, 0023:T003): the fragment shader lights the instance
// with three fixed camera-relative directional lights and a raised ambient term and reads no
// light, cluster or shadow data, so a preview never depends on the scene's lighting. The same BRDF
// and material table are used; the unlit flag wins.
inline constexpr std::uint32_t kInstanceFlagUnlit = 1U;
inline constexpr std::uint32_t kInstanceFlagPreviewRig = 2U;

// Entity id written to the id target for draws that are not entities (and the null id).
inline constexpr std::uint32_t kNoEntity = 0xFFFFFFFFU;

// Value of Draw::bindless_texture_index meaning "none". Only valid when the draw's material has
// its own base-colour texture: the fragment shader samples the push-constant texture whenever the
// material has none, so every other draw must carry a real texture (the editor's white texture).
inline constexpr std::uint32_t kNoTexture = 0xFFFFFFFFU;

// Per-instance vertex stream element (ADR-0020 section 3), 96 bytes, binding 2 / locations 3-9
// of the lit pipelines. The model matrix is column-major (glm::mat4 memory order).
struct InstanceData {
    float model[16];
    float color[4];
    std::uint32_t entity_index;
    std::uint32_t entity_generation;
    std::uint32_t flags;
    std::uint32_t reserved;
};

static_assert(sizeof(InstanceData) == 96, "the instance stride is part of ADR-0020");
static_assert(sizeof(InstanceData) == gpu_layouts::kInstanceDataSize);
static_assert(offsetof(InstanceData, model) == 0);
static_assert(offsetof(InstanceData, color) == 64);
static_assert(offsetof(InstanceData, entity_index) == 80);
static_assert(offsetof(InstanceData, entity_generation) == 84);
static_assert(offsetof(InstanceData, flags) == 88);
static_assert(offsetof(InstanceData, reserved) == 92);

// Layout of vertex stream 1 (ADR-0021 section 5): one assets::MeshAttributeVertex per vertex. This
// module does not depend on `assets`, so tests/test_scene_renderer.cpp pins these constants
// against sizeof/offsetof of that struct.
inline constexpr std::uint32_t kAttributeStride = 36;
inline constexpr std::uint32_t kAttributeUvOffset = 12;
inline constexpr std::uint32_t kAttributeTangentOffset = 20;

// The axis-aligned box around a draw's vertices, in the mesh's own space. Not `valid` (the
// default): unknown, so the draw is never culled.
struct DrawBounds {
    core::Vec3 min{0.0F};
    core::Vec3 max{0.0F};
    bool valid = false;
};

inline constexpr std::uint32_t kNotSkinned = 0xFFFFFFFFU;

// One mesh range to draw. Buffer handles are non-owning; the renderer copies what it needs in
// SceneRenderer::begin_frame() and never retains the caller's list.
struct Draw {
    rhi::BufferHandle position_buffer{}; // 12 B per vertex, stream 0
    rhi::BufferHandle
        attribute_buffer{};           // 36 B per vertex (normal[3], uv[2], tangent[4]), stream 1
    rhi::BufferHandle index_buffer{}; // uint32 indices
    std::uint32_t first_index = 0;
    std::uint32_t index_count = 0;
    DrawBounds bounds{};
    core::Mat4 model{1.0F};
    std::array<float, 4> color{1.0F, 1.0F, 1.0F, 1.0F};
    std::uint32_t entity_index = kNoEntity;
    std::uint32_t entity_generation = kNoEntity;
    std::uint32_t flags = 0;
    bool casts_shadow = true;
    // Index into FrameInput::materials (materials::MaterialInstance::material_index()) and the
    // bindless texture used when the material has none; both are pushed per draw. The shader
    // samples the texture unconditionally, so a draw must name a valid bindless texture (a
    // 1x1 white one for untextured meshes) unless its material carries its own.
    std::uint32_t material_index = 0;
    std::uint32_t bindless_texture_index = kNoTexture;
    // The material's render state (ADR-0037 section 2, 0038:T001), mirroring its MaterialParams
    // flags: an alpha-masked material is drawn by the alpha-tested lit and shadow pipelines, a
    // double-sided one by pipelines without back-face culling. Both false is the opaque default.
    bool alpha_masked = false;
    bool double_sided = false;
    // Index into FrameInput::skinned of the mesh that moves its vertices.
    std::uint32_t skinned = kNotSkinned;
};

// Winding variant a draw needs. A mirrored model (negative determinant of its 3x3 part)
// reverses triangle winding, so the pipeline's front face must flip (glTF 2.0 rule).
enum class WindingVariant : std::uint8_t {
    CounterClockwise = 0,
    Clockwise = 1,
};

[[nodiscard]] bool mirrors_winding(const core::Mat4& model) noexcept;
[[nodiscard]] WindingVariant winding_variant(const core::Mat4& model) noexcept;

// The lit pipeline a draw needs (0038:T001): its winding (front face), whether it is drawn without
// back-face culling (double-sided) and whether it is alpha-tested. The index is
// winding * 4 + double_sided * 2 + alpha_masked, so the counter-clockwise variants 0-3 precede the
// clockwise ones 4-7 and opaque single-sided draws keep variants 0 and 4.
inline constexpr std::size_t kLitVariantCount = 8;
[[nodiscard]] std::size_t lit_variant(const Draw& draw) noexcept;
[[nodiscard]] constexpr WindingVariant lit_variant_winding(std::size_t variant) noexcept {
    return (variant & 4U) != 0U ? WindingVariant::Clockwise : WindingVariant::CounterClockwise;
}
[[nodiscard]] constexpr bool lit_variant_double_sided(std::size_t variant) noexcept {
    return (variant & 2U) != 0U;
}
[[nodiscard]] constexpr bool lit_variant_alpha_masked(std::size_t variant) noexcept {
    return (variant & 1U) != 0U;
}

// The instance-stream element for `draw` (model, color, entity id, flags).
[[nodiscard]] InstanceData make_instance(const Draw& draw) noexcept;

// Stable order of draw indices: counter-clockwise draws first, then clockwise ones, each group
// in input order. `clockwise_begin` is the first position of the clockwise group.
struct DrawOrder {
    std::vector<std::uint32_t> order;
    std::size_t clockwise_begin = 0;
};
[[nodiscard]] DrawOrder group_draws_by_winding(std::span<const Draw> draws);

// What the renderer submits for a frame: the drawable draws grouped by lit variant (stable inside
// each group, so by winding first) and the instance-stream element of each, so instances[i]
// belongs to draws[i] and is selected with first_instance = i. Variant v's draws are
// [variant_begin[v], variant_begin[v + 1]). A draw is drawable when it has position, attribute and
// index buffers and at least one index (meshes without an attribute stream are not drawn,
// ADR-0020 section 3); the others are counted in `skipped`.
struct DrawPlan {
    std::vector<Draw> draws;
    std::vector<InstanceData> instances;
    std::size_t clockwise_begin =
        0; // first position of the clockwise group (== draws.size() if none)
    std::array<std::size_t, kLitVariantCount + 1> variant_begin{};
    std::uint32_t skipped = 0;
};
[[nodiscard]] bool is_drawable(const Draw& draw) noexcept;
[[nodiscard]] DrawPlan plan_draws(std::span<const Draw> input);

// The light array as the GPU sees it: `lights[0]` is always a directional light (the sun),
// then point lights and spots, at most lighting::kMaxLights entries.
struct LightSet {
    std::vector<lighting::LightData> lights;
    // False: no directional light was supplied and lights[0] is a zero-intensity placeholder
    // (so the shader's unconditional sun read is defined and only ambient light remains).
    bool has_sun = false;
    // Supplied lights the renderer cannot use: directional lights after the sun (the shader
    // has one sun) and point lights and spots beyond the 63 that fit next to it.
    std::uint32_t ignored_directional = 0;
    std::uint32_t ignored_punctual = 0;
    // For each of `lights`, its index in the caller's; kNoSource for the placeholder.
    std::vector<std::uint32_t> sources;
    static constexpr std::uint32_t kNoSource = 0xFFFFFFFFU;
};

// Builds the LightSet from the caller's lights in priority order (the editor passes them in
// entity-index order): the first directional light is the sun, the next point lights and
// spots follow in input order.
[[nodiscard]] LightSet prepare_lights(std::span<const lighting::LightData> input);

// Couples the sun to the sky (ADR-0033 section 5, 0035:T002). Fills the frame rows of `params`:
// the camera (lighting::atmosphere_camera_position of `camera_position`, scene metres), the
// direction toward the sun (minus the sun light's direction) and its top-of-atmosphere illuminance
// (the light's colour times its intensity, lux per channel). The light that reaches the scene is
// then that light attenuated by the atmosphere toward the sun from the camera: lights[0]'s colour
// is multiplied by the returned transmittance (lighting::sun_transmittance_at), so the direct
// light, the sky and the sun disc change together, and a sun below the horizon casts nothing.
// Without a sun (or with a zero-length direction) the record's sun points straight up with zero
// illuminance, the lights are untouched and the result is zero.
//
// With a `night` (ADR-0059 Decision 3) the sky takes the light of the sun and of the moon. The key
// light, which is the first row of the record and lights[0], is the sun until it stands
// lighting::kMoonKeyElevation, and then the moon: the sun's light with the moon's direction and
// strength. Each fades at the horizon, so that neither is seen to come or go. Without a sun there
// is no night either.
[[nodiscard]] core::Vec3
couple_sun_to_atmosphere(LightSet& lights, lighting::AtmosphereParams& params,
                         const core::Vec3& camera_position,
                         const lighting::NightSky* night = nullptr) noexcept;

// Whether a sky environment built from a sky view written with the record `built` still lights a
// frame whose record is `wanted` (ADR-0033 section 4, 0035:T002b): the same medium
// (lighting::same_atmosphere_medium), direction and illuminance of the sun, and of the moon. The
// camera and the per-frame flags are ignored: the environment is rebuilt when the sun or the
// settings change, not when the camera moves.
[[nodiscard]] bool same_sky_lighting(const lighting::AtmosphereParams& built,
                                     const lighting::AtmosphereParams& wanted) noexcept;
// Whether the sky has a clock, which may turn its sun in every frame.
[[nodiscard]] bool has_clock(const lighting::AtmosphereParams& sky) noexcept;
// The same for a sky with a clock (0055:T003), whose sun and moon move all the time: they may have
// turned by kSkyLightTurn. The moon's light, which follows from the two directions, is not
// compared.
inline constexpr float kSkyLightTurn = 0.1F; // degrees; at dusk about 5% of the light of the sky
[[nodiscard]] bool similar_sky_lighting(const lighting::AtmosphereParams& built,
                                        const lighting::AtmosphereParams& wanted) noexcept;
// Whether the hour jumped between the skies of two frames rather than passed: the sun of a sky with
// a clock turned by more than kSunJump. The shortest day turns it by 0.2 degrees in 1/60 s.
inline constexpr float kSunJump = 2.0F; // degrees
[[nodiscard]] bool sun_jumped(const lighting::AtmosphereParams& before,
                              const lighting::AtmosphereParams& now) noexcept;
// The sun's shadow distance (ADR-0036 section 3, 0037:T003d): the cascades cover [near, this]
// rather than the whole view, so a long far plane does not coarsen the near shadows. 200 m is
// Unreal's default dynamic shadow distance. Beyond it surfaces receive no sun shadow; the lit and
// fog shaders fade the shadow out over the last kShadowFadeFraction of it.
inline constexpr float kDefaultShadowDistance = 200.0F;
inline constexpr float kShadowFadeFraction = 0.1F; // lit_common.slang's kShadowFadeFraction
// The end of the shadowed range: min(camera far plane, shadow_distance), at least just past the
// near plane; a non-finite or non-positive shadow_distance counts as kDefaultShadowDistance.
[[nodiscard]] float shadow_range_end(const core::Camera& camera, float shadow_distance) noexcept;

// Splits [near, shadow_range_end] into shadows::kCascadeCount cascades (lambda blend of
// logarithmic and uniform splits) and fits each cascade's light-space view-projection to the sun
// direction (pointing from the light toward the scene). The camera's aspect must already match the
// extent actually rendered. Lambda 0.75 (0.5 before 0037:T003d) keeps the first cascade over
// [0.1, 200] m about as deep (13 m) as it was over the editor's former [0.1, 100] m view (12.8 m).
//
// `quality` scales the distance and sets the cascades' count and size. Fewer cascades cover the
// whole range and the last one's record fills the rest of the array: the shaders read the range's
// end from the last record and take the first cascade that reaches a depth. Whatever the quality, a
// cascade holds the casters as far toward the sun as the default's at the same depths, so a smaller
// one lets no light through.
//
// `holds`, one for each cascade or none, steady the maps under a light that turns from frame to
// frame (shadows::CascadeHold).
inline constexpr float kCascadeSplitLambda = 0.75F;
[[nodiscard]] std::array<shadows::ShadowCascadeData, shadows::kCascadeCount>
fit_shadow_cascades(const core::Camera& camera, const core::Vec3& sun_direction,
                    float shadow_distance = kDefaultShadowDistance,
                    const ShadowQuality& quality = {}, std::span<shadows::CascadeHold> holds = {});

// The main views' projection (ADR-0036 section 1): camera.view() under core::perspective_reverse_z.
// The scene renderer's lit and terrain draws, its mesh culling and its post pass use it; the
// terrain's culling, the cascade fit and the fog's view rays keep camera.view_projection(), which
// has the same x, y and w.
[[nodiscard]] core::Mat4 reverse_z_view_projection(const core::Camera& camera) noexcept;

// How to read its depth buffer: view depth = x / (the value + y).
[[nodiscard]] glm::vec2 reverse_z_depth_terms(const core::Camera& camera) noexcept;

// The depth the scene renderer clears its depth target to: the far plane under reverse-Z.
inline constexpr float kSceneDepthClear = 0.0F;

// The clustered lights' depth range (ADR-0036 section 4): the far end of the logarithmic slices
// the culling pass, the lit shader and the fog injection share, kept off a long far plane so the
// slices do not coarsen. It is the farthest reach of `lights`' point lights and spots from the
// camera (distance plus range), at least kMinClusterRange (the far plane before ADR-0036), and at
// most the camera's far plane. No point light reaches a surface beyond it, so the lit result is
// unchanged; the lit shader and the fog skip the point lights there.
inline constexpr float kMinClusterRange = 100.0F;
[[nodiscard]] float cluster_range(const core::Camera& camera,
                                  std::span<const lighting::LightData> lights) noexcept;

// The distance the post pass fogs the background (no surface) to (ADR-0036 section 4): the
// caller's `requested` distance when it is finite and positive (the editor's orbit view passes the
// 100 m it had as its far plane before), else the camera's far plane (Play's authored camera and
// the samples, as before).
[[nodiscard]] float background_fog_distance(const core::Camera& camera, float requested) noexcept;

// The environment a frame is lit with (ADR-0023 sections 4 and 7, 0024:T003a), flat data: the
// built map, the shared BRDF lookup, and the authored intensity and yaw. A null or empty map, or an
// invalid lookup, means no environment (the constant ambient term).
struct EnvironmentFrame {
    // Not retained past SceneRenderer::begin_frame.
    const lighting::EnvironmentMap* map = nullptr;
    rhi::ImageHandle brdf_lookup{};
    float intensity = core::kRelativeIntensityScale; // cd/m2 per unit (ADR-0033 section 5)
    float yaw_degrees = 0.0F;
    // Draw the environment as the background of the view (ADR-0023 section 7, 0024:T005): only
    // when the renderer was created with SceneRendererDesc::environment_background and the frame
    // has a usable environment.
    bool background = false;
};

// What the frame block holds for an EnvironmentFrame: the two images and the parameter record.
// An unusable frame gives invalid handles and a zeroed record (flags 0, so the shader keeps the
// constant ambient term).
struct EnvironmentRecord {
    bool active = false;
    rhi::ImageHandle cube{};
    std::uint32_t mip_count = 1; // levels of the cube
    rhi::ImageHandle brdf_lookup{};
    lighting::EnvironmentParams params{};
    bool background = false; // EnvironmentFrame::background of a usable environment
};

// The map's parameter record with `intensity` (a negative or non-finite value becomes 0) and the
// cosine and sine of `yaw_degrees` (a non-finite yaw becomes 0) applied.
[[nodiscard]] EnvironmentRecord prepare_environment(const EnvironmentFrame& frame) noexcept;

// The camera ray basis of the environment background (environment_background.frag.slang): the
// ray of the pixel at NDC (x, y), y pointing down as in Vulkan clip space, is
// normalize(forward + x * right_scaled - y * up_scaled). The scaled axes carry tan(fov / 2) and
// the aspect ratio, so the ray of an NDC point projects back to it through the camera's
// view-projection (pinned by a test).
struct BackgroundBasis {
    core::Vec3 forward{0.0F, 0.0F, -1.0F};
    core::Vec3 right_scaled{1.0F, 0.0F, 0.0F};
    core::Vec3 up_scaled{0.0F, 1.0F, 0.0F};
};
[[nodiscard]] BackgroundBasis background_basis(const core::Camera& camera) noexcept;

// ---- Terrain (ADR-0035 sections 1 and 6, 0037:T002) ----
//
// The terrain is drawn by its own pipelines from caller-owned chunk meshes
// (world::build_terrain_chunk uploaded by the caller): per chunk and LOD level one vertex stream of
// 16 B (terrain-local position xyz and the height the vertex takes on the next coarser level) and
// the 36 B attribute stream, with one shared index buffer per level. Each frame the renderer picks
// every chunk's level from the camera distance to its bounds, morphs the vertices continuously
// toward the coarser level over the last part of the level's range (CDLOD, Strugar 2009), and culls
// the chunks per view and per shadow cascade. Chosen ranges keep neighbouring levels crack-free:
// level L covers camera distances below base * 2^L with base kTerrainLodBaseFactor times the
// largest chunk diagonal, a chunk's vertices finish their morph at kTerrainMorphEnd of its range
// and begin it at kTerrainMorphStart (see terrain_lod_base_distance).

// LOD levels per chunk (world::kTerrainLodCount; pinned by a test).
inline constexpr std::uint32_t kTerrainLodLevels = 4;
// Bytes per vertex of a terrain chunk's stream 0: position xyz then the morph height.
inline constexpr std::uint32_t kTerrainVertexStride = 16;
// The part of a level's distance range over which its vertices morph to the next coarser level.
inline constexpr float kTerrainMorphStart = 0.75F;
inline constexpr float kTerrainMorphEnd = 0.98F;
// The level-0 range in chunk-bounds diagonals (terrain_lod_base_distance): 2 is the crack-free
// bound with these morph values, 2.25 leaves a margin for rounding.
inline constexpr float kTerrainLodBaseFactor = 2.25F;

struct TerrainLodMesh {
    rhi::BufferHandle vertex_buffer{};    // kTerrainVertexStride B per vertex, stream 0
    rhi::BufferHandle attribute_buffer{}; // kAttributeStride B per vertex, stream 1
};

// One chunk: its meshes per level and its bounds in terrain-local space, which cover every level.
struct TerrainChunk {
    std::array<TerrainLodMesh, kTerrainLodLevels> lods{};
    core::Vec3 bounds_min{0.0F};
    core::Vec3 bounds_max{0.0F};
};

// ---- Terrain layered materials (ADR-0035 section 2, 0037:T002a) ----
//
// The terrain fragment stage (shaders/terrain.frag.slang) blends up to four layers by the RGBA8
// weight map, the layers' height maps and contrasts, projects layers flagged triplanar along three
// axes on steep slopes and breaks up tiling with a far tiling and a macro variation; it reads the
// TerrainParams record of the scene block (shaders/scene_block.slang).

// Layers of a terrain (world::kTerrainLayerCount; pinned by a test).
inline constexpr std::uint32_t kTerrainMaterialLayers = 4;

// One layer: the bindless indices of its maps (kNoTexture: the map's neutral value, the fallback
// colour for the colour map), its tiling in metres per texture repeat, its height-blend contrast
// ([0, 1]: 0 a linear blend) and whether steep slopes use triplanar projection.
struct TerrainLayerInput {
    std::uint32_t base_color_texture = kNoTexture; // sRGB
    std::uint32_t normal_texture = kNoTexture;     // linear, OpenGL tangent space
    std::uint32_t roughness_texture = kNoTexture;  // linear, perceptual roughness in G
    std::uint32_t height_texture = kNoTexture;     // linear, height in R
    float tiling_meters = 4.0F;
    float blend_contrast = 0.5F;
    bool triplanar = false;
};

// The terrain's material for one frame: its layers and its weight map (an RGBA8 linear bindless
// texture of `sample_count` x `sample_count` texels, one per height sample; kNoTexture shades
// layer 0 alone).
struct TerrainMaterial {
    std::array<TerrainLayerInput, kTerrainMaterialLayers> layers{};
    std::uint32_t weight_texture = kNoTexture;
    std::uint32_t sample_count = 0;
};

// The shading constants of every terrain (working values, ADR-0035 section 2; not measured):
// the colour and perceptual roughness of a layer without maps (dirt, grass, rock, spare; linear),
// the macro variation's feature size and strength, the far tiling's scale and the camera
// distances over which it takes over, the geometric normal's y range over which a triplanar layer
// turns from the top-down projection to triplanar (about 35 to 50 degrees of slope) and the weight
// range of the height-blend transitions.
inline constexpr std::array<std::array<float, 4>, kTerrainMaterialLayers> kTerrainFallbackColors{{
    {0.28F, 0.20F, 0.13F, 0.9F},
    {0.16F, 0.27F, 0.07F, 0.85F},
    {0.36F, 0.35F, 0.33F, 0.8F},
    {0.5F, 0.5F, 0.5F, 0.9F},
}};
inline constexpr float kTerrainMacroScale = 48.0F;
inline constexpr float kTerrainMacroStrength = 0.35F;
inline constexpr float kTerrainFarTilingScale = 4.0F;
inline constexpr float kTerrainFarBlendStart = 25.0F;
inline constexpr float kTerrainFarBlendEnd = 90.0F;
inline constexpr float kTerrainTriplanarBegin = 0.82F;
inline constexpr float kTerrainTriplanarFull = 0.64F;
inline constexpr float kTerrainHeightBlendDepth = 0.2F;
// Bounds the record clamps a layer to: a tiling of at least kTerrainMinTiling metres, a contrast
// in [0, 1].
inline constexpr float kTerrainMinTiling = 0.05F;

// Bit of TerrainParams::flags: the record describes a drawn terrain.
using gpu_layouts::kTerrainFlagHasTerrain;

// The terrain layer record, defined in shaders/layouts/terrain.slang (per-layer values are
// 4-vectors indexed by the layer).
using gpu_layouts::TerrainParams;

// The record for `material`: its texture indices, tilings clamped to at least kTerrainMinTiling
// (a non-finite tiling takes the default 4 m), contrasts clamped to [0, 1] (non-finite: 0), the
// triplanar flags, the fallback colours and the constants above, with kTerrainFlagHasTerrain.
[[nodiscard]] TerrainParams make_terrain_params(const TerrainMaterial& material) noexcept;

// The scene's terrain for one frame. Buffer handles are non-owning and the span is not retained
// past SceneRenderer::begin_frame. The terrain sits at `translation` (no rotation or scale,
// ADR-0035 section 1). The colour, entity and flags are the instance's, as in Draw; `material` is
// the layered material its fragment stage reads.
struct TerrainInput {
    std::span<const TerrainChunk> chunks;
    std::array<rhi::BufferHandle, kTerrainLodLevels> index_buffers{}; // uint32, shared per level
    std::array<std::uint32_t, kTerrainLodLevels> index_counts{};
    core::Vec3 translation{0.0F};
    std::array<float, 4> color{1.0F, 1.0F, 1.0F, 1.0F};
    std::uint32_t entity_index = kNoEntity;
    std::uint32_t entity_generation = kNoEntity;
    std::uint32_t flags = 0;
    bool casts_shadow = true;
    TerrainMaterial material{};
};

// Every chunk, level and index buffer is present and every index count is nonzero.
[[nodiscard]] bool is_drawable(const TerrainInput& terrain) noexcept;

// The distance below which chunks draw at level 0: kTerrainLodBaseFactor times the largest chunk
// bounds diagonal (at least 1 m). With level L drawn below base * 2^L, a chunk's neighbour is at
// most one level apart, a finer chunk's shared edge has finished its morph and the coarser chunk's
// has not begun it.
[[nodiscard]] float terrain_lod_base_distance(std::span<const TerrainChunk> chunks) noexcept;

// Distance from `point` to the box [bounds_min, bounds_max] (0 inside).
[[nodiscard]] float distance_to_box(const core::Vec3& point, const core::Vec3& bounds_min,
                                    const core::Vec3& bounds_max) noexcept;

// The level of a chunk `distance` metres from the camera: the smallest L with distance < base *
// 2^L, else the coarsest.
[[nodiscard]] std::uint32_t select_terrain_lod(float distance, float base_distance) noexcept;

// Camera distances over which level `lod`'s vertices morph to the next level.
struct TerrainMorphRange {
    float start = 0.0F;
    float end = 0.0F;
};
[[nodiscard]] TerrainMorphRange terrain_morph_range(std::uint32_t lod,
                                                    float base_distance) noexcept;

// The morph range as the terrain vertex stage reads it from InstanceData::reserved: two IEEE half
// floats, start in the low 16 bits (GLSL/Slang packHalf2x16 order).
[[nodiscard]] std::uint32_t pack_terrain_morph_range(TerrainMorphRange range) noexcept;

// True when the box lies wholly outside one clip plane of `view_projection` (Vulkan clip space:
// -w <= x, y <= w and, when `depth_planes`, 0 <= z <= w). A shadow cascade culls without its depth
// planes: a caster in front of the cascade's near plane still shadows it.
[[nodiscard]] bool box_outside_view(const core::Mat4& view_projection, const core::Vec3& bounds_min,
                                    const core::Vec3& bounds_max, bool depth_planes) noexcept;

using gpu_layouts::kSpotShadowCount;
// The view-projection of each spot's shadow map that a frame draws (spot_shadow_logic.hpp).
using SpotViews = std::array<std::optional<core::Mat4>, kSpotShadowCount>;
// The number of the first of them among the views that only take depth, after the cascades and the
// map from above.
inline constexpr std::uint32_t kFirstSpotView = shadows::kCascadeCount + 1;

// The views that draw each of a plan's draws (ADR-0044 Decision 5): views[i] has kCameraView when
// the camera sees draws[i], and cascade_view(c) when it casts a shadow into cascade c, or into the
// map of a spot by the number of that view.
inline constexpr std::uint32_t kCameraView = 1U;
[[nodiscard]] constexpr std::uint32_t cascade_view(std::uint32_t cascade) noexcept {
    return 2U << cascade;
}
struct DrawCulling {
    std::vector<std::uint32_t> views;
    std::uint32_t drawn = 0;  // in the camera's view
    std::uint32_t culled = 0; // outside it
    // Casters, summed over the cascades and the spots' maps.
    std::uint32_t shadow_drawn = 0;
    std::uint32_t shadow_culled = 0;
};
// Tests each draw's bounds, moved by its model matrix, against the camera's frustum and, for a
// caster, each cascade without its depth planes (box_outside_view) and each spot's map. A draw with
// unknown bounds or a non-finite matrix is in every view.
[[nodiscard]] DrawCulling cull_draws(std::span<const Draw> draws, const core::Camera& camera,
                                     std::span<const shadows::ShadowCascadeData> cascades,
                                     const SpotViews& spots = {});

// The distance below which a frame draws the chunks of `terrain` at level 0, at a quality.
[[nodiscard]] float terrain_lod_distance(const TerrainInput& terrain,
                                         const TerrainQuality& quality) noexcept;
// The level at which a chunk is drawn, and whether a camera at `camera` moves some of its vertices
// toward the next one, so that a step of the camera changes its shape.
struct TerrainChunkLevel {
    std::uint32_t lod = 0;
    bool morphs = false;
};
[[nodiscard]] TerrainChunkLevel terrain_chunk_level(const TerrainChunk& chunk,
                                                    const core::Vec3& translation,
                                                    const core::Vec3& camera, float lod_distance,
                                                    const TerrainQuality& quality) noexcept;

// One chunk drawn at one level, with its instance index in the frame's instance stream.
struct TerrainChunkDraw {
    std::uint32_t chunk = 0;
    std::uint32_t lod = 0;
    std::uint32_t instance = 0;
};

// What the renderer submits for the terrain: one instance per chunk (model = the translation, the
// morph range of its level packed in `reserved`), the chunks the camera sees and those each shadow
// cascade sees, in chunk order. `first_instance` is where the terrain instances start in the
// frame's instance stream. `above` is the view-projection of the map from above, when it is drawn.
struct TerrainPlan {
    std::vector<InstanceData> instances;
    std::vector<TerrainChunkDraw> view;
    std::vector<TerrainChunkDraw> above; // in the map from above, shadow casters or not
    std::array<std::vector<TerrainChunkDraw>, shadows::kCascadeCount> cascades;
    std::array<std::vector<TerrainChunkDraw>, kSpotShadowCount> spots; // in the spots' maps
    std::uint32_t culled = 0; // chunks outside the camera's view
};
[[nodiscard]] TerrainPlan plan_terrain(const TerrainInput& terrain, const core::Camera& camera,
                                       std::span<const shadows::ShadowCascadeData> cascades,
                                       std::uint32_t first_instance,
                                       const TerrainQuality& quality = {},
                                       const core::Mat4* above = nullptr,
                                       const SpotViews& spots = {});

} // namespace aurore::scene_renderer
