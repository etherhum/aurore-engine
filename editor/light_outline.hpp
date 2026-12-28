#pragma once

// The cone of a spot as the editor shows it (ADR-0058 Decision 7, 0025:T001): the lines drawn in
// the view for a selected spot, and the sphere that framing shows. ImGui-free, like the collider
// outline, whose projection it uses.

#include <aurore/core/math.hpp>
#include <aurore/world/components.hpp>

#include <optional>
#include <vector>

#include "collider_outline.hpp"

namespace aurore::editor {

inline constexpr int kSpotSideLines = 4;
inline constexpr int kSpotOutlineSegments = kSpotSideLines + (2 * kSphereCircleSegments);

// What a spot at `world` reaches: lines from the light along the outer cone and the circle where
// they end, then the circle of the inner cone. Every end is at the light's range, so the circles
// lie on the sphere of the range. Empty for another type of light, for a degenerate or non-finite
// transform and for a range or an angle that a scene file may not hold.
[[nodiscard]] std::vector<WorldSegment> spot_outline_segments(const world::Light& light,
                                                              const core::Mat4& world);

struct LitSphere {
    core::Vec3 center{0.0F};
    float radius = 0.0F;
};

// The smallest sphere around what the spot reaches; nullopt where the outline is empty.
[[nodiscard]] std::optional<LitSphere> spot_bounds(const world::Light& light,
                                                   const core::Mat4& world);

} // namespace aurore::editor
