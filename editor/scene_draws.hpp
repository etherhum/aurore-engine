#pragma once

// ImGui-free editor-to-renderer translation (ADR-0020 sections 3-4 and the tabs amendment,
// 0021:T002): the draw list the scene renderer consumes, built from the entities that carry a
// MeshRenderer, and the rule that picks which of the two views renders in a frame.

#include <aurore/assets/asset_manager.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "display_world.hpp"

namespace aurore::editor {

// The two docked views of the one scene: Viewport shows the flat albedo, Renderer the PBR-lit
// scene (ADR-0020 tabs amendment).
enum class ViewMode : std::uint8_t {
    Unlit = 0,
    Lit = 1,
};
inline constexpr std::size_t kViewCount = 2;

// Instance flags of every draw in `mode` (scene_renderer::kInstanceFlagUnlit for Unlit).
[[nodiscard]] std::uint32_t instance_flags(ViewMode mode) noexcept;

// Whether `mode` renders the sun's cascade shadows: only the Renderer tab (ViewMode::Lit), and
// only while the sun has cast_shadows set. The Viewport tab is unlit and records no pre-pass, so
// it must never select the shadowed pipeline variant or fit cascades (ADR-0020 section 6).
[[nodiscard]] bool shadows_for_view(ViewMode mode, bool sun_casts_shadows) noexcept;

// Whether `mode` draws the environment as its background: only the Renderer tab
// (ViewMode::Lit), and only while the scene asks for it. The Viewport tab keeps its flat clear
// colour (ADR-0023 section 7); both tabs share one renderer, so the frame input must be gated.
[[nodiscard]] bool background_for_view(ViewMode mode, bool scene_shows_background) noexcept;

// The shading inputs of an editor draw: a material table slot and the bindless texture the
// shader samples when the material's own base-colour map is empty (a 1x1 white texture in the
// editor). The editor holds two: the session-only default (fixed roughness/metallic defaults,
// tinted by the entity's DemoColor) and the error material (ADR-0021 section 6).
struct DrawMaterial {
    std::uint32_t material_index = 0;
    std::uint32_t bindless_texture_index = scene_renderer::kNoTexture;
};

// A mesh range's bounds as the renderer culls with them.
[[nodiscard]] scene_renderer::DrawBounds draw_bounds(const assets::MeshBounds& bounds) noexcept;

// Replaces `out` with one draw per entity that has Transform, MeshRenderer, DemoColor and a
// WorldTransform and whose mesh resolves in `assets` to an existing sub-mesh range. An
// unresolved mesh or a reference that selects no sub-mesh draws nothing (ADR-0019); a mesh
// without an attribute stream is kept here and left out (and counted) by the renderer.
//
// The material of a draw (ADR-0021 section 6): an entity without a MaterialRef, or one whose
// reference is the null id, draws `default_material` with its DemoColor as instance colour; an
// entity whose MaterialRef is resident in `assets` draws that material's slot with instance
// colour white (the material owns the colour; DemoColor does not apply); an entity whose
// reference is not resident draws `error_material`, also white, so it stays visible and
// pickable. It never resolves or logs: the scene load reports each unresolved id once.
//
// While Play runs (ADR-0030 section 5) the editor passes its display matrices: an entity found
// there draws with its display matrix (its blended pose) instead of its WorldTransform; without
// display, or for an entity not in it, the draw uses the WorldTransform (the tick state).
void collect_scene_draws(ecs::Registry& registry, const assets::AssetManager& assets, ViewMode mode,
                         const DrawMaterial& default_material, const DrawMaterial& error_material,
                         std::vector<scene_renderer::Draw>& out,
                         const DisplayWorld* display = nullptr);

// What the editor knows about one view this frame.
struct ViewState {
    bool visible = false; // its window shows an image of nonzero extent (not hidden or collapsed)
    bool hovered = false;
};

// At most one view renders per frame (the scene renderer owns the single frame's instances, lights
// and shadow map). Hidden views never render. With one
// visible view it is that one; with several (an undocked or split layout) the hovered view wins,
// else `previous` if still visible, else the first visible. nullopt when none is visible.
[[nodiscard]] std::optional<ViewMode>
choose_rendered_view(const std::array<ViewState, kViewCount>& views,
                     std::optional<ViewMode> previous) noexcept;

} // namespace aurore::editor
