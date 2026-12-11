#include <aurore/assets/asset_id.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/scene/component_serialization.hpp>

#include <array>
#include <cmath>
#include <limits>
#include <string>
#include <utility>
#include <variant>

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
}

namespace {

using FloatResult = std::expected<float, std::string>;

FloatResult finite_float(const nlohmann::json& value, const char* key) {
    if (!value.is_number()) {
        return std::unexpected(std::string("\"") + key + "\" is not a number");
    }
    const double wide = value.get<double>();
    if (!std::isfinite(wide) ||
        std::fabs(wide) > static_cast<double>(std::numeric_limits<float>::max())) {
        return std::unexpected(std::string("\"") + key + "\" is not finite");
    }
    const auto number = static_cast<float>(wide);
    return number;
}

} // namespace

void to_json(nlohmann::json& j, const Light& light) {
    j = nlohmann::json{
        {"type", light.type == LightType::Point ? "point" : "directional"},
        {"color", {light.color[0], light.color[1], light.color[2]}},
        {"intensity", light.intensity},
        {"range", light.range},
        {"cast_shadows", light.cast_shadows},
    };
}

std::expected<Light, std::string> light_from_json(const nlohmann::json& j) {
    if (!j.is_object()) {
        return std::unexpected(std::string("not an object"));
    }

    LightType type = LightType::Directional;
    if (const auto it = j.find("type"); it != j.end()) {
        if (!it->is_string()) {
            return std::unexpected(std::string("\"type\" is not a string"));
        }
        const std::string& name = it->get_ref<const std::string&>();
        if (name == "point") {
            type = LightType::Point;
        } else if (name != "directional") {
            return std::unexpected("unknown light type \"" + name + "\"");
        }
    }
    Light light = default_light(type);

    if (const auto it = j.find("color"); it != j.end()) {
        if (!it->is_array() || it->size() != light.color.size()) {
            return std::unexpected(std::string("\"color\" is not three numbers"));
        }
        for (std::size_t channel = 0; channel < light.color.size(); ++channel) {
            const FloatResult value = finite_float((*it)[channel], "color");
            if (!value) {
                return std::unexpected(value.error());
            }
            if (*value < 0.0F) {
                return std::unexpected(std::string("\"color\" is negative"));
            }
            light.color[channel] = *value;
        }
    }
    if (const auto it = j.find("intensity"); it != j.end()) {
        const FloatResult value = finite_float(*it, "intensity");
        if (!value) {
            return std::unexpected(value.error());
        }
        if (*value < 0.0F) {
            return std::unexpected(std::string("\"intensity\" is negative"));
        }
        light.intensity = *value;
    }
    if (const auto it = j.find("range"); it != j.end()) {
        const FloatResult value = finite_float(*it, "range");
        if (!value) {
            return std::unexpected(value.error());
        }
        if (type == LightType::Point && *value <= 0.0F) {
            return std::unexpected(std::string("\"range\" is not positive for a point light"));
        }
        light.range = *value;
    }
    if (const auto it = j.find("cast_shadows"); it != j.end()) {
        if (!it->is_boolean()) {
            return std::unexpected(std::string("\"cast_shadows\" is not a boolean"));
        }
        light.cast_shadows = it->get<bool>();
    }
    return light;
}

void to_json(nlohmann::json& j, const MaterialRef& ref) {
    j = nlohmann::json{{"material", ref.material}};
}

std::expected<MaterialRef, std::string> material_ref_from_json(const nlohmann::json& j) {
    if (!j.is_object()) {
        return std::unexpected(std::string("not an object"));
    }
    const auto field = j.find("material");
    if (field == j.end()) {
        return std::unexpected(std::string("\"material\" is missing"));
    }
    if (!field->is_string()) {
        return std::unexpected(std::string("\"material\" is not a string"));
    }
    assets::AssetId id{};
    try {
        id = assets::AssetId::from_string(field->get<std::string>());
    } catch (const std::exception&) {
        return std::unexpected(std::string("\"material\" is not a canonical UUID"));
    }
    if (id.is_null()) {
        return std::unexpected(std::string("\"material\" is the null id"));
    }
    return MaterialRef{.material = id};
}

