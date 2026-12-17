#pragma once

#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>

#include <vector>

namespace aurore::world {

// Parent and Children form a bidirectional relation (M11, spec 0011 R1).
// Use set_parent and clear_parent to update both sides. A root has no Parent.
struct Parent {
    ecs::Entity parent;
};

struct Children {
    std::vector<ecs::Entity> children;
};

void set_parent(ecs::Registry& registry, ecs::Entity child, ecs::Entity parent);
void clear_parent(ecs::Registry& registry, ecs::Entity child);

} // namespace aurore::world
