#pragma once

// The unlit 3D light markers of the editor views (ADR-0020 section 7, 0021:T004): a sphere for a
// point light, an arrow along the light's direction for a directional light and a cone that opens
// along it for a spot, drawn with the light entity's id so a click picks the light. Built-in meshes
// (fixed AssetIds in builtin_assets.hpp), not scene content: never serialized and not switchable in
// M19. The geometry, the camera-distance scaling and the draw list are device-free so they are
// testable; main.cpp uploads the geometry and registers it.

#include <aurore/core/math.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/residency/mesh_asset.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
#include <aurore/world/components.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "light_feed.hpp"
#include "scene_assets.hpp"
#include "scene_draws.hpp"

namespace aurore::editor {

// Marker mesh in the position + attribute stream form of an imported mesh. Positions are
// 12 B per vertex (stream 0), attributes 36 B (stream 1, with a zero tangent); triangles wind
// counter-clockwise seen from outside, so the renderer's back-face culling shows the outside.
struct MarkerGeometry {
    std::vector<std::array<float, 3>> positions;
    std::vector<assets::MeshAttributeVertex> attributes;
    std::vector<std::uint32_t> indices;
    assets::MeshBounds bounds;
};

// A sphere of diameter 1 centred on the origin.
[[nodiscard]] const MarkerGeometry& point_marker_geometry();
// An arrow of length 1 from the origin along -Z (the direction a directional light points).
[[nodiscard]] const MarkerGeometry& directional_marker_geometry();
// A closed cone with its tip at the origin that opens along -Z (the direction a spot shines). Its
// shape is the same for every angle: the outline of the selected light shows those.
[[nodiscard]] const MarkerGeometry& spot_marker_geometry();

// Marker size per metre of camera distance (a marker keeps roughly the same size on screen) and
// the smallest scale, so a camera on top of a light never collapses the marker.
inline constexpr float kMarkerSizePerMeter = 0.07F;
inline constexpr float kMinMarkerScale = 0.02F;

// The marker's model matrix: at the light's world position, scaled by its distance from the
// camera; the marker of a directional light and of a spot is also turned so its -Z follows
// light_direction (the world scale is ignored, so a scaled or mirrored light entity never mirrors
// its marker).
[[nodiscard]] core::Mat4 light_marker_model(world::LightType type, const core::Mat4& world,
                                            const core::Vec3& camera_position);

// The least channel value of a marker's color, so a black light still shows a marker.
inline constexpr float kMinMarkerChannel = 0.2F;

// Appends one unlit draw per entity with Transform, Light and a WorldTransform, using the
// built-in marker mesh of its type (a marker mesh that is not registered draws nothing). Each
// draw carries the light entity's id, the light's color (clamped to
// [kMinMarkerChannel, 1]) as albedo and casts no shadow. `turned_sun` is LightFeed::turned_sun.
void append_light_marker_draws(ecs::Registry& registry, const editor::SceneAssets& assets,
                               const core::Vec3& camera_position, const DrawMaterial& material,
                               std::vector<scene_renderer::Draw>& out,
                               const std::optional<TurnedSun>& turned_sun = {});

} // namespace aurore::editor
