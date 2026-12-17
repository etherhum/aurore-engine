#include <aurore/world/hierarchy_components.hpp>

#include <algorithm>
#include <cassert>

namespace aurore::world {
namespace {
// Removes `child` from `parent`'s Children list, if `parent` is
// still valid and has a Children component. Tolerates a stale/
// already-destroyed parent gracefully (no-op) rather than
// asserting, since clear_parent/set_parent's re-parenting path can
// legitimately be called after the old parent itself was destroyed
// elsewhere.
void remove_from_parents_children(ecs::Registry& registry, ecs::Entity child, ecs::Entity parent) {
    if (!registry.valid(parent) || !registry.has<Children>(parent)) {
        return;
    }
    auto& siblings = registry.get<Children>(parent).children;
    std::erase(siblings, child);
}

} // namespace

void set_parent(ecs::Registry& registry, ecs::Entity child, ecs::Entity parent) {
    assert(registry.valid(child) && "Scene::set_parent: invalid child entity");
    assert(registry.valid(parent) && "Scene::set_parent: invalid parent entity");
    assert(child != parent && "Scene::set_parent: an entity cannot be its own parent");

    if (registry.has<Parent>(child)) {
        remove_from_parents_children(registry, child, registry.get<Parent>(child).parent);
    }

    registry.emplace<Parent>(child, Parent{.parent = parent});

    if (!registry.has<Children>(parent)) {
        registry.emplace<Children>(parent);
    }
    registry.get<Children>(parent).children.push_back(child);
}

// Detaches `child` from its current parent (if any), making it a
// root entity. No-op if `child` has no Parent.
void clear_parent(ecs::Registry& registry, ecs::Entity child) {
    assert(registry.valid(child) && "Scene::clear_parent: invalid child entity");

    if (!registry.has<Parent>(child)) {
        return;
    }

    remove_from_parents_children(registry, child, registry.get<Parent>(child).parent);
    registry.remove<Parent>(child);
}

} // namespace aurore::world
