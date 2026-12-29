#include <aurore/core/fs.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene_io/cloud_settings.hpp>
#include <aurore/scene_io/component_serialization.hpp>
#include <aurore/scene_io/environment_settings.hpp>
#include <aurore/scene_io/fog_settings.hpp>
#include <aurore/scene_io/particle_settings.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/scene_io/scene_migration.hpp>
#include <aurore/scene_io/sidecars.hpp>
#include <aurore/scene_io/sky_settings.hpp>
#include <aurore/scene_io/weather.hpp>
#include <aurore/scene_io/wind_settings.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/vegetation.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <exception>
#include <expected>
#include <format>
#include <limits>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace aurore::scene_io {

namespace {

core::Error scene_error(core::ErrorCode code, const std::filesystem::path& path,
                        std::string_view cause) {
    return core::Error{.code = code, .message = std::format("{}: {}", core::to_utf8(path), cause)};
}

// Sidecar names a scene may reference: a plain file name, so a scene never reads, and a save never
// removes, anything outside its own directory.
bool plain_file_name(const std::string& name) {
    const std::filesystem::path path = core::path_from_utf8(name);
    return !name.empty() && path == path.filename() && name != "." && name != "..";
}

// The sidecar-name keys of each component that keeps its data beside the scene.
constexpr std::array<std::pair<std::string_view, std::string_view>, 3> kSidecarKeys = {{
    {"Terrain", "heights_file"},
    {"Terrain", "weights_file"},
    {"Vegetation", "instances_file"},
}};

// The plain sidecar names a scene document references.
std::unordered_set<std::string> referenced_sidecars(const nlohmann::json& root) {
    std::unordered_set<std::string> names;
    const auto entities = root.find("entities");
    if (!root.is_object() || entities == root.end() || !entities->is_array()) {
        return names;
    }
    for (const nlohmann::json& entity : *entities) {
        const auto components = entity.is_object() ? entity.find("components") : entity.end();
        if (components == entity.end() || !components->is_object()) {
            continue;
        }
        for (const auto& [component, key] : kSidecarKeys) {
            const auto entry = components->find(component);
            if (entry == components->end() || !entry->is_object()) {
                continue;
            }
            const auto name = entry->find(key);
            if (name != entry->end() && name->is_string() &&
                plain_file_name(name->get_ref<const std::string&>())) {
                names.insert(name->get<std::string>());
            }
        }
    }
    return names;
}

// ---- Save ----------------------------------------------------------------------------------

// A sidecar the saved document references and the bytes it holds.
struct PendingSidecar {
    std::string name;
    std::vector<std::uint8_t> bytes;
};

struct SaveDocument {
    nlohmann::json root;
    std::vector<PendingSidecar> sidecars;
};

std::uint64_t entity_key(ecs::Entity entity) noexcept {
    return (std::uint64_t{entity.index} << 32U) | entity.generation;
}

// The entities a save writes, in Transform pool order (file-local ids are positions in it; the
// order is not meaningful, research.md Question 5), and each one's id for parent references.
struct SavedEntities {
    std::vector<ecs::Entity> order;
    std::unordered_map<std::uint64_t, std::uint32_t> ids;
};

SavedEntities saved_entities(ecs::Registry& registry) {
    SavedEntities saved;
    for (auto [entity, transform] : ecs::View<world::Transform>(registry)) {
        static_cast<void>(transform);
        saved.ids.emplace(entity_key(entity), static_cast<std::uint32_t>(saved.order.size()));
        saved.order.push_back(entity);
    }
    return saved;
}

void add_sidecar(std::vector<PendingSidecar>& sidecars, std::string name,
                 std::vector<std::uint8_t> bytes) {
    for (const PendingSidecar& pending : sidecars) {
        if (pending.name == name) {
            return; // the same bytes under the same name: written once
        }
    }
    sidecars.push_back(PendingSidecar{.name = std::move(name), .bytes = std::move(bytes)});
}

// Moves a terrain's data out of its entry into two sidecars (ADR-0035 section 5); the entry keeps
// their names.
std::expected<void, core::Error> externalize_terrain(nlohmann::json& entry,
                                                     const world::Terrain& terrain,
                                                     std::string_view stem,
                                                     std::vector<PendingSidecar>& sidecars) {
    std::expected<TerrainSidecarBytes, core::Error> bytes = encode_terrain_data(terrain);
    if (!bytes) {
        return std::unexpected(std::move(bytes.error()));
    }
    std::string heights_name = content_addressed_name(stem, "terrain", bytes->heights, ".r16");
    std::string weights_name = content_addressed_name(stem, "terrain", bytes->weights, ".splat");
    entry.erase("heights");
    entry.erase("weights");
    entry["heights_file"] = heights_name;
    entry["weights_file"] = weights_name;
    add_sidecar(sidecars, std::move(heights_name), std::move(bytes->heights));
    add_sidecar(sidecars, std::move(weights_name), std::move(bytes->weights));
    return {};
}

// Moves a vegetation's instances out of its entry into a `.veg` sidecar (ADR-0037 section 7).
std::expected<void, core::Error> externalize_vegetation(nlohmann::json& entry,
                                                        const world::Vegetation& vegetation,
                                                        std::string_view stem,
                                                        std::vector<PendingSidecar>& sidecars) {
    std::expected<std::vector<std::uint8_t>, core::Error> bytes =
        encode_vegetation_data(vegetation);
    if (!bytes) {
        return std::unexpected(std::move(bytes.error()));
    }
    std::string name = content_addressed_name(stem, "vegetation", *bytes, ".veg");
    entry.erase("instances");
    entry["instances_file"] = name;
    add_sidecar(sidecars, std::move(name), std::move(*bytes));
    return {};
}

// One entity's entry: file-local id, GUID, parent reference and every registered component
// (no runtime pointer, slot, index or body id is serialized).
std::expected<nlohmann::json, core::Error> entity_to_json(const ecs::Registry& registry,
                                                          ecs::Entity entity, std::uint32_t id,
                                                          const SavedEntities& saved,
                                                          std::string_view stem,
                                                          std::vector<PendingSidecar>& sidecars) {
    nlohmann::json entity_json;
    entity_json["id"] = id;
    entity_json["guid"] = std::format("{:016x}", registry.get<ecs::EntityGuid>(entity).value);
    entity_json["parent_ref"] = nullptr;
    if (registry.has<world::Parent>(entity)) {
        const auto parent = saved.ids.find(entity_key(registry.get<world::Parent>(entity).parent));
        // A parent with no Transform is not saved: the child is saved as a root instead of
        // referencing an unwritten parent.
        if (parent != saved.ids.end()) {
            entity_json["parent_ref"] = parent->second;
        }
    }

    nlohmann::json components = nlohmann::json::object();
    for (const ComponentTypeEntry& entry : component_registry()) {
        if (entry.has(registry, entity)) {
            components[entry.name] = entry.save(registry, entity);
        }
    }
    if (const auto terrain = components.find("Terrain"); terrain != components.end()) {
        if (auto moved =
                externalize_terrain(*terrain, registry.get<world::Terrain>(entity), stem, sidecars);
            !moved) {
            return std::unexpected(std::move(moved.error()));
        }
    }
    if (const auto vegetation = components.find("Vegetation"); vegetation != components.end()) {
        if (auto moved = externalize_vegetation(
                *vegetation, registry.get<world::Vegetation>(entity), stem, sidecars);
            !moved) {
            return std::unexpected(std::move(moved.error()));
        }
    }
    entity_json["components"] = std::move(components);
    return entity_json;
}

// The scene-level entries (ADR-0023, ADR-0033, ADR-0034, ADR-0037, ADR-0055, ADR-0056, ADR-0059):
// the exposure and the wind are always written, the others only when the scene has them.
void settings_to_json(const Scene& scene, nlohmann::json& root) {
    if (scene.environment().has_value()) {
        root["environment"] = environment_settings_to_json(*scene.environment());
    }
    root["exposure"] = exposure_settings_to_json(scene.exposure());
    if (scene.sky().has_value()) {
        root["sky"] = sky_settings_to_json(*scene.sky());
    }
    if (scene.time_of_day().has_value()) {
        root["time_of_day"] = time_of_day_to_json(*scene.time_of_day());
    }
    if (scene.fog().has_value()) {
        root["fog"] = fog_settings_to_json(*scene.fog());
    }
    root["wind"] = wind_settings_to_json(scene.wind());
    if (scene.clouds().has_value()) {
        root["clouds"] = cloud_settings_to_json(*scene.clouds());
    }
    if (scene.particles() != world::ParticleSettings{}) {
        root["particles"] = particle_settings_to_json(scene.particles());
    }
    if (scene.weather().has_value()) {
        root["weather"] = weather_to_json(*scene.weather());
    }
}

std::expected<SaveDocument, core::Error> build_save_document(Scene& scene, std::string_view stem) {
    const SavedEntities saved = saved_entities(scene.registry());
    SaveDocument document;
    document.root["version"] = kSceneFileVersion;
    nlohmann::json entities = nlohmann::json::array();
    for (std::uint32_t id = 0; id < saved.order.size(); ++id) {
        std::expected<nlohmann::json, core::Error> entity =
            entity_to_json(scene.registry(), saved.order[id], id, saved, stem, document.sidecars);
        if (!entity) {
            return std::unexpected(std::move(entity.error()));
        }
        entities.push_back(std::move(*entity));
    }
    document.root["entities"] = std::move(entities);
    settings_to_json(scene, document.root);
    return document;
}

// The sidecars the scene file at `path` references now, read before it is replaced; none when it
// does not exist or cannot be parsed (nothing is then removed after the save).
std::unordered_set<std::string> sidecars_on_disk(const std::filesystem::path& path) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) {
        return {};
    }
    const std::expected<std::vector<std::uint8_t>, core::Error> bytes = core::fs::read_file(path);
    if (!bytes) {
        return {};
    }
    const nlohmann::json root = nlohmann::json::parse(bytes->begin(), bytes->end(), nullptr, false);
    return root.is_discarded() ? std::unordered_set<std::string>{} : referenced_sidecars(root);
}

