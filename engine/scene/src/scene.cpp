#include <aurore/core/logging.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene/component_serialization.hpp>
#include <aurore/scene/scene.hpp>
#include <aurore/scene/scene_migration.hpp>

#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <utility>

namespace aurore::scene {

// Persists every entity that has at least one registered serializable
// component (the registered ones: Transform, MeshRenderer, Name, Light, MaterialRef, RigidBody
// and Collider; no runtime pointer, slot, index or body id is serialized). Entities with
// no serializable component (e.g. a bare, component-less entity) are
// not part of the saved file - there would be nothing meaningful to
// reconstruct for them on load anyway.
void Scene::save(const std::filesystem::path& path) {
    // File-local sequential IDs (research.md Question 5) - assigned in
    // whatever order the Transform pool happens to iterate; order is
    // not semantically meaningful, only referenced-by-id matters.
    std::vector<ecs::Entity> entities;
    for (auto [entity, transform] : ecs::View<ecs::Transform>(registry_)) {
        (void)transform;
        entities.push_back(entity);
    }

    nlohmann::json root;
    root["version"] = kSceneFileVersion;
    nlohmann::json json_entities = nlohmann::json::array();

    for (std::size_t i = 0; i < entities.size(); ++i) {
        const ecs::Entity entity = entities[i];
        nlohmann::json entity_json;
        entity_json["id"] = static_cast<std::uint32_t>(i);
        entity_json["parent_ref"] = nullptr;

        if (registry_.has<Parent>(entity)) {
            const ecs::Entity parent = registry_.get<Parent>(entity).parent;
            const auto it = std::find(entities.begin(), entities.end(), parent);
            if (it != entities.end()) {
                entity_json["parent_ref"] =
                    static_cast<std::uint32_t>(std::distance(entities.begin(), it));
            }
            // else: parent has no serializable component of its own (an
            // edge case this milestone's Transform-only-hierarchy proof
            // does not exercise) - the child is saved as a root instead
            // of referencing an unwritten parent.
        }

        nlohmann::json components_json = nlohmann::json::object();
        for (const auto& entry : component_registry()) {
            if (entry.has(registry_, entity)) {
                components_json[entry.name] = entry.save(registry_, entity);
            }
        }
        entity_json["components"] = std::move(components_json);

        json_entities.push_back(std::move(entity_json));
    }

    root["entities"] = std::move(json_entities);
    // Written only when the scene has one (ADR-0023 section 6).
    if (environment_.has_value()) {
        root["environment"] = environment_settings_to_json(*environment_);
    }
    // The exposure is always written; the sky only when the scene has one (ADR-0033 section 6).
    root["exposure"] = exposure_settings_to_json(exposure_);
    if (sky_.has_value()) {
        root["sky"] = sky_settings_to_json(*sky_);
    }
    // The fog only when the scene has one (ADR-0034 section 7).
    if (fog_.has_value()) {
        root["fog"] = fog_settings_to_json(*fog_);
    }

    std::ofstream file(path);
    if (!file.is_open()) {
        AURORE_LOG_FATAL("Scene", "Failed to open file for writing: {}", path.string());
        throw std::runtime_error("Scene::save: failed to open file for writing: " + path.string());
    }
    file << root.dump(2);
}

void Scene::load(const std::filesystem::path& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        AURORE_LOG_FATAL("Scene", "Failed to open file for reading: {}", path.string());
        throw std::runtime_error("Scene::load: failed to open file for reading: " + path.string());
    }

    nlohmann::json root;
    file >> root;

    // Versions 1 to 3 load; older versions are migrated in memory first (ADR-0033 section 6,
    // ADR-0034 section 7). The
    // refusal is thrown after the handler, not from inside it: a new exception thrown from a
    // catch block trips clang-cl's AddressSanitizer string annotations on destruction.
    std::string version_error;
    try {
        const bool migrated = root.is_object() && root.contains("version") &&
                              root.at("version").is_number_integer() &&
                              root.at("version").get<int>() < kSceneFileVersion;
        root = migrate_scene_document(std::move(root));
        if (migrated) {
            AURORE_LOG_INFO("Scene", "Migrated {} to scene format version {}", path.string(),
                            kSceneFileVersion);
        }
    } catch (const std::invalid_argument& error) {
        version_error = error.what();
    }
    if (!version_error.empty()) {
        AURORE_LOG_FATAL("Scene", "Unsupported scene file version in: {} ({})", path.string(),
                         version_error);
        throw std::runtime_error("Scene::load: unsupported scene file version: " + path.string());
    }

