#include <aurore/assets/asset_id.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/scene/component_serialization.hpp>

#include <string>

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

void to_json(nlohmann::json& j, const MeshRenderer& mesh_renderer) {
    j = nlohmann::json{
        {"mesh", mesh_renderer.mesh},
        {"first_index", mesh_renderer.first_index},
    };
}

void from_json(const nlohmann::json& j, MeshRenderer& mesh_renderer) {
    j.at("mesh").get_to(mesh_renderer.mesh);
    j.at("first_index").get_to(mesh_renderer.first_index);
    mesh_renderer.material = nullptr; // never serialized - see header comment.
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
        ComponentTypeEntry{
            .name = "MeshRenderer",
            .has = [](const ecs::Registry& registry, ecs::Entity entity) -> bool {
                return registry.has<ecs::MeshRenderer>(entity);
            },
            .save = [](const ecs::Registry& registry, ecs::Entity entity) -> nlohmann::json {
                nlohmann::json j;
                ecs::to_json(j, registry.get<ecs::MeshRenderer>(entity));
                return j;
            },
            .load =
                [](ecs::Registry& registry, ecs::Entity entity, const nlohmann::json& j) {
                    ecs::MeshRenderer mesh_renderer{};
                    ecs::from_json(j, mesh_renderer);
                    registry.emplace<ecs::MeshRenderer>(entity, mesh_renderer);
                },
        },
        // Optional, additive entry (ADR-0018 section 1 / ADR-0009 amendment): scene
        // version stays 1. Saved normalized so a file never carries text the loader
        // would reject; loaded through the same ecs::normalize_name, and a value that
        // is not a string or normalizes to empty leaves the entity unnamed (a warning,
        // never a load error - names are display data, not identity).
        ComponentTypeEntry{
            .name = "Name",
            .has = [](const ecs::Registry& registry, ecs::Entity entity) -> bool {
                return registry.has<ecs::Name>(entity);
            },
            .save = [](const ecs::Registry& registry, ecs::Entity entity) -> nlohmann::json {
                return ecs::normalize_name(registry.get<ecs::Name>(entity).value);
            },
            .load =
                [](ecs::Registry& registry, ecs::Entity entity, const nlohmann::json& j) {
                    if (!j.is_string()) {
                        AURORE_LOG_WARN("Scene",
                                        "Ignoring non-string Name component; entity {} "
                                        "left unnamed",
                                        entity.index);
                        return;
                    }
                    const std::string& raw = j.get_ref<const std::string&>();
                    std::string normalized = ecs::normalize_name(raw);
                    if (normalized.empty()) {
                        if (!raw.empty()) {
                            AURORE_LOG_WARN("Scene",
                                            "Rejected invalid Name for entity {}; left "
                                            "unnamed",
                                            entity.index);
                        }
                        return;
                    }
                    if (normalized != raw) {
                        AURORE_LOG_WARN("Scene", "Normalized Name for entity {}", entity.index);
                    }
                    registry.emplace<ecs::Name>(entity, ecs::Name{.value = std::move(normalized)});
                },
        },
    };
    return registry;
}

} // namespace aurore::scene
