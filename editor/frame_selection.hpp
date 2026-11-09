#pragma once

#include <aurore/assets/asset_manager.hpp>
#include <aurore/core/math.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>

#include <optional>

namespace aurore::editor {

// Design constants approved by ADR-0018 section 4. Both are unmeasured: the margin
// leaves breathing room around the fitted sphere, the radius frames an entity whose
// subtree has no usable mesh bounds (an empty transform, an unloaded procedural asset).
inline constexpr float kFrameMargin = 1.15F;
inline constexpr float kFrameFallbackRadius = 1.0F;

// The projection facts and orbit limits a framing result must respect. The editor
// owns the limits (they bound the existing orbit/zoom controls); this module only
// clamps to them.
struct FrameCamera {
    float vertical_fov_radians = 0.0F;
    float aspect = 0.0F; // width / height of the viewport image
    float min_distance = 0.0F;
    float max_distance = 0.0F;
};

// The orbit target and distance that fit the entity. Yaw/pitch are not part of the
// result: framing keeps the user's viewing direction.
struct FrameFit {
    core::Vec3 target{0.0F, 0.0F, 0.0F};
    float distance = 0.0F;
};

// The orbit target and distance that fit a sphere of `radius` around `center` inside
// `camera`'s field of view (the narrower of the vertical and horizontal FOV decides), with
// kFrameMargin, the distance clamped to [camera.min_distance, camera.max_distance]. nullopt
// for unusable camera facts, a non-finite center/radius, a negative radius or a non-finite
// result.
[[nodiscard]] std::optional<FrameFit> fit_sphere(const core::Vec3& center, float radius,
                                                 const FrameCamera& camera);

// Frames `entity` and its descendants. Every valid mesh bound in the subtree
// contributes the world-space box of its eight local corners (through the current
// WorldTransform, so rotation, non-uniform and reflected scale are all covered
// conservatively); the fit is the sphere around the union box. A subtree without any
// valid bounds centres on the entity's world position with kFrameFallbackRadius, or, for a
// point light, with its range as the radius (ADR-0020 section 7).
//
// Returns nullopt, never a garbage camera, for a stale/null entity, an entity that
// has no WorldTransform, a non-finite result, or unusable camera facts. Reads current
// values only and retains no Registry/component/asset observer. Call after
// scene::propagate_world_transforms(), on the frame being framed.
[[nodiscard]] std::optional<FrameFit> frame_entity(const ecs::Registry& registry,
                                                   const assets::AssetManager& asset_manager,
                                                   ecs::Entity entity, const FrameCamera& camera);

} // namespace aurore::editor
