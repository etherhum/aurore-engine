#include "display_world.hpp"

#include <aurore/ecs/components.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene/hierarchy_components.hpp>

#include <cstdint>
#include <functional>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace aurore::editor {

namespace {

// The local matrix of scene::propagate_world_transforms (translate, rotate, scale).
[[nodiscard]] core::Mat4 local_matrix(const ecs::Transform& transform) {
    core::Mat4 matrix{1.0F};
    matrix = glm::translate(matrix, transform.position);
    matrix *= glm::mat4_cast(transform.rotation);
    matrix = glm::scale(matrix, transform.scale);
    return matrix;
}

[[nodiscard]] bool same_transform(const ecs::Transform& a, const ecs::Transform& b) noexcept {
    return a.position == b.position && a.rotation == b.rotation && a.scale == b.scale;
}

} // namespace

std::size_t DisplayWorld::EntityHash::operator()(ecs::Entity entity) const noexcept {
    const auto packed = (static_cast<std::uint64_t>(entity.generation) << 32U) | entity.index;
    return std::hash<std::uint64_t>{}(packed);
}

const core::Mat4* DisplayWorld::find(ecs::Entity entity) const {
    const auto found = matrices_.find(entity);
    return found != matrices_.end() ? &found->second : nullptr;
}

void DisplayWorld::rebuild(ecs::Registry& registry, const simulation::DisplayPoses& poses,
                           float alpha) {
    matrices_.clear();
    if (poses.size() == 0) {
        return;
    }
    for (auto [entity, transform] : ecs::View<ecs::Transform>(registry)) {
        if (registry.has<scene::Parent>(entity)) {
            continue; // only roots move in Play (ADR-0013); children follow below
        }
        const ecs::Transform display = poses.transform(entity, transform, alpha);
        if (same_transform(display, transform)) {
            continue;
        }
        add_subtree(registry, entity, local_matrix(display));
    }
}

void DisplayWorld::add_subtree(ecs::Registry& registry, ecs::Entity entity,
                               const core::Mat4& world) {
    matrices_.insert_or_assign(entity, world);
    if (!registry.has<scene::Children>(entity)) {
        return;
    }
    for (const ecs::Entity child : registry.get<scene::Children>(entity).children) {
        if (!registry.has<ecs::Transform>(child)) {
            continue; // as propagate_world_transforms: nothing to compose
        }
        add_subtree(registry, child, world * local_matrix(registry.get<ecs::Transform>(child)));
    }
}

} // namespace aurore::editor
