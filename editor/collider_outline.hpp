#pragma once

// The collider outline of the editor viewport (ADR-0025 section 8, 0026:T003a): ImGui-free pure
// functions so every rule is testable. The geometry maps a Collider and the entity's world pose
// (position and rotation, the scale ignored as ADR-0013 does) to world-space line segments; the
// projection is a separate step with near-plane clipping, so a later debug-line pass can reuse
// the segments. The drawing lives in viewport_panel.cpp. No depth test: an outline shows
// through meshes (a known limitation of the approved design).

#include <aurore/core/math.hpp>
#include <aurore/world/components.hpp>

#include <glm/gtc/quaternion.hpp>
#include <optional>
#include <vector>

namespace aurore::editor {

struct WorldSegment {
    core::Vec3 a;
    core::Vec3 b;
};

struct ScreenSegment {
    float ax = 0.0F;
    float ay = 0.0F;
    float bx = 0.0F;
    float by = 0.0F;
};

// The pose a collider takes from an entity's world matrix: its translation and the rotation of
// its axes with the scale removed (columns normalized; a mirrored matrix gets its X axis
// flipped so the result stays a rotation).
struct ColliderPose {
    core::Vec3 position{0.0F};
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F};
};
[[nodiscard]] ColliderPose collider_pose(const core::Mat4& world) noexcept;

inline constexpr int kSphereCircleSegments = 48;
inline constexpr int kBoxEdgeCount = 12;

// A circle of kSphereCircleSegments segments in the plane of two perpendicular unit vectors.
void append_circle(std::vector<WorldSegment>& out, const core::Vec3& center,
                   const core::Vec3& axis_u, const core::Vec3& axis_v, float radius);

// A box: its 12 edges. A sphere: three great circles (the local XY, YZ and ZX planes) of
// kSphereCircleSegments segments each. The collider centre is offset in the entity's rotated
// frame. A collider with a non-finite or non-positive dimension, or a non-finite centre or pose,
// yields no segments.
[[nodiscard]] std::vector<WorldSegment> collider_outline_segments(const world::Collider& collider,
                                                                  const ColliderPose& pose);

// The character's capsule (ADR-0028 section 4, 0031:T002a). The character never tilts, so the
// capsule is upright in world space whatever the entity's rotation, with its feet (the bottom of
// the capsule) at `feet`: the two horizontal circles where the hemispheres meet the cylinder,
// four vertical lines joining them on the world X and Z axes, and four half circles over the
// hemispheres in the XY and ZY planes (kCapsuleArcSegments segments each). A controller whose
// radius is not positive and finite or whose height is not finite and at least twice the radius,
// or a non-finite `feet`, yields no segments.
inline constexpr int kCapsuleArcSegments = kSphereCircleSegments / 2;
inline constexpr int kCapsuleSegmentCount =
    (2 * kSphereCircleSegments) + 4 + (4 * kCapsuleArcSegments);
[[nodiscard]] std::vector<WorldSegment>
character_outline_segments(const world::CharacterController& controller, const core::Vec3& feet);

// The target rectangle in screen pixels (the viewport image).
struct OutlineRect {
    float x = 0.0F;
    float y = 0.0F;
    float width = 0.0F;
    float height = 0.0F;
};

// Points closer than this to the camera plane (view-space depth, meters) are clipped away.
inline constexpr float kOutlineNearDistance = 0.05F;

// Projects a world segment with `view` and `projection` (Vulkan convention, as the renderer
// uses: Y down, so no flip is applied) into `rect`. The segment is clipped to the near distance
// first; nullopt when it is entirely behind it, non-finite, or the rectangle is empty.
[[nodiscard]] std::optional<ScreenSegment> project_outline_segment(const WorldSegment& segment,
                                                                   const core::Mat4& view,
                                                                   const core::Mat4& projection,
                                                                   const OutlineRect& rect);

} // namespace aurore::editor