// Whether `target` already holds exactly `bytes`, so the save need not rewrite it. The content is
// compared, not only the size: a raw `.r16` edited in place by an external tool keeps its size.
bool sidecar_present(const std::filesystem::path& target, const std::vector<std::uint8_t>& bytes) {
    std::error_code ec;
    if (std::filesystem::file_size(target, ec) != bytes.size() || ec) {
        return false;
    }
    const std::expected<std::vector<std::uint8_t>, core::Error> existing =
        core::fs::read_file(target);
    return existing && *existing == bytes;
}

bool lowercase_hex(std::string_view text) {
    return !text.empty() && std::ranges::all_of(text, [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    });
}

bool decimal(std::string_view text) {
    return !text.empty() && std::ranges::all_of(text, [](char c) { return c >= '0' && c <= '9'; });
}

// Whether a save of the scene named `stem` may remove sidecar `name`: only a file this scene's
// own saves create, "<stem>.terrain.<hash16>.r16|.splat", "<stem>.vegetation.<hash16>.veg", or a
// legacy "<stem>.terrain<id>.r16|.splat" / "<stem>.vegetation<id>.veg". So a hand-edited reference
// to a file of another scene, even one whose stem extends this one ("level.v2."), is never removed.
bool owned_sidecar(std::string_view name, std::string_view stem) {
    if (!name.starts_with(stem) || name.size() <= stem.size() || name[stem.size()] != '.') {
        return false;
    }
    const std::string_view rest = name.substr(stem.size() + 1);
    const std::size_t dot = rest.rfind('.');
    if (dot == std::string_view::npos) {
        return false;
    }
    const std::string_view extension = rest.substr(dot + 1);
    const std::string_view body = rest.substr(0, dot);
    const bool terrain_file = extension == "r16" || extension == "splat";
    const bool vegetation_file = extension == "veg";
    for (const auto& [role, matches] :
         {std::pair{std::string_view("terrain"), terrain_file},
          std::pair{std::string_view("vegetation"), vegetation_file}}) {
        if (!matches || !body.starts_with(role)) {
            continue;
        }
        const std::string_view tail = body.substr(role.size());
        if (decimal(tail)) {
            return true; // legacy "<role><id>"
        }
        if (tail.size() == 17 && tail[0] == '.' && lowercase_hex(tail.substr(1))) {
            return true; // "<role>.<hash16>"
        }
    }
    return false;
}

