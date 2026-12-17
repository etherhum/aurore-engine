#include "entity_ops.hpp"

#include <aurore/ecs/components.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/scene/component_serialization.hpp>
#include <aurore/scene/hierarchy_components.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string>
#include <unordered_set>

#include "entity_name.hpp"
#include "selection_state.hpp"

namespace aurore::editor {

namespace {

[[nodiscard]] std::uint64_t entity_key(ecs::Entity entity) noexcept {
    constexpr unsigned kGenerationShift = 32U;
    return (static_cast<std::uint64_t>(entity.generation) << kGenerationShift) | entity.index;
}

// One node without its children.
EntitySnapshot capture_node_only(const ecs::Registry& registry, ecs::Entity entity) {
    EntitySnapshot snapshot;
    snapshot.origin = entity;
    snapshot.guid = registry.get<ecs::EntityGuid>(entity);
    for (const scene::ComponentTypeEntry& entry : scene::component_registry()) {
        if (entry.has(registry, entity)) {
            snapshot.components[entry.name] = entry.save(registry, entity);
        }
    }
    if (registry.has<DemoColor>(entity)) {
        snapshot.color = registry.get<DemoColor>(entity);
    }
    return snapshot;
}

EntitySnapshot capture_node(const ecs::Registry& registry, ecs::Entity entity,
                            std::unordered_set<std::uint64_t>& seen) {
    EntitySnapshot snapshot = capture_node_only(registry, entity);
    if (registry.has<scene::Children>(entity)) {
        for (const ecs::Entity child : registry.get<scene::Children>(entity).children) {
            if (registry.valid(child) && seen.insert(entity_key(child)).second) {
                snapshot.children.push_back(capture_node(registry, child, seen));
            }
        }
    }
    return snapshot;
}

} // namespace

EntitySnapshot capture_subtree(const ecs::Registry& registry, ecs::Entity root) {
    if (!registry.valid(root)) {
        return {};
    }
    std::unordered_set<std::uint64_t> seen{entity_key(root)};
    return capture_node(registry, root, seen);
}

EntitySnapshot capture_entity(const ecs::Registry& registry, ecs::Entity entity) {
    if (!registry.valid(entity)) {
        return {};
    }
    return capture_node_only(registry, entity);
}

namespace {

ecs::Entity instantiate_node(scene::Scene& current_scene, const EntitySnapshot& snapshot,
                             ecs::Entity parent, std::vector<HandleRemap>* remap) {
    ecs::Registry& registry = current_scene.registry();
    const ecs::Entity entity =
        remap != nullptr ? registry.create(snapshot.guid) : registry.create();
    if (remap != nullptr) {
        remap->push_back(HandleRemap{.from = snapshot.origin, .to = entity});
    }
    for (const scene::ComponentTypeEntry& entry : scene::component_registry()) {
        if (const auto saved = snapshot.components.find(entry.name);
            saved != snapshot.components.end()) {
            entry.load(registry, entity, *saved);
        }
    }
    if (snapshot.color.has_value()) {
        registry.emplace<DemoColor>(entity, *snapshot.color);
    }
    // The parent first, then the children in order: set_parent appends, so snapshot order is
    // the resulting Children order.
    if (registry.valid(parent)) {
        current_scene.set_parent(entity, parent);
    }
    for (const EntitySnapshot& child : snapshot.children) {
        instantiate_node(current_scene, child, entity, remap);
    }
    return entity;
}

} // namespace

ecs::Entity instantiate_subtree(scene::Scene& current_scene, const EntitySnapshot& snapshot,
                                ecs::Entity parent) {
    return instantiate_node(current_scene, snapshot, parent, nullptr);
}

ecs::Entity restore_subtree(scene::Scene& current_scene, const EntitySnapshot& snapshot,
                            std::vector<HandleRemap>& remap) {
    return instantiate_node(current_scene, snapshot, ecs::kNullEntity, &remap);
}

ParentSlot parent_slot(const ecs::Registry& registry, ecs::Entity entity) {
    if (!registry.has<scene::Parent>(entity)) {
        return {};
    }
    const ecs::Entity parent = registry.get<scene::Parent>(entity).parent;
    if (!registry.has<scene::Children>(parent)) {
        return {};
    }
    const auto& siblings = registry.get<scene::Children>(parent).children;
    const auto found = std::find(siblings.begin(), siblings.end(), entity);
    if (found == siblings.end()) {
        return {};
    }
    return ParentSlot{.parent = parent,
                      .index = static_cast<std::uint32_t>(found - siblings.begin())};
}

void place_child(scene::Scene& current_scene, ecs::Entity entity, const ParentSlot& slot) {
    ecs::Registry& registry = current_scene.registry();
    if (!registry.valid(entity) || entity == slot.parent) {
        return;
    }
    if (!registry.valid(slot.parent)) {
        current_scene.clear_parent(entity);
        return;
    }
    // set_parent appends (after removing the entity from its old parent), so the children are
    // [others..., entity]. Re-appending the others that belong after it, in order, leaves
    // the entity at slot.index without touching Children directly.
    current_scene.set_parent(entity, slot.parent);
    const auto& children = registry.get<scene::Children>(slot.parent).children;
    std::vector<ecs::Entity> later;
    for (std::size_t i = slot.index; i + 1 < children.size(); ++i) {
        later.push_back(children[i]);
    }
    for (const ecs::Entity sibling : later) {
        current_scene.set_parent(sibling, slot.parent);
    }
}

bool destroy_subtree(scene::Scene& current_scene, ecs::Entity root) {
    ecs::Registry& registry = current_scene.registry();
    if (!registry.valid(root)) {
        return false;
    }
    std::vector<ecs::Entity> doomed;
    std::unordered_set<std::uint64_t> seen{entity_key(root)};
    std::vector<ecs::Entity> pending{root};
    while (!pending.empty()) {
        const ecs::Entity entity = pending.back();
        pending.pop_back();
        doomed.push_back(entity);
        if (registry.has<scene::Children>(entity)) {
            for (const ecs::Entity child : registry.get<scene::Children>(entity).children) {
                if (registry.valid(child) && seen.insert(entity_key(child)).second) {
                    pending.push_back(child);
                }
            }
        }
    }
    current_scene.clear_parent(root); // detach from a parent that survives
    for (const ecs::Entity entity : doomed) {
        registry.destroy(entity);
    }
    return true;
}

ecs::Entity create_entity(scene::Scene& current_scene, ecs::Entity parent) {
    ecs::Registry& registry = current_scene.registry();
    const ecs::Entity created = registry.create();
    registry.emplace<ecs::Transform>(created);
    if (registry.valid(parent)) {
        current_scene.set_parent(created, parent);
    }
    return created;
}

ecs::Transform default_light_transform(ecs::LightType type) {
    if (type == ecs::LightType::Point) {
        return ecs::Transform{.position = {1.5F, 2.0F, 1.5F}};
    }
    // lighting_demo's sun direction (-0.3, -0.8, -0.4): the world -Z axis is the light direction.
    return ecs::Transform{.position = {-1.5F, 2.0F, 1.0F},
                          .rotation =
                              glm::quatLookAt(glm::normalize(glm::vec3(-0.3F, -0.8F, -0.4F)),
                                              glm::vec3(0.0F, 1.0F, 0.0F))};
}

std::string_view default_light_name(ecs::LightType type) noexcept {
    return type == ecs::LightType::Point ? "Point Light" : "Directional Light";
}

ecs::Entity create_light(scene::Scene& current_scene, ecs::Entity parent, ecs::LightType type) {
    ecs::Registry& registry = current_scene.registry();
    const ecs::Entity created = registry.create();
    registry.emplace<ecs::Transform>(created, default_light_transform(type));
    static_cast<void>(set_entity_name(registry, created, default_light_name(type)));
    registry.emplace<ecs::Light>(created, ecs::default_light(type));
    if (registry.valid(parent)) {
        current_scene.set_parent(created, parent);
    }
    return created;
}

bool delete_entity(scene::Scene& current_scene, ecs::Entity entity) {
    ecs::Registry& registry = current_scene.registry();
    if (!registry.valid(entity)) {
        return false;
    }

    const ecs::Entity grandparent = registry.has<scene::Parent>(entity)
                                        ? registry.get<scene::Parent>(entity).parent
                                        : ecs::kNullEntity;

    if (registry.has<scene::Children>(entity)) {
        // A copy, not a live reference - set_parent/clear_parent below mutate the same
        // Children list mid-iteration otherwise (both this entity's own list via reparenting
        // away, and the new parent's list via appending).
        const std::vector<ecs::Entity> children = registry.get<scene::Children>(entity).children;
        for (const ecs::Entity child : children) {
            if (registry.valid(grandparent)) {
                current_scene.set_parent(child, grandparent);
            } else {
                current_scene.clear_parent(child); // child becomes a root.
            }
        }
    }

    current_scene.clear_parent(entity); // detach from its own parent's Children first.
    registry.destroy(entity);
    return true;
}

ecs::Entity duplicate_entity(scene::Scene& current_scene, SelectionState& selection,
                             ecs::Entity source) {
    ecs::Registry& registry = current_scene.registry();
    if (!registry.valid(source)) {
        return ecs::kNullEntity;
    }

    EntitySnapshot snapshot = capture_subtree(registry, source);
    // Only the copy root is renamed; the saved Name is already normalized, and normalizing
    // again applies the length limit to the suffixed text.
    if (const auto name = snapshot.components.find("Name");
        name != snapshot.components.end() && name->is_string()) {
        *name = ecs::normalize_name(name->get<std::string>() + std::string(kCopyNameSuffix));
    }

    const ecs::Entity parent = registry.has<scene::Parent>(source)
                                   ? registry.get<scene::Parent>(source).parent
                                   : ecs::kNullEntity;
    const ecs::Entity copy = instantiate_subtree(current_scene, snapshot, parent);
    selection.select(registry, copy);
    return copy;
}

} // namespace aurore::editor
