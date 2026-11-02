#include "demo_scene.hpp"

#include <aurore/ecs/components.hpp>
#include <aurore/ecs/view.hpp>

#include <vector>

#include "demo_color.hpp"
#include "entity_name.hpp"
#include "entity_ops.hpp"

namespace aurore::editor {

namespace {

// Entities are collected first: emplacing components while a View iterates would invalidate it.
template <typename Component> std::vector<ecs::Entity> entities_with(ecs::Registry& registry) {
    std::vector<ecs::Entity> entities;
    for (const auto& [entity, component] : ecs::View<Component>(registry)) {
        static_cast<void>(component);
        entities.push_back(entity);
    }
    return entities;
}

} // namespace

void attach_default_renderables(ecs::Registry& registry, assets::AssetId cube_mesh) {
    for (const ecs::Entity entity : entities_with<ecs::Transform>(registry)) {
        if (!registry.has<ecs::MeshRenderer>(entity)) {
            registry.emplace<ecs::MeshRenderer>(entity, ecs::MeshRenderer{
                                                            .mesh = cube_mesh,
                                                            .first_index = 0,
                                                            .material = nullptr,
                                                        });
        }
        if (!registry.has<DemoColor>(entity)) {
            registry.emplace<DemoColor>(entity, kDefaultDemoColor);
        }
    }
}

void attach_demo_colors(ecs::Registry& registry) {
    for (const ecs::Entity entity : entities_with<ecs::MeshRenderer>(registry)) {
        if (!registry.has<DemoColor>(entity)) {
            registry.emplace<DemoColor>(entity, kDefaultDemoColor);
        }
    }
}

ecs::Entity create_demo_sun(scene::Scene& current_scene) {
    ecs::Registry& registry = current_scene.registry();
    const ecs::Entity sun =
        create_light(current_scene, ecs::kNullEntity, ecs::LightType::Directional);
    static_cast<void>(set_entity_name(registry, sun, "Sun"));
    registry.get<ecs::Light>(sun).intensity = kDemoSunIntensity;
    return sun;
}

} // namespace aurore::editor