namespace {

std::expected<core::Vec3, std::string> vec3_from_json(const nlohmann::json& value,
                                                      const char* key) {
    if (!value.is_array() || value.size() != 3) {
        return std::unexpected(std::string("\"") + key + "\" is not three numbers");
    }
    std::array<float, 3> components{};
    for (std::size_t axis = 0; axis < components.size(); ++axis) {
        const FloatResult number = finite_float(value[axis], key);
        if (!number) {
            return std::unexpected(number.error());
        }
        components[axis] = *number;
    }
    return core::Vec3{components[0], components[1], components[2]};
}

// Reads an optional positive number (a dimension or a mass) into `out`; absent leaves the default.
std::expected<void, std::string> optional_positive(const nlohmann::json& j, const char* key,
                                                   float& out) {
    const auto it = j.find(key);
    if (it == j.end()) {
        return {};
    }
    const FloatResult value = finite_float(*it, key);
    if (!value) {
        return std::unexpected(value.error());
    }
    if (*value <= 0.0F) {
        return std::unexpected(std::string("\"") + key + "\" is not positive");
    }
    out = *value;
    return {};
}

const char* motion_type_name(physics::MotionType motion_type) noexcept {
    switch (motion_type) {
    case physics::MotionType::Static:
        return "static";
    case physics::MotionType::Kinematic:
        return "kinematic";
    case physics::MotionType::Dynamic:
        return "dynamic";
    }
    return "static";
}

} // namespace

void to_json(nlohmann::json& j, const RigidBody& rigid_body) {
    j = nlohmann::json{
        {"motion_type", motion_type_name(rigid_body.motion_type)},
        {"mass", rigid_body.mass},
        {"friction", rigid_body.friction},
        {"restitution", rigid_body.restitution},
    };
}

std::expected<RigidBody, std::string> rigid_body_from_json(const nlohmann::json& j) {
    if (!j.is_object()) {
        return std::unexpected(std::string("not an object"));
    }
    RigidBody rigid_body{};

    const auto motion = j.find("motion_type");
    if (motion == j.end()) {
        return std::unexpected(std::string("\"motion_type\" is missing"));
    }
    if (!motion->is_string()) {
        return std::unexpected(std::string("\"motion_type\" is not a string"));
    }
    const std::string& name = motion->get_ref<const std::string&>();
    if (name == "static") {
        rigid_body.motion_type = physics::MotionType::Static;
    } else if (name == "kinematic") {
        rigid_body.motion_type = physics::MotionType::Kinematic;
    } else if (name == "dynamic") {
        rigid_body.motion_type = physics::MotionType::Dynamic;
    } else {
        return std::unexpected("unknown motion type \"" + name + "\"");
    }

    if (auto mass = optional_positive(j, "mass", rigid_body.mass); !mass) {
        return std::unexpected(mass.error());
    }
    if (const auto it = j.find("friction"); it != j.end()) {
        const FloatResult value = finite_float(*it, "friction");
        if (!value) {
            return std::unexpected(value.error());
        }
        if (*value < 0.0F) {
            return std::unexpected(std::string("\"friction\" is negative"));
        }
        rigid_body.friction = *value;
    }
    if (const auto it = j.find("restitution"); it != j.end()) {
        const FloatResult value = finite_float(*it, "restitution");
        if (!value) {
            return std::unexpected(value.error());
        }
        if (*value < 0.0F || *value > 1.0F) {
            return std::unexpected(std::string("\"restitution\" is outside [0, 1]"));
        }
        rigid_body.restitution = *value;
    }
    return rigid_body;
}

void to_json(nlohmann::json& j, const Collider& collider) {
    j = nlohmann::json{{"center", {collider.center.x, collider.center.y, collider.center.z}}};
    if (const auto* box = std::get_if<physics::BoxShape>(&collider.shape)) {
        j["shape"] = "box";
        j["half_extents"] = {box->half_extents.x, box->half_extents.y, box->half_extents.z};
    } else {
        j["shape"] = "sphere";
        j["radius"] = std::get<physics::SphereShape>(collider.shape).radius;
    }
}