void remove_files(const std::filesystem::path& directory, const std::vector<std::string>& names) {
    for (const std::string& name : names) {
        std::error_code ec;
        std::filesystem::remove(directory / core::path_from_utf8(name), ec);
    }
}

// The commit protocol (ADR-0042 Decision 5): new sidecars, then the scene, then the stale sidecars.
std::expected<void, core::Error> commit_save(const std::filesystem::path& path,
                                             const SaveDocument& document) {
    const std::filesystem::path directory = path.parent_path();
    const std::unordered_set<std::string> previous = sidecars_on_disk(path);

    std::vector<std::string> created;
    for (const PendingSidecar& sidecar : document.sidecars) {
        const std::filesystem::path target = directory / core::path_from_utf8(sidecar.name);
        if (sidecar_present(target, sidecar.bytes)) {
            continue;
        }
        if (auto written = core::fs::write_atomic(target, sidecar.bytes); !written) {
            remove_files(directory, created);
            return std::unexpected(std::move(written.error()));
        }
        // A repair restores bytes under a name the old scene still needs on rollback.
        if (!previous.contains(sidecar.name)) {
            created.push_back(sidecar.name);
        }
    }

    if (auto written = core::fs::write_atomic(path, document.root.dump(2)); !written) {
        remove_files(directory, created);
        return std::unexpected(std::move(written.error()));
    }

    const std::unordered_set<std::string> current = referenced_sidecars(document.root);
    AURORE_LOG_DEBUG("Scene", "Committed {} with {} referenced sidecar(s), {} newly written",
                     core::to_utf8(path), current.size(), created.size());
    const std::string stem = core::to_utf8(path.stem());
    for (const std::string& name : previous) {
        if (current.contains(name) || !owned_sidecar(name, stem)) {
            continue;
        }
        std::error_code ec;
        std::filesystem::remove(directory / core::path_from_utf8(name), ec);
        if (ec) {
            AURORE_LOG_WARN("Scene", "Saved {} but could not remove its stale sidecar {}: {}",
                            core::to_utf8(path), name, ec.message());
        }
    }
    return {};
}

