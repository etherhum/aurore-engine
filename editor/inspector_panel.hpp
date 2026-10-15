#pragma once

#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/scene/scene.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace aurore::editor {

class EditHistory;

// A has function reports whether an entity currently has this
// component; a draw function renders that component's editable ImGui
// widgets and returns true if any value changed this frame. Both are
// small, explicit std::function adapters - not a reflection/
// introspection system (spec 0013 R1, research.md Question 2).
// Structurally parallel to but a separate type from
// engine/scene/component_serialization.hpp's ComponentTypeEntry - one
// renders JSON, this one renders ImGui widgets, and not every
// serializable component necessarily wants the same UI treatment (or
// vice versa).
using ComponentInspectorHasFn = std::function<bool(const ecs::Registry&, ecs::Entity)>;
using ComponentInspectorDrawFn = std::function<bool(ecs::Registry&, ecs::Entity, EditHistory&)>;

struct ComponentInspectorEntry {
    std::string name;
    ComponentInspectorHasFn has;
    ComponentInspectorDrawFn draw;
};

// The explicit component-type registry draw_inspector_panel() iterates
// over. `MeshRenderer` is deliberately not registered this milestone
// (spec.md's non-goals - no asset-UUID system exists yet to build a
// meaningful editor for its GPU-resource references, mirrors M11's
// identical exclusion from serialization).
[[nodiscard]] const std::vector<ComponentInspectorEntry>& component_inspector_registry();

// Draws the docked "Inspector" ImGui panel (spec 0013-editor-inspector-
// gizmos T003, R1): shows every registered component `selected` has,
// with editable widgets for each. Shows a placeholder message if
// `selected` is `ecs::kNullEntity`/invalid (nothing selected in the
// shared authority). `scene_epoch` is the selection authority's current scene epoch:
// a pending name edit never survives a scene replacement. Every value edit made here is
// recorded in `history`: one entry per name commit and one per transform widget interaction
// (activation to deactivation), never one per frame. Call once per frame, between
// `ImGui::NewFrame()` and `ImGui::Render()`.
void draw_inspector_panel(scene::Scene& current_scene, ecs::Entity selected,
                          std::uint64_t scene_epoch, EditHistory& history);

} // namespace aurore::editor
