#pragma once

// Pure, device-free parts of the scene renderer (ADR-0020 sections 1-3, 0021:T001a):
// the draw/instance data model and the CPU decisions that must be testable as behavior
// (instance layout, winding variant per draw, light-array construction, cascade fitting).

#include <aurore/core/camera.hpp>
#include <aurore/core/light_units.hpp>
#include <aurore/core/math.hpp>
#include <aurore/lighting/atmosphere.hpp>
#include <aurore/lighting/environment.hpp>
#include <aurore/lighting/light_data.hpp>
#include <aurore/rhi/handles.hpp>
#include <aurore/shadows/cascade_data.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace aurore::scene_renderer {

// Instance flag bits (InstanceData::flags). Bit 0 = unlit: the fragment shader outputs the
// albedo directly (the editor's Viewport tab); the unlit path is a flag, not a second pipeline.
// Bit 1 = preview rig (ADR-0022 section 2, 0023:T003): the fragment shader lights the instance
// with three fixed camera-relative directional lights and a raised ambient term and reads no
// device light, cluster or shadow data, so a preview never depends on (or disturbs) the scene's
// own lighting state. The same BRDF and material table are used; the unlit flag wins.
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

// One mesh range to draw. Buffer handles are non-owning; the renderer copies what it needs in
// SceneRenderer::begin_frame() and never retains the caller's list.
struct Draw {
    rhi::BufferHandle position_buffer{}; // 12 B per vertex, stream 0
    rhi::BufferHandle
        attribute_buffer{};           // 36 B per vertex (normal[3], uv[2], tangent[4]), stream 1
    rhi::BufferHandle index_buffer{}; // uint32 indices
    std::uint32_t first_index = 0;
    std::uint32_t index_count = 0;
    core::Mat4 model{1.0F};
    std::array<float, 4> color{1.0F, 1.0F, 1.0F, 1.0F};
    std::uint32_t entity_index = kNoEntity;
    std::uint32_t entity_generation = kNoEntity;
    std::uint32_t flags = 0;
    bool casts_shadow = true;
    // Device material slot (aurore::materials::MaterialInstance::material_index()) and the
    // bindless texture used when the material has none; both are pushed per draw. The shader
    // samples the texture unconditionally, so a draw must name a valid bindless texture (a
    // 1x1 white one for untextured meshes) unless its material carries its own.
    std::uint32_t material_index = 0;
    std::uint32_t bindless_texture_index = kNoTexture;
};

// Winding variant a draw needs. A mirrored model (negative determinant of its 3x3 part)
// reverses triangle winding, so the pipeline's front face must flip (glTF 2.0 rule).
enum class WindingVariant : std::uint8_t {
    CounterClockwise = 0,
    Clockwise = 1,
};

[[nodiscard]] bool mirrors_winding(const core::Mat4& model) noexcept;
[[nodiscard]] WindingVariant winding_variant(const core::Mat4& model) noexcept;

// The instance-stream element for `draw` (model, color, entity id, flags).
[[nodiscard]] InstanceData make_instance(const Draw& draw) noexcept;

// Stable order of draw indices: counter-clockwise draws first, then clockwise ones, each group
// in input order. `clockwise_begin` is the first position of the clockwise group.
struct DrawOrder {
    std::vector<std::uint32_t> order;
    std::size_t clockwise_begin = 0;
};
[[nodiscard]] DrawOrder group_draws_by_winding(std::span<const Draw> draws);

// What the renderer submits for a frame: the drawable draws grouped by winding variant (stable
// inside each group) and the instance-stream element of each, so instances[i] belongs to draws[i]
// and is selected with first_instance = i. A draw is drawable when it has position, attribute and
// index buffers and at least one index (meshes without an attribute stream are not drawn,
// ADR-0020 section 3); the others are counted in `skipped`.
struct DrawPlan {
    std::vector<Draw> draws;
    std::vector<InstanceData> instances;
    std::size_t clockwise_begin =
        0; // first position of the clockwise group (== draws.size() if none)
    std::uint32_t skipped = 0;
};
[[nodiscard]] bool is_drawable(const Draw& draw) noexcept;
[[nodiscard]] DrawPlan plan_draws(std::span<const Draw> input);

// The light array as the GPU sees it: `lights[0]` is always a directional light (the sun),
// then point lights, at most lighting::kMaxLights entries.
struct LightSet {
    std::vector<lighting::LightData> lights;
    // False: no directional light was supplied and lights[0] is a zero-intensity placeholder
    // (so the shader's unconditional sun read is defined and only ambient light remains).
    bool has_sun = false;
    // Supplied lights the renderer cannot use: directional lights after the sun (the shader
    // has one sun) and point lights beyond the 63 that fit next to it.
    std::uint32_t ignored_directional = 0;
    std::uint32_t ignored_point = 0;
};

// Builds the LightSet from the caller's lights in priority order (the editor passes them in
// entity-index order): the first directional light is the sun, the next point lights follow
// in input order.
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
[[nodiscard]] core::Vec3 couple_sun_to_atmosphere(LightSet& lights,
                                                  lighting::AtmosphereParams& params,
                                                  const core::Vec3& camera_position) noexcept;

// Whether a sky environment built from a sky view written with the record `built` still lights a
// frame whose record is `wanted` (ADR-0033 section 4, 0035:T002b): the same medium
// (lighting::same_atmosphere_medium), sun direction and sun illuminance. The camera and the
// per-frame flags are ignored: the environment is rebuilt when the sun or the settings change, not
// when the camera moves.
[[nodiscard]] bool same_sky_lighting(const lighting::AtmosphereParams& built,
                                     const lighting::AtmosphereParams& wanted) noexcept;
// Splits `camera`'s frustum into shadows::kCascadeCount cascades (lambda blend of logarithmic and
// uniform splits) and fits each cascade's light-space view-projection to the sun direction
// (pointing from the light toward the scene). The camera's aspect must already match the
// extent actually rendered.
inline constexpr float kCascadeSplitLambda = 0.5F;
[[nodiscard]] std::array<shadows::ShadowCascadeData, shadows::kCascadeCount>
fit_shadow_cascades(const core::Camera& camera, const core::Vec3& sun_direction);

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

// What a frame binds and uploads for an EnvironmentFrame: the two images and the parameter record.
// An unusable frame gives invalid handles and a zeroed record (flags 0, so the shader keeps the
// constant ambient term).
struct EnvironmentRecord {
    bool active = false;
    rhi::ImageHandle cube{};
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

} // namespace aurore::scene_renderer
