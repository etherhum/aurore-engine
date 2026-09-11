#include <aurore/scene/component_serialization.hpp>

namespace aurore::ecs {

void to_json(nlohmann::json& j, const Transform& t) {
    j = nlohmann::json{
        {"position", {t.position.x, t.position.y, t.position.z}},
        {"rotation", {t.rotation.w, t.rotation.x, t.rotation.y, t.rotation.z}},
        {"scale", {t.scale.x, t.scale.y, t.scale.z}},
    };
}

void from_json(const nlohmann::json& j, Transform& t) {
    const auto& pos = j.at("position");
    t.position = {pos.at(0).get<float>(), pos.at(1).get<float>(), pos.at(2).get<float>()};

    const auto& rot = j.at("rotation");
    t.rotation = glm::quat(rot.at(0).get<float>(), rot.at(1).get<float>(), rot.at(2).get<float>(),
                           rot.at(3).get<float>());

    const auto& scale = j.at("scale");
    t.scale = {scale.at(0).get<float>(), scale.at(1).get<float>(), scale.at(2).get<float>()};
}

} // namespace aurore::ecs

namespace aurore::scene {

const std::vector<ComponentTypeEntry>& component_registry() {
    static const std::vector<ComponentTypeEntry> registry = {
        ComponentTypeEntry{
            .name = "Transform",
            .has = [](const ecs::Registry& registry, ecs::Entity entity) -> bool {
                return registry.has<ecs::Transform>(entity);
            },
            .save = [](const ecs::Registry& registry, ecs::Entity entity) -> nlohmann::json {
                nlohmann::json j;
                ecs::to_json(j, registry.get<ecs::Transform>(entity));
                return j;
            },
            .load =
                [](ecs::Registry& registry, ecs::Entity entity, const nlohmann::json& j) {
                    ecs::Transform transform{};
                    ecs::from_json(j, transform);
                    registry.emplace<ecs::Transform>(entity, transform);
                },
        },
    };
    return registry;
}

} // namespace aurore::scene