// ---- Load ----------------------------------------------------------------------------------

// Reads, parses and migrates a scene file to the current version (ADR-0009).
std::expected<nlohmann::json, core::Error> read_scene_document(const std::filesystem::path& path) {
    std::expected<std::vector<std::uint8_t>, core::Error> bytes = core::fs::read_file(path);
    if (!bytes) {
        return std::unexpected(std::move(bytes.error()));
    }
    nlohmann::json root = nlohmann::json::parse(bytes->begin(), bytes->end(), nullptr, false);
    if (root.is_discarded()) {
        return std::unexpected(scene_error(core::ErrorCode::Parse, path, "not valid JSON"));
    }
    if (!root.is_object() || !root.contains("version") || !root.at("version").is_number_integer()) {
        return std::unexpected(scene_error(core::ErrorCode::Parse, path,
                                           "not a scene document (no integer \"version\")"));
    }
    const bool migrated = root.at("version").get<int>() < kSceneFileVersion;
    // The handler only records the cause: a new exception thrown from a catch block trips
    // clang-cl's AddressSanitizer string annotations on destruction.
    std::string version_error;
    try {
        root = migrate_scene_document(std::move(root));
    } catch (const std::invalid_argument& error) {
        version_error = error.what();
    }
    if (!version_error.empty()) {
        return std::unexpected(scene_error(core::ErrorCode::Unsupported, path, version_error));
    }
    if (migrated) {
        AURORE_LOG_INFO("Scene", "Migrated {} to scene format version {}", core::to_utf8(path),
                        kSceneFileVersion);
    }
    return root;
}

// A non-negative integer JSON value (an id or a parent reference), or nullopt.
std::optional<std::uint64_t> index_value(const nlohmann::json& value) {
    if (value.is_number_unsigned()) {
        return value.get<std::uint64_t>();
    }
    if (value.is_number_integer() && value.get<std::int64_t>() >= 0) {
        return static_cast<std::uint64_t>(value.get<std::int64_t>());
    }
    return std::nullopt;
}

