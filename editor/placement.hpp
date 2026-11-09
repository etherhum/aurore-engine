#pragma once

#include <aurore/assets/asset_id.hpp>
#include <aurore/assets/asset_manager.hpp>
#include <aurore/core/math.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>

#include <optional>
#include <utility>

#include "edit_history.hpp"
#include "material_authoring.hpp"
#include "selection_state.hpp"
#include "viewport_pick.hpp"

namespace aurore::editor {

// The geometry and admission of dropping a browser asset on a viewport image (0023:T004,
// ADR-0022 sections 5 and 6). ImGui-free value logic: the rays, the drop rule and the material
// drop run under CPU tests; ViewportPanel only feeds it the submitted frame's facts.

// A world-space ray: `origin` is the eye, `direction` has length 1.
struct CursorRay {
    core::Vec3 origin{0.0F, 0.0F, 0.0F};
    core::Vec3 direction{0.0F, 0.0F, -1.0F};
};

// The ray through `point` (ImGui screen coordinates) of the image `image` as drawn by a frame
// with `view` and the Vulkan `projection` of core::perspective (depth 0..1, Y flipped). The
// mapping is viewport_texel_at's, continuous instead of floored: the top-left corner is NDC
// (-1, -1) and the flipped projection takes that y directly, so there is no extra flip. The ray
// starts at the eye (the translation of the inverse view). nullopt for an unavailable image, a
// point outside the half-open image rectangle, a non-finite or singular matrix or a degenerate
// (zero-length or non-finite) direction; never a garbage ray.
[[nodiscard]] std::optional<CursorRay> cursor_ray(const ViewportImageRegion& image,
                                                  ViewportPoint point, const core::Mat4& view,
                                                  const core::Mat4& projection) noexcept;

// The ground plane y = 0 counts only within this distance along the ray (ADR-0022 section 5).
inline constexpr float kPlacementGroundRange = 100.0F;

// Where a dropped mesh goes and which branch of the rule decided it.
struct DropPoint {
    core::Vec3 position{0.0F, 0.0F, 0.0F};
    bool on_ground = false;
};

// The drop rule: the hit of the plane y = 0 when the ray meets it in front of the eye within
// kPlacementGroundRange (the point's y is exactly 0), otherwise the point on the ray at
// `orbit_distance` (the camera to orbit-target distance, which must then be finite and positive).
// nullopt for a non-finite ray or when the fallback is needed and `orbit_distance` is unusable.
[[nodiscard]] std::optional<DropPoint> drop_point(const CursorRay& ray,
                                                  float orbit_distance) noexcept;

// cursor_ray followed by drop_point.
[[nodiscard]] std::optional<DropPoint>
viewport_drop_point(const ViewportImageRegion& image, ViewportPoint point, const core::Mat4& view,
                    const core::Mat4& projection, float orbit_distance) noexcept;

// The material drop (ADR-0022 section 6): `entity_under_drop` is the id-target readback at the
// drop texel (nullopt: unavailable, kNullEntity: background). Nothing is assigned, and one line
// says why, for an unavailable frame, background, a stale handle or an entity without a
// MeshRenderer; otherwise the existing undoable assign_material runs.
AuthoringResult assign_dropped_material(assets::AssetManager& manager, ecs::Registry& registry,
                                        EditHistory& history,
                                        std::optional<ecs::Entity> entity_under_drop,
                                        const assets::AssetId& material);

// Reads the entity under `texel` with the selection's current scene epoch (the readback refuses
// a frame rendered for another scene) and assigns the material to it.
template <typename ReadPixel>
AuthoringResult drop_material(assets::AssetManager& manager, ecs::Registry& registry,
                              EditHistory& history, const SelectionState& selection,
                              ViewportTexel texel, const assets::AssetId& material,
                              ReadPixel&& read_pixel) {
    return assign_dropped_material(
        manager, registry, history,
        std::forward<ReadPixel>(read_pixel)(texel.x, texel.y, selection.scene_epoch()), material);
}

} // namespace aurore::editor
