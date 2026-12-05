#pragma once

// ImGui-free display transforms of Play (ADR-0030 section 5, 0033:T003): the world matrices the
// editor draws Play's moved roots and their descendants with while Play runs, recomposed from the
// blended display poses of simulation::DisplayPoses. Runtime-only and editor-local: the registry's
// Transform and WorldTransform keep the exact tick state, which picking, gizmos, framing, the
// Inspector, collider outlines, lights and Stop's restore keep using.

#include <aurore/core/math.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/simulation/display_poses.hpp>

#include <cstddef>
#include <unordered_map>

namespace aurore::editor {

class DisplayWorld final {
public:
    // The display world matrix of `entity`, nullptr when it draws with its WorldTransform.
    [[nodiscard]] const core::Mat4* find(ecs::Entity entity) const;

    // The entities that draw with a display matrix this frame (blended roots and descendants).
    [[nodiscard]] std::size_t size() const noexcept {
        return matrices_.size();
    }

    // Recomputes the overrides: for every root entity (a Transform and no Parent) whose display
    // Transform at `alpha` differs from its live Transform, the root's display matrix and, through
    // Children, every descendant's (parent display matrix times the child's local Transform, the
    // composition of scene::propagate_world_transforms). Nothing otherwise, so outside Play (empty
    // poses), while paused or after a Step (alpha 1) and on a snap every entity draws with its
    // WorldTransform. Only reads `registry` (non-const only because ecs::View needs it).
    void rebuild(ecs::Registry& registry, const simulation::DisplayPoses& poses, float alpha);

    void clear() noexcept {
        matrices_.clear();
    }

private:
    struct EntityHash {
        std::size_t operator()(ecs::Entity entity) const noexcept;
    };
    void add_subtree(ecs::Registry& registry, ecs::Entity entity, const core::Mat4& world);

    std::unordered_map<ecs::Entity, core::Mat4, EntityHash> matrices_;
};

} // namespace aurore::editor
