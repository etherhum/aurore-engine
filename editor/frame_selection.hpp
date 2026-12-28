#pragma once

#include <aurore/core/math.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>

#include <array>
#include <optional>
#include <span>

#include "scene_assets.hpp"
#include "scene_draws.hpp"

namespace aurore::editor {

// Design constants approved by ADR-0018 section 4. Both are unmeasured: the margin
// leaves breathing room around the fitted sphere, the radius frames an entity whose
// subtree has no usable mesh bounds (an empty transform, an unloaded procedural asset).
inline constexpr float kFrameMargin = 1.15F;
inline constexpr float kFrameFallbackRadius = 1.0F;

// The editor's orbit camera and its view range (ADR-0036 section 5, 0037:T003d): the far plane is
// kilometers (the scene renderer draws it with reverse-Z) so a terrain of several hundred meters is
// seen whole, and the orbit distance reaches about 1 km (it was 50 m with a 100 m far plane). The
// background keeps the 100 m fog distance the old far plane gave it (ADR-0036 section 4).
inline constexpr float kOrbitMinDistance = 0.5F;
inline constexpr float kOrbitMaxDistance = 1000.0F;
inline constexpr float kEditorNearPlane = 0.1F;
inline constexpr float kEditorFarPlane = 5000.0F;
inline constexpr float kEditorBackgroundFogDistance = 100.0F;
// The scroll zoom: kOrbitZoomStep meters per wheel notch up to kOrbitZoomReference meters (as
// before), proportional to the distance beyond it (10 % per notch), so close work is unchanged and
// a kilometer is a few dozen notches away. The result stays in [kOrbitMinDistance,
// kOrbitMaxDistance]; a non-finite input keeps the distance (clamped).
inline constexpr float kOrbitZoomStep = 0.5F;
inline constexpr float kOrbitZoomReference = 5.0F;
[[nodiscard]] float orbit_zoom(float distance, float scroll_notches) noexcept;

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
// conservatively); the fit is the sphere around the union box. A mesh that one of `poses` moves has
// the bounds of that pose. A subtree without any
// valid bounds centres on the entity's world position with kFrameFallbackRadius, or, for a
// point light, with its range as the radius (ADR-0020 section 7), or shows the whole cone of a
// spot.
//
// Returns nullopt, never a garbage camera, for a stale/null entity, an entity that
// has no WorldTransform, a non-finite result, or unusable camera facts. Reads current
// values only and retains no Registry/component/asset observer. Call after
// world::propagate_world_transforms(), on the frame being framed.
[[nodiscard]] std::optional<FrameFit> frame_entity(const ecs::Registry& registry,
                                                   const editor::SceneAssets& scene_assets,
                                                   ecs::Entity entity, const FrameCamera& camera,
                                                   std::span<const PosedModel> poses = {});

// Frames several entities, each as above: the sphere around all their boxes. An entity that
// frame_entity refuses is left out; nullopt when none is left. One entity gives frame_entity's fit.
[[nodiscard]] std::optional<FrameFit> frame_entities(const ecs::Registry& registry,
                                                     const editor::SceneAssets& scene_assets,
                                                     std::span<const ecs::Entity> entities,
                                                     const FrameCamera& camera,
                                                     std::span<const PosedModel> poses = {});

// The box that marks a selected entity in the view, by its world-space corners: bit 0 of the index
// is the far side on x, bit 1 on y and bit 2 on z. That of its mesh, turned with it; without a mesh
// the box around the meshes below it, along the world's axes; else a small one at its position.
// nullopt for an entity without a WorldTransform or with a non-finite one.
using BoxCorners = std::array<core::Vec3, 8>;
inline constexpr float kPointBoxHalfSize = 0.15F;
[[nodiscard]] std::optional<BoxCorners> selection_box(const ecs::Registry& registry,
                                                      const editor::SceneAssets& scene_assets,
                                                      ecs::Entity entity,
                                                      std::span<const PosedModel> poses = {});

} // namespace aurore::editor
