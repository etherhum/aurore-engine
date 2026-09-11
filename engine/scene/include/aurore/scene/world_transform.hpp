#pragma once

#include <aurore/core/math.hpp>
#include <aurore/ecs/registry.hpp>

namespace aurore::scene {

// Computed world-space transform (M11, spec 0011 R2). Written once per
// frame by propagate_world_transforms() - never authored/serialized
// directly (Transform, the parent-relative local transform, is the
// authored/serialized source of truth; see component_serialization.hpp).
struct WorldTransform {
    core::Mat4 matrix{1.0F}; // identity by default
};

// Walks the scene hierarchy from every root entity (an entity with a
// Transform but no Parent component) down through Children, composing
// `parent_world * child_local` at each step and writing/overwriting
// every visited entity's WorldTransform (R2). Recomputes every
// entity's WorldTransform unconditionally each call - no dirty-flag/
// change-detection optimization in this first cut (plan.md's "System
// integration").
//
// An ordinary function, not a new engine abstraction - call once per
// frame before any render-sync step that reads WorldTransform.
void propagate_world_transforms(ecs::Registry& registry);

} // namespace aurore::scene
