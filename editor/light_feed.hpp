#pragma once

// ImGui-free translation of the scene's Light entities into what the scene renderer consumes
// (ADR-0020 sections 5 and 7, 0021:T004): the per-frame light list, the Light value rules the
// editor keeps, and the text of the status line's lights.

#include <aurore/ecs/registry.hpp>
#include <aurore/lighting/light_data.hpp>
#include <aurore/scene_renderer/spot_shadow_logic.hpp>
#include <aurore/world/components.hpp>

#include <cstdint>
#include <glm/gtc/quaternion.hpp>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace aurore::editor {

// Where a directional light or a spot shines: the -Z axis of its world matrix, as a unit vector.
// The scale is ignored, but a negative Z scale turns the light round (KI-0018). Nullopt for a
// degenerate axis. The feed, the marker, the outline and the framing all use this rule.
[[nodiscard]] std::optional<core::Vec3> light_direction(const core::Mat4& world) noexcept;

// The sun while the time of day turns it (ADR-0059 Decision 2). Its Transform and WorldTransform
// keep the rotation that the scene gives it.
struct TurnedSun {
    ecs::Entity entity = ecs::kNullEntity;
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F}; // in the world; it shines along -Z
};

// The renderer's view of the scene's lights for one frame. Plain values: nothing refers into
// the Registry.
struct LightFeed {
    // One entry per usable Light entity in ascending entity-index order (the renderer takes the
    // first directional light as the sun and the next point lights and spots after it, ADR-0020
    // section 5).
    std::vector<lighting::LightData> lights;
    // cast_shadows of the first directional light, i.e. the one the renderer uses as the sun.
    bool sun_casts_shadows = false;
    // The same light, when collect_light_feed was given a rotation for it.
    std::optional<TurnedSun> turned_sun;
    // The spots of `lights` with cast_shadows, by a key that names their entity.
    std::vector<scene_renderer::SpotShadowRequest> spot_shadows;
    std::uint32_t directional = 0; // usable directional lights (all but the first are ignored)
    std::uint32_t point = 0;       // usable point lights
    std::uint32_t spot = 0;        // usable spots
    // Light entities left out because a value or the world transform gives no finite direction,
    // position, color or intensity (an entity without a WorldTransform yet is not counted).
    std::uint32_t unusable = 0;
};

// Replaces `out` with the lights of `registry`: every entity with Transform, Light and a
// WorldTransform. A directional light's direction is its world transform's -Z axis (scale
// ignored, ADR-0020 section 5) and a point light's position the world translation. A spot has both.
// `sun_rotation` replaces the rotation of the first directional light, the sun. Call after
// world::propagate_world_transforms().
void collect_light_feed(ecs::Registry& registry, LightFeed& out,
                        const std::optional<glm::quat>& sun_rotation = {});

// The labels (entity_label) of the lights with these keys of LightFeed::spot_shadows, in the same
// order. A key whose entity is gone is left out.
[[nodiscard]] std::vector<std::string> light_labels(const ecs::Registry& registry,
                                                    std::span<const std::uint64_t> keys);

// What the status line says about the lights: the counts, with the renderer's own limits
// (one sun, kMaxLights in all, kMaxLightsPerCluster in one place) reported.
struct LightSummary {
    std::uint32_t directional = 0;
    std::uint32_t point = 0;
    std::uint32_t spot = 0;
    std::uint32_t ignored_directional = 0;
    std::uint32_t ignored_punctual = 0; // point lights and spots
    bool clusters_overflow = false;     // more lights overlap in a place than it can have
    std::uint32_t unusable = 0;
    // The labels of the spots in view that ask for a shadow and have none, the nearest first.
    std::vector<std::string> without_shadow{};
};

// "No lights in the scene" when there is no usable light, else a count line such as
// "Lights: 1 directional, 3 point, 2 spot".
[[nodiscard]] std::string light_count_text(const LightSummary& summary);

// Empty when every light is used, else one line naming each ignored group and its cause.
[[nodiscard]] std::string light_warning_text(const LightSummary& summary);

} // namespace aurore::editor
