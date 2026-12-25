#pragma once

#include <aurore/core/asset_id.hpp>
#include <aurore/ecs/registry.hpp>

#include <cstddef>
#include <string>
#include <vector>

#include "scene_assets.hpp"

namespace aurore::editor {

// Editor-side mesh reference resolution (ADR-0019 section 6, eager "S1" policy). A scene stores
// only AssetIds; this makes every id a MeshRenderer references loadable through the open
// project's catalog, without the editor code naming any asset.
//
// Policy: an id that cannot be loaded keeps its entity and its reference untouched (so saving
// preserves it; no remap, no placeholder mesh) and is not drawn (SceneAssets::find returns
// nullptr). It is never an error: a scene load does not fail for unresolved meshes.
struct UnresolvedMesh {
    core::AssetId id;
    assets::ResolveStatus status = assets::ResolveStatus::NotInCatalog;
    std::string detail;
};

struct MeshResolution {
    // Distinct non-null mesh ids referenced by the registry.
    std::size_t distinct_ids = 0;
    // The distinct ids whose file cannot be used, in first-seen order, one entry per id however
    // many entities reference it.
    std::vector<UnresolvedMesh> unresolved;
};

// Calls SceneAssets::stream_plant once per distinct non-null plant type mesh id (a Vegetation's
// types, 0038:T003), then SceneAssets::stream once per other MeshRenderer id; a null id references
// nothing. Logs each unresolved id once,
// with its cause. Never throws for an asset problem (the outcome is returned); an unexpected
// failure such as an exhausted allocation still propagates.
[[nodiscard]] MeshResolution resolve_mesh_references(ecs::Registry& registry,
                                                     editor::SceneAssets& assets);

// Asks for the simplified versions (ADR-0053) of every plant type's model. Called each frame, so
// that a model that became a plant by an edit or an undo has them too; cheap once asked.
void simplify_plants(ecs::Registry& registry, editor::SceneAssets& assets);

// The number of distinct non-null MeshRenderer ids that are not loaded right now, those still
// being uploaded included. Pure query for
// the status line (no resolve, no logging); it follows edits, duplicates and undo.
[[nodiscard]] std::size_t count_unresolved_meshes(ecs::Registry& registry,
                                                  const editor::SceneAssets& assets);

// Editor-side material reference resolution (ADR-0021 section 6). Each distinct non-null
// MaterialRef id is resolved once through SceneAssets::stream_material. An id that cannot be
// loaded keeps its entities and its reference untouched (saving preserves it) and draws the
// editor's error material (collect_scene_draws); it is reported by one warning, never an error.
struct UnresolvedMaterial {
    core::AssetId id;
    assets::ResolveStatus status = assets::ResolveStatus::NotInCatalog;
    std::string detail;
};

struct MaterialResolution {
    // Distinct non-null material ids referenced by the registry.
    std::size_t distinct_ids = 0;
    // The distinct ids that are still not loaded afterwards, in first-seen order, one entry per
    // id however many entities reference it.
    std::vector<UnresolvedMaterial> unresolved;
};

// Calls SceneAssets::stream_material once per distinct non-null MaterialRef id and plant part
// material id (0038:T003). Logs each
// unresolved id once, with its cause. Never throws for an asset problem (the outcome is
// returned); an unexpected failure such as an exhausted allocation still propagates.
[[nodiscard]] MaterialResolution resolve_material_references(ecs::Registry& registry,
                                                             editor::SceneAssets& assets);

// What preparing a freshly loaded scene resolved.
struct SceneResolution {
    MeshResolution meshes;
    MaterialResolution materials;
};

// Everything the editor does to a freshly loaded scene before it replaces the current one
// (ADR-0019 section 6 and the "Default scene and cubes" clarification): resolves its mesh and
// material references (unresolved ones are logged and kept), logs one summary line each, and
// re-attaches the never-serialized DemoColor to entities that draw a mesh. It never adds or
// removes a MeshRenderer or a MaterialRef. Used as the `prepare` callback of
// load_scene_preserving_selection.
SceneResolution prepare_editor_scene(ecs::Registry& registry, editor::SceneAssets& assets);

} // namespace aurore::editor
