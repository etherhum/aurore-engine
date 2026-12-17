#include <aurore/core/logging.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene/component_serialization.hpp>
#include <aurore/scene/scene.hpp>
#include <aurore/scene/scene_migration.hpp>
#include <aurore/scene/terrain.hpp>
#include <aurore/scene/vegetation.hpp>

#include <charconv>
#include <expected>
#include <format>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>

namespace aurore::scene {

namespace {

// Validate the whole identity set before changing scene settings or allocating handles.
std::vector<ecs::EntityGuid> read_guids(const nlohmann::json& entities,
                                        const ecs::Registry& registry) {
    std::unordered_set<std::uint64_t> seen;
    std::vector<ecs::EntityGuid> guids;
    guids.reserve(entities.size());
    for (const auto& entity : entities) {
        const auto field = entity.find("guid");
        if (field == entity.end() || !field->is_string()) {
            throw std::runtime_error("Scene::load: missing or non-string entity GUID");
        }
        const auto& text = field->get_ref<const std::string&>();
        ecs::EntityGuid guid;
        const auto parsed = std::from_chars(text.data(), text.data() + text.size(), guid.value, 16);
        if (parsed.ec != std::errc{} || guid.value == 0 ||
            text != std::format("{:016x}", guid.value)) {
            throw std::runtime_error("Scene::load: invalid entity GUID");
        }
        if (!seen.insert(guid.value).second || registry.find(guid) != ecs::kNullEntity) {
            throw std::runtime_error("Scene::load: duplicate entity GUID " + text);
        }
        guids.push_back(guid);
    }
    return guids;
}

// The sidecar file names of the terrain of file-local entity `id` (ADR-0035 section 5), beside the
// scene: "<scene stem>.terrain<id>.r16" and ".splat".
std::pair<std::string, std::string> terrain_file_names(const std::filesystem::path& scene_path,
                                                       std::size_t id) {
    const std::string base = scene_path.stem().string() + ".terrain" + std::to_string(id);
    return {base + ".r16", base + ".splat"};
}

// The `.veg` sidecar file name of the vegetation of file-local entity `id` (ADR-0037 section 7),
// beside the scene: "<scene stem>.vegetation<id>.veg".
std::string vegetation_file_name(const std::filesystem::path& scene_path, std::size_t id) {
    return scene_path.stem().string() + ".vegetation" + std::to_string(id) + ".veg";
}

// A sidecar name a scene may reference: a plain file name, so a scene never reads outside its own
// directory.
bool plain_file_name(const std::string& name) {
    const std::filesystem::path path(name);
    return !name.empty() && path == path.filename() && name != "." && name != "..";
}

// Reads the sidecar named by `terrain[key]` beside the scene into `terrain[data_key]` as binary
// data and removes the name. Returns the cause of a failure.
std::expected<void, std::string> read_sidecar(nlohmann::json& terrain, const char* key,
                                              const char* data_key,
                                              const std::filesystem::path& directory) {
    const auto field = terrain.find(key);
    if (field == terrain.end() || !field->is_string()) {
        return std::unexpected(std::string("\"") + key + "\" is missing or not a string");
    }
    const std::string name = field->get<std::string>();
    if (!plain_file_name(name)) {
        return std::unexpected(std::string("\"") + key + "\" is not a plain file name");
    }
    std::ifstream file(directory / name, std::ios::binary);
    if (!file.is_open()) {
        return std::unexpected("cannot open " + (directory / name).string());
    }
    nlohmann::json::binary_t::container_type bytes{std::istreambuf_iterator<char>(file),
                                                   std::istreambuf_iterator<char>()};
    terrain[data_key] = nlohmann::json::binary(std::move(bytes));
    terrain.erase(key);
    return {};
}

} // namespace

// Persists every entity that has at least one registered serializable
// component (the registered ones: Transform, MeshRenderer, Name, Light, MaterialRef, RigidBody,
// Collider, CharacterController, Camera, Terrain and Vegetation, whose data go to sidecar files;
// no runtime pointer, slot, index or body id is serialized). Entities with no serializable
// component (e.g. a bare, component-less entity) are not part of the saved file - there would be
// nothing meaningful to reconstruct for them on load anyway.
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
        entity_json["guid"] = std::format("{:016x}", registry_.get<ecs::EntityGuid>(entity).value);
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
        // The terrain's data go to its sidecar files, the entry keeps their names (ADR-0035
        // section 5).
        if (const auto terrain_json = components_json.find("Terrain");
            terrain_json != components_json.end()) {
            const auto [heights_name, weights_name] = terrain_file_names(path, i);
            const std::filesystem::path directory = path.parent_path();
            const auto written =
                write_terrain_data(registry_.get<ecs::Terrain>(entity), directory / heights_name,
                                   directory / weights_name);
            if (!written) {
                AURORE_LOG_FATAL("Scene", "Failed to write the terrain data of {}: {}",
                                 path.string(), written.error());
                throw std::runtime_error("Scene::save: failed to write the terrain data: " +
                                         written.error());
            }
            terrain_json->erase("heights");
            terrain_json->erase("weights");
            (*terrain_json)["heights_file"] = heights_name;
            (*terrain_json)["weights_file"] = weights_name;
        }
        // The vegetation's instances go to its `.veg` file, the entry keeps its name (ADR-0037
        // section 7).
        if (const auto vegetation_json = components_json.find("Vegetation");
            vegetation_json != components_json.end()) {
            const std::string instances_name = vegetation_file_name(path, i);
            const auto written = write_vegetation_data(registry_.get<ecs::Vegetation>(entity),
                                                       path.parent_path() / instances_name);
            if (!written) {
                AURORE_LOG_FATAL("Scene", "Failed to write the vegetation data of {}: {}",
                                 path.string(), written.error());
                throw std::runtime_error("Scene::save: failed to write the vegetation data: " +
                                         written.error());
            }
            vegetation_json->erase("instances");
            (*vegetation_json)["instances_file"] = instances_name;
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
    // The wind is always written (ADR-0037 section 5).
    root["wind"] = wind_settings_to_json(wind_);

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

    // Versions 1 to 6 load; older versions are migrated in memory first (ADR-0009). The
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
    const auto guids = read_guids(json_entities, registry_);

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

    // The wind (ADR-0037 section 5): absent or malformed (one warning) means the default.
    wind_ = WindSettings{};
    if (const auto entry = root.find("wind"); entry != root.end()) {
        WindParse parsed = wind_settings_from_json(*entry);
        if (parsed.settings.has_value()) {
            wind_ = *parsed.settings;
        } else {
            AURORE_LOG_WARN("Scene", "Ignoring the wind entry of {}: {}", path.string(),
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
        entities[i] = registry_.create(guids[i]);
    }

    // Whether this file already gave an entity its vegetation (one per scene, ADR-0037 section 7).
    bool loaded_vegetation = false;

    // Second pass: apply components, then hierarchy (parent_ref may
    // point to an entity later in the array - the schema does not
    // require parents to be written before children).
    for (std::size_t i = 0; i < json_entities.size(); ++i) {
        const auto& entity_json = json_entities.at(i);
        const ecs::Entity entity = entities[i];

        if (entity_json.contains("components")) {
            // A terrain's sidecar files are read into its in-memory form first (ADR-0035 section
            // 5); a missing or unreadable file drops the terrain with one warning.
            const nlohmann::json* components = &entity_json.at("components");
            nlohmann::json resolved;
            if (components->is_object() && components->contains("Terrain") &&
                components->at("Terrain").is_object()) {
                resolved = *components;
                nlohmann::json& terrain = resolved.at("Terrain");
                const std::filesystem::path directory = path.parent_path();
                auto read = read_sidecar(terrain, "heights_file", "heights", directory);
                if (read) {
                    read = read_sidecar(terrain, "weights_file", "weights", directory);
                }
                if (!read) {
                    AURORE_LOG_WARN("Scene",
                                    "Ignoring the Terrain of entity {} in {}: {}; the entity "
                                    "loads without a terrain",
                                    i, path.string(), read.error());
                    resolved.erase("Terrain");
                }
                components = &resolved;
            }
            // The vegetation's `.veg` file is read the same way (ADR-0037 section 7); a scene has
            // one vegetation, so a second is dropped with one warning.
            if (components->is_object() && components->contains("Vegetation")) {
                if (components != &resolved) {
                    resolved = *components;
                    components = &resolved;
                }
                const bool second = loaded_vegetation;
                std::expected<void, std::string> read =
                    second ? std::unexpected(std::string("the scene already has a vegetation"))
                    : resolved.at("Vegetation").is_object()
                        ? read_sidecar(resolved.at("Vegetation"), "instances_file", "instances",
                                       path.parent_path())
                        : std::unexpected(std::string("the entry is not an object"));
                if (!read) {
                    AURORE_LOG_WARN("Scene",
                                    "Ignoring the Vegetation of entity {} in {}: {}; the entity "
                                    "loads without vegetation",
                                    i, path.string(), read.error());
                    resolved.erase("Vegetation");
                }
            }
            const auto& components_json = *components;
            for (const auto& entry : component_registry()) {
                if (components_json.contains(entry.name)) {
                    entry.load(registry_, entity, components_json.at(entry.name));
                }
            }
            loaded_vegetation = loaded_vegetation || registry_.has<ecs::Vegetation>(entity);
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
