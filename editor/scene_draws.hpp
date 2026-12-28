#pragma once

// ImGui-free editor-to-renderer translation (ADR-0020 sections 3-4 and the tabs amendment,
// 0021:T002): the draw list the scene renderer consumes, built from the entities that carry a
// MeshRenderer, and what the lit and the unlit view differ in.

#include <aurore/animation/bounds.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
#include <aurore/scene_renderer/skinning_logic.hpp>
#include <aurore/scene_renderer/spot_shadow_logic.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "display_world.hpp"
#include "scene_assets.hpp"

namespace aurore::editor {

// How the view shades the scene: its flat albedo, or lit (ADR-0054 replaced the two tabs of
// ADR-0020 with one view and this switch).
enum class ViewMode : std::uint8_t {
    Unlit = 0,
    Lit = 1,
};

// Instance flags of every draw in `mode` (scene_renderer::kInstanceFlagUnlit for Unlit).
[[nodiscard]] std::uint32_t instance_flags(ViewMode mode) noexcept;

// Whether `mode` renders the sun's cascade shadows: only when lit, and only while the
// sun has cast_shadows set. The unlit view records no pre-pass, so it must never select the
// shadowed pipeline variant or fit cascades (ADR-0020 section 6).
[[nodiscard]] bool shadows_for_view(ViewMode mode, bool sun_casts_shadows) noexcept;
// The same for the spots that ask for a shadow: all of `spots` when lit, else none.
[[nodiscard]] std::span<const scene_renderer::SpotShadowRequest>
spot_shadows_for_view(ViewMode mode,
                      std::span<const scene_renderer::SpotShadowRequest> spots) noexcept;

// Whether `mode` draws the environment as its background: only when lit, and only while the scene
// asks for it. The unlit view keeps its flat clear colour (ADR-0023 section 7).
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
void collect_scene_draws(ecs::Registry& registry, const editor::SceneAssets& assets, ViewMode mode,
                         const DrawMaterial& default_material, const DrawMaterial& error_material,
                         std::vector<scene_renderer::Draw>& out,
                         const DisplayWorld* display = nullptr);

// A skinned model in a pose of its own (ADR-0057). It moves the mesh `mesh` of the entity and of
// its children: a model with several materials has a child for each.
struct PosedModel {
    ecs::Entity entity = ecs::kNullEntity;
    core::AssetId mesh;
    std::vector<core::Mat4> joints; // animation::skin_matrices
    animation::Box bounds{};        // around the moved vertices, in the model's space
};

// The pose that moves the mesh of `entity`, or nullptr.
[[nodiscard]] const PosedModel* pose_of(const ecs::Registry& registry,
                                        std::span<const PosedModel> models, ecs::Entity entity);

// Fills `skinned` for the renderer and points the draws of each posed model at it. The spans refer
// to `models`. These draws are culled by the bounds of their pose, and never without.
void pose_scene_draws(const ecs::Registry& registry, const editor::SceneAssets& assets,
                      std::span<const PosedModel> models, std::vector<scene_renderer::Draw>& draws,
                      std::vector<scene_renderer::SkinnedMesh>& skinned);

} // namespace aurore::editor
