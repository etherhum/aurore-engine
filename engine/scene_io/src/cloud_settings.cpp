#include <aurore/scene_io/cloud_settings.hpp>

#include <array>
#include <format>
#include <nlohmann/json.hpp>

#include "json_numbers.hpp"

namespace aurore::scene_io {

namespace {

struct Member {
    const char* key;
    float world::CloudSettings::* value;
    float low;
    float high;
};

using Clouds = world::CloudSettings;
constexpr std::array<Member, 10> kMembers{{
    {"low_coverage", &Clouds::low_coverage, 0.0F, 1.0F},
    {"low_kind", &Clouds::low_kind, 0.0F, 1.0F},
    {"low_base_height", &Clouds::low_base_height, 0.0F, world::kMaxCloudBaseHeight},
    {"low_thickness", &Clouds::low_thickness, world::kMinCloudThickness, world::kMaxCloudThickness},
    {"high_coverage", &Clouds::high_coverage, 0.0F, 1.0F},
    {"high_kind", &Clouds::high_kind, 0.0F, 1.0F},
    {"high_base_height", &Clouds::high_base_height, 0.0F, world::kMaxCloudBaseHeight},
    {"high_thickness", &Clouds::high_thickness, world::kMinCloudThickness,
     world::kMaxCloudThickness},
    {"thin_coverage", &Clouds::thin_coverage, 0.0F, 1.0F},
    {"density", &Clouds::density, 0.0F, kUnbounded},
}};

} // namespace

nlohmann::json cloud_settings_to_json(const world::CloudSettings& settings) {
    nlohmann::json json = nlohmann::json::object();
    for (const Member& member : kMembers) {
        json[member.key] = settings.*member.value;
    }
    return json;
}

CloudParse cloud_settings_from_json(const nlohmann::json& value) {
    if (!value.is_object()) {
        return {.settings = std::nullopt, .error = "the clouds entry is not an object"};
    }
    world::CloudSettings settings;
    for (const Member& member : kMembers) {
        if (!read_number(value, member.key, member.low, member.high, false,
                         settings.*member.value)) {
            return {.settings = std::nullopt,
                    .error = std::format("the clouds {} is not a finite number in [{}, {}]",
                                         member.key, member.low, member.high)};
        }
    }
    return {.settings = settings, .error = {}};
}

} // namespace aurore::scene_io