    const auto& json_entities = root.at("entities");

    // The optional scene-level environment: an absent key means none, a malformed value is one
    // warning and none (the rest of the scene loads). The asset is not resolved here.
    environment_.reset();
    if (const auto entry = root.find("environment"); entry != root.end()) {
        EnvironmentParse parsed = environment_settings_from_json(*entry);
        if (parsed.settings.has_value()) {
            environment_ = parsed.settings;
        } else {
            AURORE_LOG_WARN("Scene", "Ignoring the environment entry of {}: {}", path.string(),
                            parsed.error);
        }
    }

    // The exposure and the sky (ADR-0033 section 6): absent or malformed (one warning) means the
    // default exposure and no sky.
    exposure_ = ExposureSettings{};
    if (const auto entry = root.find("exposure"); entry != root.end()) {
        ExposureParse parsed = exposure_settings_from_json(*entry);
        if (parsed.settings.has_value()) {
            exposure_ = *parsed.settings;
        } else {
            AURORE_LOG_WARN("Scene", "Ignoring the exposure entry of {}: {}", path.string(),
                            parsed.error);
        }
    }
    sky_.reset();
    if (const auto entry = root.find("sky"); entry != root.end()) {
        SkyParse parsed = sky_settings_from_json(*entry);
        if (parsed.settings.has_value()) {
            sky_ = parsed.settings;
        } else {
            AURORE_LOG_WARN("Scene", "Ignoring the sky entry of {}: {}", path.string(),
                            parsed.error);
        }
    }
    // The fog (ADR-0034 section 7): absent or malformed (one warning) means no fog.
    fog_.reset();
    if (const auto entry = root.find("fog"); entry != root.end()) {
        FogParse parsed = fog_settings_from_json(*entry);
        if (parsed.settings.has_value()) {
            fog_ = parsed.settings;
        } else {
            AURORE_LOG_WARN("Scene", "Ignoring the fog entry of {}: {}", path.string(),
                            parsed.error);
        }
    }

    // First pass: create one fresh Entity per array entry (via the live
    // Registry - whatever indices/generations it happens to assign),
    // validating file-local ids are the expected contiguous 0..N-1
    // sequence (research.md Question 5) - a malformed id sequence is a
    // load error, not silently tolerated.
    std::vector<ecs::Entity> entities(json_entities.size());
    for (std::size_t i = 0; i < json_entities.size(); ++i) {
        const std::uint32_t id = json_entities.at(i).at("id").get<std::uint32_t>();
        if (id != static_cast<std::uint32_t>(i)) {
            AURORE_LOG_FATAL("Scene", "Non-contiguous entity id ({}) at array position {} in: {}",
                             id, i, path.string());
            throw std::runtime_error("Scene::load: non-contiguous entity id in: " + path.string());
        }
        entities[i] = registry_.create();
    }

    // Second pass: apply components, then hierarchy (parent_ref may
    // point to an entity later in the array - the schema does not
    // require parents to be written before children).
    for (std::size_t i = 0; i < json_entities.size(); ++i) {
        const auto& entity_json = json_entities.at(i);
        const ecs::Entity entity = entities[i];

        if (entity_json.contains("components")) {
            const auto& components_json = entity_json.at("components");
            for (const auto& entry : component_registry()) {
                if (components_json.contains(entry.name)) {
                    entry.load(registry_, entity, components_json.at(entry.name));
                }
            }
        }

        const auto& parent_ref = entity_json.at("parent_ref");
        if (!parent_ref.is_null()) {
            const std::uint32_t parent_index = parent_ref.get<std::uint32_t>();
            if (parent_index >= entities.size()) {
                AURORE_LOG_FATAL("Scene", "parent_ref {} out of range (entity count {}) in: {}",
                                 parent_index, entities.size(), path.string());
                throw std::runtime_error("Scene::load: parent_ref out of range in: " +
                                         path.string());
            }
            set_parent(entity, entities[parent_index]);
        }
    }
}

} // namespace aurore::scene