std::expected<Collider, std::string> collider_from_json(const nlohmann::json& j) {
    if (!j.is_object()) {
        return std::unexpected(std::string("not an object"));
    }
    Collider collider{};

    if (const auto it = j.find("center"); it != j.end()) {
        const auto center = vec3_from_json(*it, "center");
        if (!center) {
            return std::unexpected(center.error());
        }
        collider.center = *center;
    }

    const auto shape = j.find("shape");
    if (shape == j.end()) {
        return std::unexpected(std::string("\"shape\" is missing"));
    }
    if (!shape->is_string()) {
        return std::unexpected(std::string("\"shape\" is not a string"));
    }
    const std::string& name = shape->get_ref<const std::string&>();
    if (name == "box") {
        physics::BoxShape box{};
        if (const auto it = j.find("half_extents"); it != j.end()) {
            const auto extents = vec3_from_json(*it, "half_extents");
            if (!extents) {
                return std::unexpected(extents.error());
            }
            if (extents->x <= 0.0F || extents->y <= 0.0F || extents->z <= 0.0F) {
                return std::unexpected(std::string("\"half_extents\" is not positive"));
            }
            box.half_extents = *extents;
        }
        collider.shape = box;
    } else if (name == "sphere") {
        physics::SphereShape sphere{};
        if (auto radius = optional_positive(j, "radius", sphere.radius); !radius) {
            return std::unexpected(radius.error());
        }
        collider.shape = sphere;
    } else {
        return std::unexpected("unknown collider shape \"" + name + "\"");
    }
    return collider;
}

void to_json(nlohmann::json& j, const CharacterController& controller) {
    j = nlohmann::json{
        {"radius", controller.radius},
        {"height", controller.height},
        {"walk_speed", controller.walk_speed},
        {"jump_height", controller.jump_height},
        {"max_slope_degrees", controller.max_slope_degrees},
        {"step_height", controller.step_height},
    };
}

std::expected<CharacterController, std::string>
character_controller_from_json(const nlohmann::json& j) {
    if (!j.is_object()) {
        return std::unexpected(std::string("not an object"));
    }
    CharacterController controller{};
    const std::array<std::pair<const char*, float*>, 6> fields{{
        {"radius", &controller.radius},
        {"height", &controller.height},
        {"walk_speed", &controller.walk_speed},
        {"jump_height", &controller.jump_height},
        {"max_slope_degrees", &controller.max_slope_degrees},
        {"step_height", &controller.step_height},
    }};
    for (const auto& [key, out] : fields) {
        if (const auto it = j.find(key); it != j.end()) {
            const FloatResult value = finite_float(*it, key);
            if (!value) {
                return std::unexpected(value.error());
            }
            *out = *value;
        }
    }
    if (controller.radius <= 0.0F) {
        return std::unexpected(std::string("\"radius\" is not positive"));
    }
    if (controller.height < 2.0F * controller.radius) {
        return std::unexpected(std::string("\"height\" is less than twice the radius"));
    }
    if (controller.walk_speed < 0.0F || controller.walk_speed > kMaxCharacterWalkSpeed) {
        return std::unexpected("\"walk_speed\" is outside [0, " +
                               std::to_string(static_cast<int>(kMaxCharacterWalkSpeed)) + "]");
    }
    if (controller.jump_height < 0.0F) {
        return std::unexpected(std::string("\"jump_height\" is negative"));
    }
    if (controller.max_slope_degrees <= 0.0F || controller.max_slope_degrees >= 90.0F) {
        return std::unexpected(std::string("\"max_slope_degrees\" is outside (0, 90)"));
    }
    if (controller.step_height < 0.0F) {
        return std::unexpected(std::string("\"step_height\" is negative"));
    }
    return controller;
}

void to_json(nlohmann::json& j, const Camera& camera) {
    j = nlohmann::json{
        {"fov_degrees", camera.fov_degrees},
        {"near", camera.near_plane},
        {"far", camera.far_plane},
        {"distance", camera.distance},
        {"pivot_height", camera.pivot_height},
        {"min_pitch_degrees", camera.min_pitch_degrees},
        {"max_pitch_degrees", camera.max_pitch_degrees},
        {"sensitivity", camera.sensitivity},
        {"follow_damping", camera.follow_damping},
        {"collision_radius", camera.collision_radius},
    };
}

