#include <aurore/ecs/components.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene/hierarchy_components.hpp>
#include <aurore/scene/world_transform.hpp>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace aurore::scene {

namespace {

[[nodiscard]] core::Mat4 local_matrix(const ecs::Transform& transform) {
    core::Mat4 matrix{1.0F};
    matrix = glm::translate(matrix, transform.position);
    matrix *= glm::mat4_cast(transform.rotation);
    matrix = glm::scale(matrix, transform.scale);
    return matrix;
}

void propagate_children(ecs::Registry& registry, const std::vector<ecs::Entity>& children,
                        const core::Mat4& parent_world) {
    for (ecs::Entity child : children) {
        if (!registry.has<ecs::Transform>(child)) {
            continue; // no local transform to compose - nothing to propagate for this entity.
        }

        const core::Mat4 world = parent_world * local_matrix(registry.get<ecs::Transform>(child));
        registry.emplace<WorldTransform>(child, WorldTransform{.matrix = world});

        if (registry.has<Children>(child)) {
            propagate_children(registry, registry.get<Children>(child).children, world);
        }
    }
}

} // namespace

void propagate_world_transforms(ecs::Registry& registry) {
    for (auto [entity, transform] : ecs::View<ecs::Transform>(registry)) {
        if (registry.has<Parent>(entity)) {
            continue; // not a root - reached via its ancestor's traversal instead.
        }

        const core::Mat4 world = local_matrix(transform);
        registry.emplace<WorldTransform>(entity, WorldTransform{.matrix = world});

        if (registry.has<Children>(entity)) {
            propagate_children(registry, registry.get<Children>(entity).children, world);
        }
    }
}

} // namespace aurore::scene
