#pragma once

#include <aurore/ecs/entity.hpp>

#include <vector>

namespace aurore::scene {

// The scene graph's hierarchy components (M11, spec 0011 R1). Plain
// data, no behavior - Scene owns the invariant-maintenance logic
// (set_parent/clear_parent), mirroring engine/ecs's existing
// Transform/MeshRenderer convention of plain-struct components with no
// self-contained logic.
//
// Both components are always kept mutually consistent by Scene - never
// mutate Parent/Children directly (spec.md R1). A child in a parent's
// Children list always has that Parent, and vice versa; an entity with
// no Parent component is a root.
struct Parent {
    ecs::Entity parent;
};

struct Children {
    std::vector<ecs::Entity> children;
};

} // namespace aurore::scene
