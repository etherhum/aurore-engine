#include <aurore/core/light_units.hpp>
#include <aurore/scene_io/scene_migration.hpp>
#include <aurore/scene_io/wind_settings.hpp>

#include <cmath>
#include <cstdint>
#include <format>
#include <stdexcept>
#include <string>
#include <utility>

namespace aurore::scene_io {

namespace {

int document_version(const nlohmann::json& document) {
    if (!document.is_object()) {
        throw std::invalid_argument("scene migration: the document is not an object");
    }
    const auto version = document.find("version");
    if (version == document.end() || !version->is_number_integer()) {
        throw std::invalid_argument("scene migration: the document has no integer version");
    }
    return version->get<int>();
}

// Multiplies `object[key]` by the version 1 to 2 factor when it is a number (in double, the
// precision the JSON value carries).
void scale_intensity(nlohmann::json& object, const char* key) {
    if (!object.is_object()) {
        return;
    }
    const auto value = object.find(key);
    if (value == object.end() || !value->is_number()) {
        return;
    }
    *value = value->get<double>() * static_cast<double>(core::kRelativeIntensityScale);
}

// Whether `value` is what a version 4 reader accepted as the fog's wind: three finite numbers that
// fit a float.
bool valid_version4_wind(const nlohmann::json& value) {
    if (!value.is_array() || value.size() != 3) {
        return false;
    }
    for (const auto& axis : value) {
        if (!axis.is_number()) {
            return false;
        }
        const double number = axis.get<double>();
        if (!std::isfinite(number) || std::abs(number) > 3.0e38) {
            return false;
        }
    }
    return true;
}

// Removes the component `name` from every entity of `document`.
void erase_component(nlohmann::json& document, const char* name) {
    const auto entities = document.find("entities");
    if (entities == document.end() || !entities->is_array()) {
        return;
    }
    for (auto& entity : *entities) {
        if (!entity.is_object()) {
            continue;
        }
        const auto components = entity.find("components");
        if (components != entity.end() && components->is_object()) {
            components->erase(name);
        }
    }
}

} // namespace

nlohmann::json migrate_scene_v1_to_v2(nlohmann::json document) {
    if (document_version(document) != 1) {
        throw std::invalid_argument("scene migration: version 1 to 2 needs a version 1 document");
    }
    if (const auto entities = document.find("entities");
        entities != document.end() && entities->is_array()) {
        for (nlohmann::json& entity : *entities) {
            if (!entity.is_object()) {
                continue;
            }
            const auto components = entity.find("components");
            if (components == entity.end() || !components->is_object()) {
                continue;
            }
            if (const auto light = components->find("Light"); light != components->end()) {
                scale_intensity(*light, "intensity");
            }
        }
    }
    if (const auto environment = document.find("environment"); environment != document.end()) {
        scale_intensity(*environment, "intensity");
    }
    // A version 1 reader ignored any `sky` key, so a stray one must not turn the sky on now.
    document.erase("sky");
    document["exposure"] = {{"ev100", core::kDefaultEv100}};
    document["version"] = 2;
    return document;
}

nlohmann::json migrate_scene_v2_to_v3(nlohmann::json document) {
    if (document_version(document) != 2) {
        throw std::invalid_argument("scene migration: version 2 to 3 needs a version 2 document");
    }
    // A version 2 reader ignored any `fog` key, so a stray one must not turn the fog on now.
    document.erase("fog");
    document["version"] = 3;
    return document;
}

nlohmann::json migrate_scene_v3_to_v4(nlohmann::json document) {
    if (document_version(document) != 3) {
        throw std::invalid_argument("scene migration: version 3 to 4 needs a version 3 document");
    }
    // A version 3 reader ignored any `Terrain` component, so a stray one must not create one now.
    if (const auto entities = document.find("entities");
        entities != document.end() && entities->is_array()) {
        for (auto& entity : *entities) {
            if (!entity.is_object()) {
                continue;
            }
            const auto components = entity.find("components");
            if (components != entity.end() && components->is_object()) {
                components->erase("Terrain");
            }
        }
    }
    document["version"] = 4;
    return document;
}

nlohmann::json migrate_scene_v4_to_v5(nlohmann::json document) {
    if (document_version(document) != 4) {
        throw std::invalid_argument("scene migration: version 4 to 5 needs a version 4 document");
    }
    // The fog's drift becomes the scene wind's velocity, steady (gustiness 0). A version 4 fog
    // without a wind drifted at the version 4 default, which is world::WindSettings' default
    // velocity.
    nlohmann::json wind = wind_settings_to_json(world::WindSettings{});
    wind["gustiness"] = 0.0F;
    if (const auto fog = document.find("fog"); fog != document.end() && fog->is_object()) {
        if (const auto drift = fog->find("wind"); drift != fog->end()) {
            if (valid_version4_wind(*drift)) {
                wind["velocity"] = *drift;
                fog->erase("wind");
            } else {
                // A version 4 reader refused this whole fog, so the scene keeps having none.
                document.erase("fog");
            }
        }
    }
    document["wind"] = std::move(wind);
    // A version 4 reader ignored any `Vegetation` component, so a stray one must not create one.
    erase_component(document, "Vegetation");
    document["version"] = 5;
    return document;
}

nlohmann::json migrate_scene_v5_to_v6(nlohmann::json document) {
    if (document_version(document) != 5) {
        throw std::invalid_argument("scene migration: version 5 to 6 needs a version 5 document");
    }
    if (auto entities = document.find("entities");
        entities != document.end() && entities->is_array()) {
        for (auto& entity : *entities) {
            if (entity.is_object()) {
                entity.erase("guid");
            }
        }
        // FNV-1a over the canonical legacy document gives the same starting point on
        // every load. Consecutive values guarantee distinct identities within the file.
        std::uint64_t guid = 0xcbf29ce484222325ULL;
        for (const char byte : document.dump()) {
            guid ^= static_cast<unsigned char>(byte);
            guid *= 0x100000001b3ULL;
        }
        for (auto& entity : *entities) {
            if (entity.is_object()) {
                if (guid == 0) {
                    ++guid;
                }
                entity["guid"] = std::format("{:016x}", guid++);
            }
        }
    }
    document["version"] = 6;
    return document;
}

nlohmann::json migrate_scene_v6_to_v7(nlohmann::json document) {
    if (document_version(document) != 6) {
        throw std::invalid_argument("scene migration: version 6 to 7 needs a version 6 document");
    }
    document.erase("clouds");
    document.erase("weather");
    document["version"] = 7;
    return document;
}

nlohmann::json migrate_scene_v7_to_v8(nlohmann::json document) {
    if (document_version(document) != 7) {
        throw std::invalid_argument("scene migration: version 7 to 8 needs a version 7 document");
    }
    document.erase("particles");
    if (const auto weather = document.find("weather");
        weather != document.end() && weather->is_object()) {
        if (const auto states = weather->find("states");
            states != weather->end() && states->is_array()) {
            for (auto& state : *states) {
                if (state.is_object()) {
                    state.erase("particles");
                }
            }
        }
    }
    document["version"] = 8;
    return document;
}

nlohmann::json migrate_scene_v8_to_v9(nlohmann::json document) {
    if (document_version(document) != 8) {
        throw std::invalid_argument("scene migration: version 8 to 9 needs a version 8 document");
    }
    erase_component(document, "Animator");
    if (const auto entities = document.find("entities");
        entities != document.end() && entities->is_array()) {
        for (auto& entity : *entities) {
            const auto components = entity.is_object() ? entity.find("components") : entity.end();
            if (components == entity.end() || !components->is_object()) {
                continue;
            }
            const auto character = components->find("CharacterController");
            if (character == components->end() || !character->is_object()) {
                continue;
            }
            // The walking speed of a version 8 character that does not name one.
            constexpr float kVersion8WalkSpeed = 5.0F;
            const auto walk = character->find("walk_speed");
            nlohmann::json speed =
                walk != character->end() ? *walk : nlohmann::json(kVersion8WalkSpeed);
            (*character)["run_speed"] = std::move(speed);
            (*character)["acceleration"] = 0.0F;
        }
    }
    document["version"] = 9;
    return document;
}

nlohmann::json migrate_scene_v9_to_v10(nlohmann::json document) {
    if (document_version(document) != 9) {
        throw std::invalid_argument("scene migration: version 9 to 10 needs a version 9 document");
    }
    if (const auto entities = document.find("entities");
        entities != document.end() && entities->is_array()) {
        for (auto& entity : *entities) {
            const auto components = entity.is_object() ? entity.find("components") : entity.end();
            if (components == entity.end() || !components->is_object()) {
                continue;
            }
            const auto light = components->find("Light");
            if (light == components->end() || !light->is_object()) {
                continue;
            }
            if (const auto type = light->find("type"); type != light->end() && *type == "spot") {
                components->erase(light);
                continue;
            }
            for (const char* key : {"inner_angle_degrees", "outer_angle_degrees", "fog_strength"}) {
                light->erase(key);
            }
        }
    }
    document["version"] = 10;
    return document;
}

nlohmann::json migrate_scene_v10_to_v11(nlohmann::json document) {
    if (document_version(document) != 10) {
        throw std::invalid_argument(
            "scene migration: version 10 to 11 needs a version 10 document");
    }
    document.erase("time_of_day");
    if (const auto exposure = document.find("exposure");
        exposure != document.end() && exposure->is_object()) {
        for (const char* key : {"adaptive", "min_ev100", "max_ev100", "compensation",
                                "brighten_speed", "darken_speed"}) {
            exposure->erase(key);
        }
    }
    document["version"] = 11;
    return document;
}

nlohmann::json migrate_scene_document(nlohmann::json document) {
    const int version = document_version(document);
    if (version < kOldestSceneFileVersion || version > kSceneFileVersion) {
        throw std::invalid_argument("scene migration: unsupported scene file version " +
                                    std::to_string(version));
    }
    // Each step brings the document one version forward; a later version appends its step.
    if (version == 1) {
        document = migrate_scene_v1_to_v2(std::move(document));
    }
    if (document_version(document) == 2) {
        document = migrate_scene_v2_to_v3(std::move(document));
    }
    if (document_version(document) == 3) {
        document = migrate_scene_v3_to_v4(std::move(document));
    }
    if (document_version(document) == 4) {
        document = migrate_scene_v4_to_v5(std::move(document));
    }
    if (document_version(document) == 5) {
        document = migrate_scene_v5_to_v6(std::move(document));
    }
    if (document_version(document) == 6) {
        document = migrate_scene_v6_to_v7(std::move(document));
    }
    if (document_version(document) == 7) {
        document = migrate_scene_v7_to_v8(std::move(document));
    }
    if (document_version(document) == 8) {
        document = migrate_scene_v8_to_v9(std::move(document));
    }
    if (document_version(document) == 9) {
        document = migrate_scene_v9_to_v10(std::move(document));
    }
    if (document_version(document) == 10) {
        document = migrate_scene_v10_to_v11(std::move(document));
    }
    return document;
}

} // namespace aurore::scene_io