// Refuses a parent reference to the entity itself or a cycle of references (the parents' range is
// already checked): following parents from any entity must reach a root.
std::expected<void, core::Error> validate_hierarchy(const nlohmann::json& entities,
                                                    const std::filesystem::path& path) {
    constexpr std::size_t kRoot = std::numeric_limits<std::size_t>::max();
    std::vector<std::size_t> parents(entities.size(), kRoot);
    for (std::size_t i = 0; i < entities.size(); ++i) {
        const nlohmann::json& parent = entities[i].at("parent_ref");
        parents[i] = parent.is_null() ? kRoot : static_cast<std::size_t>(*index_value(parent));
    }
    // 0: unvisited, 1: on the current walk, 2: known to reach a root.
    std::vector<std::uint8_t> state(entities.size(), 0);
    std::vector<std::size_t> walk;
    for (std::size_t start = 0; start < entities.size(); ++start) {
        walk.clear();
        std::size_t at = start;
        while (at != kRoot && state[at] == 0) {
            state[at] = 1;
            walk.push_back(at);
            at = parents[at];
        }
        if (at != kRoot && state[at] == 1) {
            return std::unexpected(
                scene_error(core::ErrorCode::Invalid, path,
                            std::format("entity {} is its own ancestor through parent_ref", at)));
        }
        for (const std::size_t visited : walk) {
            state[visited] = 2;
        }
    }
    return {};
}

// Validates the entity list before anything changes: an object per entry, contiguous file-local
// ids 0..N-1 (research.md Question 5), parent references in range, and valid, unique GUIDs that no
// live entity already has (ADR-0040 Decision 4). Returns the GUIDs.
std::expected<std::vector<ecs::EntityGuid>, core::Error>
validate_entities(const nlohmann::json& entities, const ecs::Registry& registry,
                  const std::filesystem::path& path) {
    if (!entities.is_array()) {
        return std::unexpected(
            scene_error(core::ErrorCode::Parse, path, "\"entities\" is missing or not an array"));
    }
    std::unordered_set<std::uint64_t> seen;
    std::vector<ecs::EntityGuid> guids;
    guids.reserve(entities.size());
    for (std::size_t i = 0; i < entities.size(); ++i) {
        const nlohmann::json& entity = entities[i];
        if (!entity.is_object()) {
            return std::unexpected(scene_error(core::ErrorCode::Parse, path,
                                               std::format("entity {} is not an object", i)));
        }
        const auto id = entity.find("id");
        if (id == entity.end() || index_value(*id) != std::optional<std::uint64_t>(i)) {
            return std::unexpected(
                scene_error(core::ErrorCode::Invalid, path,
                            std::format("non-contiguous entity id at array position {}", i)));
        }
        const auto parent = entity.find("parent_ref");
        if (parent == entity.end() ||
            (!parent->is_null() &&
             index_value(*parent).value_or(entities.size()) >= entities.size())) {
            return std::unexpected(
                scene_error(core::ErrorCode::Invalid, path,
                            std::format("parent_ref of entity {} is missing or out of range "
                                        "(entity count {})",
                                        i, entities.size())));
        }
        const auto field = entity.find("guid");
        if (field == entity.end() || !field->is_string()) {
            return std::unexpected(
                scene_error(core::ErrorCode::Invalid, path,
                            std::format("missing or non-string GUID on entity {}", i)));
        }
        const auto& text = field->get_ref<const std::string&>();
        ecs::EntityGuid guid;
        const auto parsed = std::from_chars(text.data(), text.data() + text.size(), guid.value, 16);
        if (parsed.ec != std::errc{} || guid.value == 0 ||
            text != std::format("{:016x}", guid.value)) {
            return std::unexpected(scene_error(core::ErrorCode::Invalid, path,
                                               std::format("invalid entity GUID \"{}\"", text)));
        }
        if (!seen.insert(guid.value).second || registry.find(guid) != ecs::kNullEntity) {
            return std::unexpected(
                scene_error(core::ErrorCode::Invalid, path, "duplicate entity GUID " + text));
        }
        guids.push_back(guid);
    }
    if (auto acyclic = validate_hierarchy(entities, path); !acyclic) {
        return std::unexpected(std::move(acyclic.error()));
    }
    return guids;
}

// The scene-level entries of a document; an absent key is the default (the default exposure, wind
// and particles, none of the others), a malformed value one warning and the default.
struct SceneSettings {
    std::optional<world::EnvironmentSettings> environment;
    world::ExposureSettings exposure;
    std::optional<world::SkySettings> sky;
    std::optional<world::TimeOfDay> time_of_day;
    std::optional<world::FogSettings> fog;
    world::WindSettings wind;
    std::optional<world::CloudSettings> clouds;
    world::ParticleSettings particles;
    std::optional<world::Weather> weather;
};

