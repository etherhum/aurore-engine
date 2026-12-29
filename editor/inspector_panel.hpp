#pragma once

#include <aurore/assets/asset_catalog.hpp>
#include <aurore/assets/material_asset.hpp>
#include <aurore/core/asset_id.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/scene_io/scene.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "environment_state.hpp"
#include "scene_assets.hpp"
#include "sky_panel.hpp"
#include "terrain_authoring.hpp"
#include "terrain_sculpt.hpp"
#include "vegetation_authoring.hpp"

namespace aurore::editor {

class AnimationPreview;
class EditHistory;
struct MaterialInspectorContext;

// A has function reports whether an entity currently has this
// component; a draw function renders that component's editable
// widgets for the entities that have it, the main one last, and returns true if any value changed
// this frame. Both are small, explicit std::function adapters - not a reflection/ introspection
// system (spec 0013 R1, research.md Question 2). Structurally parallel to but a separate type from
// engine/scene_io/component_serialization.hpp's ComponentTypeEntry - one
// renders JSON, this one draws widgets, and not every
// serializable component necessarily wants the same UI treatment (or
// vice versa).
using ComponentInspectorHasFn = std::function<bool(const ecs::Registry&, ecs::Entity)>;
using ComponentInspectorDrawFn = std::function<bool(ecs::Registry&, std::span<const ecs::Entity>,
                                                    EditHistory&, MaterialInspectorContext&)>;

struct ComponentInspectorEntry {
    std::string name;
    ComponentInspectorHasFn has;
    ComponentInspectorDrawFn draw;
};

// The explicit component-type registry draw_inspector_panel() iterates over: Transform, Light,
// Material (an entity with a MeshRenderer, 0022:T005), Rigid Body and Collider (ADR-0025
// section 7), Character Controller (ADR-0028 section 4), Camera (ADR-0029), Terrain (ADR-0035
// section 4) and Vegetation (ADR-0037 section 7); the panel also draws an "Add Component" menu for
// the last six. `MeshRenderer`
// itself is not registered: its mesh reference has no editor surface (the asset browser is M21).
[[nodiscard]] const std::vector<ComponentInspectorEntry>& component_inspector_registry();

// The mutable state the Material inspector entry shares with `main` across frames (ADR-0021
// section 9). `assets` is the resident material store the entry reads and edits (the components
// themselves cannot reach the scene assets). Choosing a texture file needs the OS dialog, which
// `main` runs after the panels like the menu commands: the entry only records the request in
// `texture_pick`, and `main` clears it once it has handled it. `status` is the last one-line
// outcome of an authoring action (shown under the entry; red when !status_ok).
struct TexturePickRequest {
    core::AssetId material;
    assets::TextureSlot slot = assets::TextureSlot::BaseColor;
};
// A file the Terrain entry asks `main` to choose (0037:T003): a height map to import, or the
// texture of one layer map. `main` runs the OS dialog after the panels and applies the choice.
struct TerrainPickRequest {
    ecs::Entity entity = ecs::kNullEntity;
    bool height_map = false; // true: Import Height Map; false: the layer map below
    std::uint32_t layer = 0;
    TerrainLayerMap map = TerrainLayerMap::BaseColor;
};
struct MaterialInspectorContext {
    explicit MaterialInspectorContext(editor::SceneAssets& manager) : assets(manager) {}

    editor::SceneAssets& assets;
    std::optional<TexturePickRequest> texture_pick;
    // Set by `main` each frame while playing (ADR-0026 section 3): material asset editing
    // (values, texture slots, New Material) is shown disabled with this reason; assigning an
    // existing material to the entity stays available.
    std::optional<std::string> edit_refusal;
    std::string status;
    bool status_ok = true;
    // The Terrain entry's file request, its Play refusal (set by `main` each frame while playing:
    // the data actions are shown disabled with it, ADR-0035 section 5) and its last outcome.
    std::optional<TerrainPickRequest> terrain_pick;
    std::optional<std::string> terrain_refusal;
    std::string terrain_status;
    bool terrain_status_ok = true;
    // The terrain tool mode's state (0037:T003a), owned by `main`: the Terrain entry edits its
    // switch and brush settings; null hides them.
    TerrainToolState* terrain_tool = nullptr;
    // The Vegetation entry's Play refusal (data actions disabled with it, like the terrain's), its
    // last outcome and the plant tool's state (0038:T004), owned by `main`; null hides the brush.
    std::optional<std::string> vegetation_refusal;
    std::string vegetation_status;
    bool vegetation_status_ok = true;
    PlantToolState* plant_tool = nullptr;
    // The sun that the scene's time of day turns, set by `main` each frame; null without one.
    ecs::Entity clock_sun = ecs::kNullEntity;
    // The clips on show, owned by `main`; null hides the Animation section.
    AnimationPreview* animation_preview = nullptr;
    void report(bool ok, std::string message) {
        status_ok = ok;
        status = std::move(message);
    }
    void report_vegetation(bool ok, std::string message) {
        vegetation_status_ok = ok;
        vegetation_status = std::move(message);
    }
    void report_terrain(bool ok, std::string message) {
        terrain_status_ok = ok;
        terrain_status = std::move(message);
    }
};

// What the scene's settings show beside the scene: the environments of the project and whether the
// scene's own is in use.
struct SceneSettingsContext {
    const assets::AssetCatalog& catalog;
    const EnvironmentStatus& environment;
    ClockStatus clock{};
};

inline constexpr const char* kInspectorWindow = "Inspector";

// Edit > Rename: from the next draw on, the Name field of the selected entity has the keyboard and
// its text is selected. Nothing when no entity is selected by then.
void edit_entity_name();

// Draws the docked "Inspector" panel (spec 0013-editor-inspector-
// gizmos T003, R1): shows every registered component `selected` has,
// with editable widgets for each. Of a group (0051:T010) it shows the last, the main entity; a dash
// stands for a value that differs among them, and a changed one is written to every entity of the
// group that has it, in one step. When `selected` is empty, nothing is selected and the panel shows
// the settings of the scene: environment, sky, exposure, time of day, fog, clouds and wind
// (0051:T004).
// `scene_epoch` is the selection authority's current scene epoch: a pending name edit never
// survives a scene replacement. Every value edit made here is recorded in `history`: one entry per
// name commit, one per transform widget interaction (activation to deactivation) and the material
// edits of `materials` (one entry per assignment, per slot change and per value interaction), never
// one per frame. Call once per frame, between `kit::begin_frame()` and `kit::end_frame()`.
void draw_inspector_panel(scene_io::Scene& current_scene, std::span<const ecs::Entity> selected,
                          std::uint64_t scene_epoch, EditHistory& history,
                          MaterialInspectorContext& materials,
                          const SceneSettingsContext& settings);

} // namespace aurore::editor
