#pragma once

#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>

#include <cstdint>
#include <nlohmann/json.hpp>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "demo_color.hpp"

namespace aurore::editor {

class SelectionState;

// The single owner of editor entity-structure mutations (ADR-0018 section 2/3): create,
// create-child, delete and subtree duplicate, plus the capture/instantiate primitive they
// share. Parent/Children are only ever changed through Scene::set_parent/clear_parent, and
// the selection is only ever changed through the shared SelectionState; no operation keeps a
// Scene/Registry/component/asset observer.

// The suffix appended to the duplicated root's name (ADR-0018 section 2).
inline constexpr std::string_view kCopyNameSuffix = " (Copy)";

// A value copy of one entity subtree: exactly what a scene save would write for each entity,
// driven by scene_io::component_registry() so the copier cannot diverge from serialization, plus
// the editor-session-local DemoColor. `components` maps a registry name to its saved JSON;
// hierarchy is the `children` order, never Parent/Children handles. Holds no pointer or
// reference into the Scene, so it stays valid across any later Registry change. `origin` is
// the handle the node was captured from: a plain value that only lets edit history rewrite
// its references when the entity is later recreated under a new handle; it is never resolved.
// The persistent GUID is separate from editable component data. History and Play restore it;
// a duplicate or imported subtree gets a fresh GUID per node.
struct EntitySnapshot {
    ecs::Entity origin = ecs::kNullEntity;
    ecs::EntityGuid guid{};
    nlohmann::json components = nlohmann::json::object();
    std::optional<DemoColor> color;
    std::vector<EntitySnapshot> children;
};

// Where an entity sits: its parent (kNullEntity for a root) and its position in that parent's
// Children. The position of a root is not authored data and is always 0.
struct ParentSlot {
    ecs::Entity parent = ecs::kNullEntity;
    std::uint32_t index = 0;

    friend constexpr bool operator==(const ParentSlot&, const ParentSlot&) noexcept = default;
};

// One recreated entity: the handle a snapshot node was captured from and its new handle.
struct HandleRemap {
    ecs::Entity from;
    ecs::Entity to;
};

// Captures `root` and its descendants in Children order. Returns an empty snapshot for an
// invalid entity. An entity reached twice (a malformed parent cycle, KI-0016) is captured
// once, so the walk always terminates.
[[nodiscard]] EntitySnapshot capture_subtree(const ecs::Registry& registry, ecs::Entity root);

// Captures only `entity` itself (no children). Returns an empty snapshot for an invalid entity.
[[nodiscard]] EntitySnapshot capture_entity(const ecs::Registry& registry, ecs::Entity entity);

// Creates one new entity per snapshot node with the saved components (MeshRenderer keeps its
// AssetId/first_index and MaterialRef its asset id; nothing is re-resolved, as after a reload)
// and rebuilds the hierarchy
// through Scene::set_parent in snapshot order. The new root becomes the last child of `parent`
// when `parent` is valid, else a root. Returns the new root. All identities are fresh.
ecs::Entity instantiate_subtree(scene_io::Scene& current_scene, const EntitySnapshot& snapshot,
                                ecs::Entity parent = ecs::kNullEntity);

// Recreates a captured subtree as a root, retaining all GUIDs. Each must be absent in the
// destination registry. Appends one handle replacement per node in snapshot order, root first.
ecs::Entity restore_subtree(scene_io::Scene& current_scene, const EntitySnapshot& snapshot,
                            std::vector<HandleRemap>& remap);

// The entity's current parent and index in that parent's Children (kNullEntity/0 for a root, an
// invalid entity or a stale parent).
[[nodiscard]] ParentSlot parent_slot(const ecs::Registry& registry, ecs::Entity entity);

// Moves `entity` to `slot`: a valid slot parent adopts it at slot.index (clamped to the end), any
// other parent value makes it a root. Done only through Scene::set_parent/clear_parent (the
// siblings that must follow it are re-appended in order). No-op for an invalid entity or a slot
// whose parent is the entity itself.
void place_child(scene_io::Scene& current_scene, ecs::Entity entity, const ParentSlot& slot);

// Destroys `root` and every descendant (unlike delete_entity, which keeps the children).
// Returns false for an invalid entity. Terminates on a malformed parent cycle.
bool destroy_subtree(scene_io::Scene& current_scene, ecs::Entity root);

// A new entity with a default Transform, attached under `parent` when that is a valid entity,
// else a root.
[[nodiscard]] ecs::Entity create_entity(scene_io::Scene& current_scene, ecs::Entity parent);

// The Transform a freshly created light of `type` starts with (ADR-0020 section 7: Create emplaces
// Transform, Name and Light). A directional light points obliquely downward (its world -Z axis,
// like lighting_demo's sun), a point light sits off to one side above the ground and a spot hangs
// above the ground on another side and points straight down, so a new light neither lights nothing
// nor hides inside the demo hierarchy's cubes. The position of a directional light does not change
// its light; it only places its marker, inside the default view.
[[nodiscard]] world::Transform default_light_transform(world::LightType type);

// The default Name of a new light of `type` ("Directional Light" / "Point Light" / "Spot Light").
[[nodiscard]] std::string_view default_light_name(world::LightType type) noexcept;

// A new entity with default_light_transform(type), default_light_name(type) and
// world::default_light(type), attached under `parent` when that is a valid entity, else a root.
[[nodiscard]] ecs::Entity create_light(scene_io::Scene& current_scene, ecs::Entity parent,
                                       world::LightType type);

// Destroys `entity`. Its children are reparented to its own parent (or become roots) rather
// than destroyed or orphaned (spec 0013 T005 R4). Returns false for an invalid entity.
bool delete_entity(scene_io::Scene& current_scene, ecs::Entity entity);

// The entities that the Hierarchy shows at its top level: those with a Transform and no Parent.
[[nodiscard]] std::vector<ecs::Entity> root_entities(ecs::Registry& registry);
// Every entity of the Hierarchy in the order of its rows, all of them open.
[[nodiscard]] std::vector<ecs::Entity> hierarchy_order(ecs::Registry& registry);

// `entities` in their order, without those that have an ancestor among them: what is done to it
// reaches them already.
[[nodiscard]] std::vector<ecs::Entity> top_level(const ecs::Registry& registry,
                                                 std::span<const ecs::Entity> entities);

// Subtree duplicate: the source and all descendants, copy root attached as the last child of the
// source's parent (or a root), local transforms unchanged, root name "<name> (Copy)" when named,
// physics components not copied (they are not in the component registry). The copy root becomes
// the shared selection. Returns the copy root, or kNullEntity (nothing created, selection
// unchanged) for an invalid source.
ecs::Entity duplicate_entity(scene_io::Scene& current_scene, SelectionState& selection,
                             ecs::Entity source);

} // namespace aurore::editor