template <typename Parse>
void read_setting(const nlohmann::json& root, const char* key, const std::filesystem::path& path,
                  Parse&& parse) {
    if (const auto entry = root.find(key); entry != root.end()) {
        if (std::optional<std::string> error = std::forward<Parse>(parse)(*entry)) {
            AURORE_LOG_WARN("Scene", "Ignoring the {} entry of {}: {}", key, core::to_utf8(path),
                            *error);
        }
    }
}

// Stores a parsed optional entry, or returns its error.
template <typename ParseResult, typename Target>
std::optional<std::string> take(ParseResult parsed, Target& target) {
    if (!parsed.settings.has_value()) {
        return std::move(parsed.error);
    }
    if constexpr (requires { target.reset(); }) {
        target = std::move(parsed.settings);
    } else {
        target = std::move(*parsed.settings);
    }
    return std::nullopt;
}

SceneSettings read_settings(const nlohmann::json& root, const std::filesystem::path& path) {
    SceneSettings settings;
    read_setting(root, "environment", path, [&](const nlohmann::json& j) {
        return take(environment_settings_from_json(j), settings.environment);
    });
    read_setting(root, "exposure", path, [&](const nlohmann::json& j) {
        return take(exposure_settings_from_json(j), settings.exposure);
    });
    read_setting(root, "sky", path, [&](const nlohmann::json& j) {
        return take(sky_settings_from_json(j), settings.sky);
    });
    read_setting(root, "time_of_day", path, [&](const nlohmann::json& j) {
        return take(time_of_day_from_json(j), settings.time_of_day);
    });
    read_setting(root, "fog", path, [&](const nlohmann::json& j) {
        return take(fog_settings_from_json(j), settings.fog);
    });
    read_setting(root, "wind", path, [&](const nlohmann::json& j) {
        return take(wind_settings_from_json(j), settings.wind);
    });
    read_setting(root, "clouds", path, [&](const nlohmann::json& j) {
        return take(cloud_settings_from_json(j), settings.clouds);
    });
    read_setting(root, "particles", path, [&](const nlohmann::json& j) {
        return take(particle_settings_from_json(j), settings.particles);
    });
    read_setting(root, "weather", path, [&](const nlohmann::json& j) {
        return take(weather_from_json(j), settings.weather);
    });
    return settings;
}

// Reads the sidecar named by `entry[key]` beside the scene into `entry[data_key]` as binary data
// and removes the name. Returns the cause of a failure.
std::expected<void, std::string> read_sidecar(nlohmann::json& entry, const char* key,
                                              const char* data_key,
                                              const std::filesystem::path& directory) {
    const auto field = entry.find(key);
    if (field == entry.end() || !field->is_string()) {
        return std::unexpected(std::format("\"{}\" is missing or not a string", key));
    }
    const std::string name = field->get<std::string>();
    if (!plain_file_name(name)) {
        return std::unexpected(std::format("\"{}\" is not a plain file name", key));
    }
    std::expected<std::vector<std::uint8_t>, core::Error> bytes =
        core::fs::read_file(directory / core::path_from_utf8(name));
    if (!bytes) {
        return std::unexpected(std::move(bytes.error().message));
    }
    entry[data_key] = nlohmann::json::binary(std::move(*bytes));
    entry.erase(key);
    return {};
}

// An entity's components with their sidecar data read in (ADR-0035 section 5, ADR-0037 section
// 7). A missing or unreadable file, or a second vegetation in the scene, drops that component
// with one warning.
nlohmann::json resolve_sidecars(const nlohmann::json& components, std::size_t index,
                                bool scene_has_vegetation, const std::filesystem::path& path) {
    nlohmann::json resolved = components;
    const std::filesystem::path directory = path.parent_path();
    if (const auto terrain = resolved.find("Terrain");
        terrain != resolved.end() && terrain->is_object()) {
        auto read = read_sidecar(*terrain, "heights_file", "heights", directory);
        if (read) {
            read = read_sidecar(*terrain, "weights_file", "weights", directory);
        }
        if (!read) {
            AURORE_LOG_WARN("Scene",
                            "Ignoring the Terrain of entity {} in {}: {}; the entity loads without "
                            "a terrain",
                            index, core::to_utf8(path), read.error());
            resolved.erase("Terrain");
        }
    }
    if (const auto vegetation = resolved.find("Vegetation"); vegetation != resolved.end()) {
        std::expected<void, std::string> read =
            scene_has_vegetation
                ? std::unexpected(std::string("the scene already has a vegetation"))
            : vegetation->is_object()
                ? read_sidecar(*vegetation, "instances_file", "instances", directory)
                : std::unexpected(std::string("the entry is not an object"));
        if (!read) {
            AURORE_LOG_WARN("Scene",
                            "Ignoring the Vegetation of entity {} in {}: {}; the entity loads "
                            "without vegetation",
                            index, core::to_utf8(path), read.error());
            resolved.erase("Vegetation");
        }
    }
    return resolved;
}