std::expected<Camera, std::string> camera_from_json(const nlohmann::json& j) {
    if (!j.is_object()) {
        return std::unexpected(std::string("not an object"));
    }
    Camera camera{};
    const std::array<std::pair<const char*, float*>, 10> fields{{
        {"fov_degrees", &camera.fov_degrees},
        {"near", &camera.near_plane},
        {"far", &camera.far_plane},
        {"distance", &camera.distance},
        {"pivot_height", &camera.pivot_height},
        {"min_pitch_degrees", &camera.min_pitch_degrees},
        {"max_pitch_degrees", &camera.max_pitch_degrees},
        {"sensitivity", &camera.sensitivity},
        {"follow_damping", &camera.follow_damping},
        {"collision_radius", &camera.collision_radius},
    }};
    for (const auto& [key, out] : fields) {
        if (const auto it = j.find(key); it != j.end()) {
            const FloatResult value = finite_float(*it, key);
            if (!value) {
                return std::unexpected(value.error());
            }
            *out = *value;
        }
    }
    if (camera.fov_degrees < kMinCameraFovDegrees || camera.fov_degrees > kMaxCameraFovDegrees) {
        return std::unexpected(std::string("\"fov_degrees\" is outside [10, 170]"));
    }
    if (camera.near_plane <= 0.0F) {
        return std::unexpected(std::string("\"near\" is not positive"));
    }
    if (camera.far_plane <= camera.near_plane) {
        return std::unexpected(std::string("\"far\" is not greater than \"near\""));
    }
    if (camera.distance < kMinCameraDistance || camera.distance > kMaxCameraDistance) {
        return std::unexpected(std::string("\"distance\" is outside [0.5, 20]"));
    }
    if (camera.pivot_height < 0.0F || camera.pivot_height > kMaxCameraPivotHeight) {
        return std::unexpected(std::string("\"pivot_height\" is outside [0, 5]"));
    }
    if (camera.min_pitch_degrees < -kMaxCameraPitchDegrees) {
        return std::unexpected(std::string("\"min_pitch_degrees\" is below -89"));
    }
    if (camera.max_pitch_degrees > kMaxCameraPitchDegrees) {
        return std::unexpected(std::string("\"max_pitch_degrees\" is above 89"));
    }
    if (camera.min_pitch_degrees >= camera.max_pitch_degrees) {
        return std::unexpected(
            std::string("\"min_pitch_degrees\" is not less than \"max_pitch_degrees\""));
    }
    if (camera.sensitivity <= 0.0F || camera.sensitivity > kMaxCameraSensitivity) {
        return std::unexpected(std::string("\"sensitivity\" is outside (0, 0.05]"));
    }
    if (camera.follow_damping < 0.0F || camera.follow_damping > kMaxCameraFollowDamping) {
        return std::unexpected(std::string("\"follow_damping\" is outside [0, 2]"));
    }
    if (camera.collision_radius <= 0.0F || camera.collision_radius > kMaxCameraCollisionRadius) {
        return std::unexpected(std::string("\"collision_radius\" is outside (0, 1]"));
    }
    return camera;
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
        // Optional, additive entry (ADR-0020 section 5 / ADR-0009 amendment): scene version
        // stays 1 and an older file simply has no "Light". Loading is tolerant like Name: one
        // unusable value logs one warning and the entity loads without the component, so a bad
        // light never fails a scene load or aborts an undo replay.
        ComponentTypeEntry{
            .name = "Light",
            .has = [](const ecs::Registry& registry, ecs::Entity entity) -> bool {
                return registry.has<ecs::Light>(entity);
            },
            .save = [](const ecs::Registry& registry, ecs::Entity entity) -> nlohmann::json {
                nlohmann::json j;
                ecs::to_json(j, registry.get<ecs::Light>(entity));
                return j;
            },
            .load =
                [](ecs::Registry& registry, ecs::Entity entity, const nlohmann::json& j) {
                    const std::expected<ecs::Light, std::string> light = ecs::light_from_json(j);
                    if (!light) {
                        AURORE_LOG_WARN("Scene",
                                        "Ignoring unusable Light on entity {}: {}; the entity "
                                        "loads without a light",
                                        entity.index, light.error());
                        return;
                    }
                    registry.emplace<ecs::Light>(entity, *light);
                },
        },
        // Optional, additive entry (ADR-0021 section 6 / ADR-0009 amendment): scene version
        // stays 1, an older file has no "MaterialRef" and an older binary ignores it. Loading is
        // tolerant like Light: one unusable value logs one warning and the entity loads without
        // the component. Only the stable asset id is saved; whether it resolves is the
        // editor's concern at load time (an unresolved id is kept and re-saved unchanged).
        ComponentTypeEntry{
            .name = "MaterialRef",
            .has = [](const ecs::Registry& registry, ecs::Entity entity) -> bool {
                return registry.has<ecs::MaterialRef>(entity);
            },
            .save = [](const ecs::Registry& registry, ecs::Entity entity) -> nlohmann::json {
                nlohmann::json j;
                ecs::to_json(j, registry.get<ecs::MaterialRef>(entity));
                return j;
            },
            .load =
                [](ecs::Registry& registry, ecs::Entity entity, const nlohmann::json& j) {
                    const std::expected<ecs::MaterialRef, std::string> ref =
                        ecs::material_ref_from_json(j);
                    if (!ref) {
                        AURORE_LOG_WARN("Scene",
                                        "Ignoring unusable MaterialRef on entity {}: {}; the "
                                        "entity loads without a material reference",
                                        entity.index, ref.error());
                        return;
                    }
                    registry.emplace<ecs::MaterialRef>(entity, *ref);
                },
        },
        // Optional, additive entries (ADR-0025 section 2 / ADR-0009 amendment): scene version
        // stays 1 and an older file has neither key. Loading is tolerant like Light: one unusable
        // value logs one warning and the entity loads without that component. No runtime body id
        // is ever written (ADR-0013).
        ComponentTypeEntry{
            .name = "RigidBody",
            .has = [](const ecs::Registry& registry, ecs::Entity entity) -> bool {
                return registry.has<ecs::RigidBody>(entity);
            },
            .save = [](const ecs::Registry& registry, ecs::Entity entity) -> nlohmann::json {
                nlohmann::json j;
                ecs::to_json(j, registry.get<ecs::RigidBody>(entity));
                return j;
            },
            .load =
                [](ecs::Registry& registry, ecs::Entity entity, const nlohmann::json& j) {
                    const std::expected<ecs::RigidBody, std::string> rigid_body =
                        ecs::rigid_body_from_json(j);
                    if (!rigid_body) {
                        AURORE_LOG_WARN("Scene",
                                        "Ignoring unusable RigidBody on entity {}: {}; the "
                                        "entity loads without a rigid body",
                                        entity.index, rigid_body.error());
                        return;
                    }
                    registry.emplace<ecs::RigidBody>(entity, *rigid_body);
                },
        },
        ComponentTypeEntry{
            .name = "Collider",
            .has = [](const ecs::Registry& registry, ecs::Entity entity) -> bool {
                return registry.has<ecs::Collider>(entity);
            },
            .save = [](const ecs::Registry& registry, ecs::Entity entity) -> nlohmann::json {
                nlohmann::json j;
                ecs::to_json(j, registry.get<ecs::Collider>(entity));
                return j;
            },
            .load =
                [](ecs::Registry& registry, ecs::Entity entity, const nlohmann::json& j) {
                    const std::expected<ecs::Collider, std::string> collider =
                        ecs::collider_from_json(j);
                    if (!collider) {
                        AURORE_LOG_WARN("Scene",
                                        "Ignoring unusable Collider on entity {}: {}; the "
                                        "entity loads without a collider",
                                        entity.index, collider.error());
                        return;
                    }
                    registry.emplace<ecs::Collider>(entity, *collider);
                },
        },
        // Optional, additive entry (ADR-0028 section 4, amending ADR-0025 section 2 and ADR-0009):
        // scene version stays 1, absent keys take the defaults and an unusable value logs one
        // warning and the entity loads without the component. No runtime character id is written.
        ComponentTypeEntry{
            .name = "CharacterController",
            .has = [](const ecs::Registry& registry, ecs::Entity entity) -> bool {
                return registry.has<ecs::CharacterController>(entity);
            },
            .save = [](const ecs::Registry& registry, ecs::Entity entity) -> nlohmann::json {
                nlohmann::json j;
                ecs::to_json(j, registry.get<ecs::CharacterController>(entity));
                return j;
            },
            .load =
                [](ecs::Registry& registry, ecs::Entity entity, const nlohmann::json& j) {
                    const std::expected<ecs::CharacterController, std::string> controller =
                        ecs::character_controller_from_json(j);
                    if (!controller) {
                        AURORE_LOG_WARN("Scene",
                                        "Ignoring unusable CharacterController on entity {}: {}; "
                                        "the entity loads without a character controller",
                                        entity.index, controller.error());
                        return;
                    }
                    registry.emplace<ecs::CharacterController>(entity, *controller);
                },
        },
        // Optional, additive entry (ADR-0029 section 1, amending ADR-0025 section 2 and ADR-0009):
        // scene version stays 1, absent keys take the defaults and an unusable value logs one
        // warning and the entity loads without the component. No runtime camera state is written.
        ComponentTypeEntry{
            .name = "Camera",
            .has = [](const ecs::Registry& registry, ecs::Entity entity) -> bool {
                return registry.has<ecs::Camera>(entity);
            },
            .save = [](const ecs::Registry& registry, ecs::Entity entity) -> nlohmann::json {
                nlohmann::json j;
                ecs::to_json(j, registry.get<ecs::Camera>(entity));
                return j;
            },
            .load =
                [](ecs::Registry& registry, ecs::Entity entity, const nlohmann::json& j) {
                    const std::expected<ecs::Camera, std::string> camera = ecs::camera_from_json(j);
                    if (!camera) {
                        AURORE_LOG_WARN("Scene",
                                        "Ignoring unusable Camera on entity {}: {}; the entity "
                                        "loads without a camera",
                                        entity.index, camera.error());
                        return;
                    }
                    registry.emplace<ecs::Camera>(entity, *camera);
                },
        },
        // Optional, additive entry of scene format version 4 (ADR-0035 section 5, 0037:T001). The
        // registry carries the in-memory form with binary data; Scene::save/load convert it to and
        // from the sidecar files. An unusable value logs one warning and the entity loads without
        // the terrain.
        ComponentTypeEntry{
            .name = "Terrain",
            .has = [](const ecs::Registry& registry, ecs::Entity entity) -> bool {
                return registry.has<ecs::Terrain>(entity);
            },
            .save = [](const ecs::Registry& registry, ecs::Entity entity) -> nlohmann::json {
                nlohmann::json j;
                ecs::to_json(j, registry.get<ecs::Terrain>(entity));
                return j;
            },
            .load =
                [](ecs::Registry& registry, ecs::Entity entity, const nlohmann::json& j) {
                    std::expected<ecs::Terrain, std::string> terrain = ecs::terrain_from_json(j);
                    if (!terrain) {
                        AURORE_LOG_WARN("Scene",
                                        "Ignoring unusable Terrain on entity {}: {}; the entity "
                                        "loads without a terrain",
                                        entity.index, terrain.error());
                        return;
                    }
                    registry.emplace<ecs::Terrain>(entity, std::move(*terrain));
                },
        },
        // Optional, additive entry of scene format version 5 (ADR-0037 section 7, 0038:T002),
        // carried like the terrain's: binary instances in memory, the `.veg` sidecar on disk. An
        // unusable value logs one warning and the entity loads without the vegetation.
        ComponentTypeEntry{
            .name = "Vegetation",
            .has = [](const ecs::Registry& registry, ecs::Entity entity) -> bool {
                return registry.has<ecs::Vegetation>(entity);
            },
            .save = [](const ecs::Registry& registry, ecs::Entity entity) -> nlohmann::json {
                nlohmann::json j;
                ecs::to_json(j, registry.get<ecs::Vegetation>(entity));
                return j;
            },
            .load =
                [](ecs::Registry& registry, ecs::Entity entity, const nlohmann::json& j) {
                    std::expected<ecs::Vegetation, std::string> vegetation =
                        ecs::vegetation_from_json(j);
                    if (!vegetation) {
                        AURORE_LOG_WARN("Scene",
                                        "Ignoring unusable Vegetation on entity {}: {}; the "
                                        "entity loads without vegetation",
                                        entity.index, vegetation.error());
                        return;
                    }
                    registry.emplace<ecs::Vegetation>(entity, std::move(*vegetation));
                },
        },
    };
    return registry;
}

} // namespace aurore::scene
