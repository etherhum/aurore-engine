#pragma once

// ImGui-free translation of the scene's Light entities into what the scene renderer consumes
// (ADR-0020 sections 5 and 7, 0021:T004): the per-frame light list, the Light value rules the
// editor keeps, and the text of the Scene panel's light lines.

#include <aurore/ecs/registry.hpp>
#include <aurore/lighting/light_data.hpp>
#include <aurore/world/components.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace aurore::editor {

// The renderer's view of the scene's lights for one frame. Plain values: nothing refers into
// the Registry.
struct LightFeed {
    // One entry per usable Light entity in ascending entity-index order (the renderer takes the
    // first directional light as the sun and the next point lights after it, ADR-0020 section 5).
    std::vector<lighting::LightData> lights;
    // cast_shadows of the first directional light, i.e. the one the renderer uses as the sun.
    bool sun_casts_shadows = false;
    std::uint32_t directional = 0; // usable directional lights (all but the first are ignored)
    std::uint32_t point = 0;       // usable point lights
    // Light entities left out because a value or the world transform gives no finite direction,
    // position, color or intensity (an entity without a WorldTransform yet is not counted).
    std::uint32_t unusable = 0;
};

// Replaces `out` with the lights of `registry`: every entity with Transform, Light and a
// WorldTransform. A directional light's direction is its world transform's -Z axis (scale
// ignored, ADR-0020 section 5) and a point light's position the world translation. Call after
// world::propagate_world_transforms().
void collect_light_feed(ecs::Registry& registry, LightFeed& out);

// The smallest point-light range the editor stores (the scene loader rejects a non-positive one).
inline constexpr float kMinPointLightRange = 0.01F;

// Brings `light` back inside the values the scene format loads (ADR-0020 section 5): color and
// intensity finite and non-negative, a point light's range finite and at least
// kMinPointLightRange, a directional light's range finite and non-negative. Every Inspector edit
// passes through this, so a saved scene never holds a value its own loader would reject.
void clamp_light_values(world::Light& light) noexcept;

// What the Scene panel says about the lights: the counts, with the renderer's own limits
// (one sun, kMaxLights in all) reported as ignored lights.
struct LightSummary {
    std::uint32_t directional = 0;
    std::uint32_t point = 0;
    std::uint32_t ignored_directional = 0;
    std::uint32_t ignored_point = 0;
    std::uint32_t unusable = 0;
};

// "No lights in the scene" when there is no usable light, else a count line such as
// "Lights: 1 directional, 3 point".
[[nodiscard]] std::string light_count_text(const LightSummary& summary);

// Empty when nothing is ignored or unusable, else one line naming each ignored group and its cause.
[[nodiscard]] std::string light_warning_text(const LightSummary& summary);

} // namespace aurore::editor