// Creates the document's entities in `registry` and applies their components, then their
// hierarchy (a parent may come later in the array). On a failure every entity created here is
// destroyed again before the error is returned.
std::expected<void, core::Error> create_entities(Scene& scene, const nlohmann::json& entities,
                                                 const std::vector<ecs::EntityGuid>& guids,
                                                 const std::filesystem::path& path) {
    ecs::Registry& registry = scene.registry();
    std::vector<ecs::Entity> created;
    created.reserve(entities.size());
    for (const ecs::EntityGuid guid : guids) {
        created.push_back(registry.create(guid));
    }
    // A component adapter that throws (a malformed Transform or MeshRenderer) is converted here,
    // at the boundary; the handler only records the cause (see read_scene_document).
    bool failed = false;
    std::string failure;
    try {
        // A vegetation already in the scene counts (one per scene, ADR-0037 section 7); the
        // entities created above have no component yet.
        bool scene_has_vegetation = false;
        for (auto [entity, vegetation] : ecs::View<world::Vegetation>(registry)) {
            static_cast<void>(entity);
            static_cast<void>(vegetation);
            scene_has_vegetation = true;
        }
        for (std::size_t i = 0; i < entities.size(); ++i) {
            const nlohmann::json& entity_json = entities[i];
            if (const auto components = entity_json.find("components");
                components != entity_json.end() && components->is_object()) {
                const nlohmann::json resolved =
                    resolve_sidecars(*components, i, scene_has_vegetation, path);
                for (const ComponentTypeEntry& entry : component_registry()) {
                    if (const auto value = resolved.find(entry.name); value != resolved.end()) {
                        entry.load(registry, created[i], *value);
                    }
                }
                scene_has_vegetation =
                    scene_has_vegetation || registry.has<world::Vegetation>(created[i]);
            }
            if (const nlohmann::json& parent = entity_json.at("parent_ref"); !parent.is_null()) {
                scene.set_parent(created[i], created[*index_value(parent)]);
            }
        }
    } catch (const std::exception& error) {
        failed = true;
        failure = error.what();
    }
    if (failed) {
        for (const ecs::Entity entity : created) {
            registry.destroy(entity);
        }
        return std::unexpected(scene_error(core::ErrorCode::Parse, path, failure));
    }
    return {};
}

} // namespace

std::expected<void, core::Error> Scene::save(const std::filesystem::path& path) {
    std::expected<SaveDocument, core::Error> document =
        build_save_document(*this, core::to_utf8(path.stem()));
    if (!document) {
        return std::unexpected(scene_error(document.error().code, path, document.error().message));
    }
    return commit_save(path, *document);
}

std::expected<void, core::Error> Scene::load(const std::filesystem::path& path) {
    std::expected<nlohmann::json, core::Error> root = read_scene_document(path);
    if (!root) {
        return std::unexpected(std::move(root.error()));
    }
    const auto entities = root->find("entities");
    if (entities == root->end()) {
        return std::unexpected(scene_error(core::ErrorCode::Parse, path, "no \"entities\" list"));
    }
    std::expected<std::vector<ecs::EntityGuid>, core::Error> guids =
        validate_entities(*entities, registry_, path);
    if (!guids) {
        return std::unexpected(std::move(guids.error()));
    }
    SceneSettings settings = read_settings(*root, path);
    if (auto created = create_entities(*this, *entities, *guids, path); !created) {
        return created;
    }
    environment_ = settings.environment;
    exposure_ = settings.exposure;
    sky_ = settings.sky;
    time_of_day_ = settings.time_of_day;
    fog_ = settings.fog;
    wind_ = settings.wind;
    clouds_ = settings.clouds;
    particles_ = settings.particles;
    weather_ = std::move(settings.weather);
    return {};
}

} // namespace aurore::scene_io
