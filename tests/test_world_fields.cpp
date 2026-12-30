// 0051:T008 (spec R7, ADR-0054 Decision 6): the description of the fields and the code of the scene
// files agree: the same keys, the same names of choices and the same limits.

#include <aurore/scene_io/cloud_settings.hpp>
#include <aurore/scene_io/component_serialization.hpp>
#include <aurore/scene_io/environment_settings.hpp>
#include <aurore/scene_io/fog_settings.hpp>
#include <aurore/scene_io/particle_settings.hpp>
#include <aurore/scene_io/sky_settings.hpp>
#include <aurore/scene_io/weather.hpp>
#include <aurore/scene_io/wind_settings.hpp>
#include <aurore/world/fields.hpp>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <variant>

namespace scene_io = aurore::scene_io;
namespace world = aurore::world;
using nlohmann::json;

namespace {

// Far beyond the limits of the editor, and a number that a scene file may hold.
constexpr float kFar = 1.0e30F;

template <typename Component> json component_json(const Component& component) {
    json value;
    world::to_json(value, component);
    return value;
}

// The scene file's code for one owner: writes it, and reads it back (nullopt: refused).
json write(const world::Transform& value) {
    return component_json(value);
}
std::optional<world::Transform> read(const json& value, const world::Transform& /*as*/) {
    world::Transform transform;
    world::from_json(value, transform);
    return transform;
}

template <typename Result> auto optional_of(Result result) {
    using Value = typename Result::value_type;
    return result ? std::optional<Value>(*result) : std::nullopt;
}
json write(const world::Light& value) {
    return component_json(value);
}
auto read(const json& value, const world::Light& /*as*/) {
    return optional_of(world::light_from_json(value));
}
json write(const world::RigidBody& value) {
    return component_json(value);
}
auto read(const json& value, const world::RigidBody& /*as*/) {
    return optional_of(world::rigid_body_from_json(value));
}
json write(const world::CharacterController& value) {
    return component_json(value);
}
auto read(const json& value, const world::CharacterController& /*as*/) {
    return optional_of(world::character_controller_from_json(value));
}
json write(const world::Camera& value) {
    return component_json(value);
}
auto read(const json& value, const world::Camera& /*as*/) {
    return optional_of(world::camera_from_json(value));
}
json write(const world::EnvironmentSettings& value) {
    return scene_io::environment_settings_to_json(value);
}
auto read(const json& value, const world::EnvironmentSettings& /*as*/) {
    return scene_io::environment_settings_from_json(value).settings;
}
json write(const world::ExposureSettings& value) {
    return scene_io::exposure_settings_to_json(value);
}
auto read(const json& value, const world::ExposureSettings& /*as*/) {
    return scene_io::exposure_settings_from_json(value).settings;
}
json write(const world::TimeOfDay& value) {
    return scene_io::time_of_day_to_json(value);
}
auto read(const json& value, const world::TimeOfDay& /*as*/) {
    return scene_io::time_of_day_from_json(value).settings;
}
json write(const world::SkySettings& value) {
    return scene_io::sky_settings_to_json(value);
}
auto read(const json& value, const world::SkySettings& /*as*/) {
    return scene_io::sky_settings_from_json(value).settings;
}
json write(const world::FogSettings& value) {
    return scene_io::fog_settings_to_json(value);
}
auto read(const json& value, const world::FogSettings& /*as*/) {
    return scene_io::fog_settings_from_json(value).settings;
}
json write(const world::WindSettings& value) {
    return scene_io::wind_settings_to_json(value);
}
auto read(const json& value, const world::WindSettings& /*as*/) {
    return scene_io::wind_settings_from_json(value).settings;
}
json write(const world::CloudSettings& value) {
    return scene_io::cloud_settings_to_json(value);
}
auto read(const json& value, const world::CloudSettings& /*as*/) {
    return scene_io::cloud_settings_from_json(value).settings;
}
json write(const world::ParticleSettings& value) {
    return scene_io::particle_settings_to_json(value);
}
auto read(const json& value, const world::ParticleSettings& /*as*/) {
    return scene_io::particle_settings_from_json(value).settings;
}
json write(const world::WeatherStep& value) {
    return scene_io::weather_to_json({.states = {{}}, .sequence = {value}}).at("sequence").at(0);
}
std::optional<world::WeatherStep> read(const json& value, const world::WeatherStep& /*as*/) {
    const auto weather =
        scene_io::weather_from_json({{"states", {{{"name", ""}}}}, {"sequence", {value}}}).settings;
    return weather ? std::optional(weather->sequence.at(0)) : std::nullopt;
}

// `owner` with `value` as the number `index` of `field`: the file accepts it and reads it back.
template <typename Owner>
bool file_accepts(const world::Field<Owner>& field, Owner owner, std::size_t index, float value) {
    world::field_numbers(field, owner)[index] = value;
    std::optional<Owner> loaded = read(write(owner), owner);
    if (!loaded.has_value()) {
        return false;
    }
    CHECK(world::field_numbers(field, *loaded)[index] == value);
    return true;
}

template <typename Owner>
void check_limits(const world::Field<Owner>& field, const Owner& owner, std::size_t index) {
    const world::FieldRange& valid = field.valid;
    if (std::isfinite(valid.low)) {
        CHECK(file_accepts(field, owner, index, valid.low) == !valid.low_excluded);
        CHECK_FALSE(file_accepts(field, owner, index, std::nextafter(valid.low, -kFar)));
        CHECK(file_accepts(field, owner, index, valid.low + 1.0e-4F));
    } else {
        CHECK(file_accepts(field, owner, index, -kFar));
    }
    if (std::isfinite(valid.high)) {
        CHECK(file_accepts(field, owner, index, valid.high) == !valid.high_excluded);
        CHECK_FALSE(file_accepts(field, owner, index, std::nextafter(valid.high, kFar)));
        CHECK(file_accepts(field, owner, index, std::nextafter(valid.high, -kFar)));
    } else {
        CHECK(file_accepts(field, owner, index, kFar));
    }
    // What the editor offers is inside, and so is the default there.
    CHECK(valid.contains(field.offered.low));
    CHECK(valid.contains(field.offered.high));
    CHECK(field.offered.low < field.offered.high);
    Owner defaults{};
    if (field.shown == nullptr || field.shown(defaults)) {
        CHECK(field.offered.contains(world::field_numbers(field, defaults)[index]));
    }
}

// `wide` is an owner whose other fields leave each field its whole range. `other_keys` are those of
// the file that are not described.
template <typename Owner>
void check_owner(const Owner& wide, const std::set<std::string>& other_keys = {}) {
    std::set<std::string> described = other_keys;
    for (const world::Field<Owner>& field : world::fields_of<Owner>()) {
        CAPTURE(field.name);
        described.insert(field.name);
        CHECK_FALSE(std::string(field.label).empty());
        if (field.shown != nullptr && !field.shown(wide)) {
            continue;
        }
        const json before = write(wide);
        REQUIRE(before.contains(field.name));
        Owner probe = wide;
        const std::size_t count = world::field_numbers(field, probe).size();
        for (std::size_t i = 0; i < count; ++i) {
            CAPTURE(i);
            check_limits(field, wide, i);
        }
        // An edit through the description changes this key of the file and no other.
        Owner edited = wide;
        if (count > 0) {
            float& number = world::field_numbers(field, edited).back();
            number = std::nextafter(number, number < field.valid.high ? kFar : -kFar);
        } else if (const auto* flag = std::get_if<bool Owner::*>(&field.member)) {
            edited.** flag = !(edited.**flag);
        } else if (const auto* rotation = std::get_if<glm::quat Owner::*>(&field.member)) {
            edited.** rotation = glm::quat(0.5F, 0.5F, 0.5F, 0.5F);
        } else {
            const auto& choice = std::get<world::ChoiceMember<Owner>>(field.member);
            REQUIRE(choice.get(wide) < choice.choices.size());
            CHECK(before[field.name] == choice.choices[choice.get(wide)].name);
            if (choice.set == nullptr) {
                continue;
            }
            for (std::size_t i = 0; i < choice.choices.size(); ++i) {
                choice.set(edited, i);
                CHECK(choice.get(edited) == i);
                CHECK(write(edited)[field.name] == choice.choices[i].name);
            }
            choice.set(edited, choice.get(wide) == 0 ? 1 : 0);
        }
        json after = write(edited);
        CHECK(after[field.name] != before[field.name]);
        after[field.name] = before[field.name];
        CHECK(after == before);
    }
    std::set<std::string> keys;
    const json written = write(wide);
    for (const auto& item : written.items()) {
        keys.insert(item.key());
    }
    CHECK(keys == described);
}

} // namespace

TEST_CASE("the described fields are the keys of the scene files, with their limits",
          "[world][scene_io]") {
    SECTION("Transform") {
        check_owner(world::Transform{});
    }
    SECTION("Light") {
        check_owner(world::default_light(world::LightType::Directional));
        check_owner(world::default_light(world::LightType::Point));
        // The angles leave each other their whole range.
        check_owner(world::Light{.type = world::LightType::Spot,
                                 .range = 1.0F,
                                 .inner_angle_degrees = 0.0F,
                                 .outer_angle_degrees = std::nextafter(180.0F, 0.0F)});
    }
    SECTION("RigidBody") {
        check_owner(world::RigidBody{});
    }
    SECTION("CharacterController") {
        // The height is at least twice the radius.
        check_owner(world::CharacterController{.radius = 0.1F / kFar, .height = 3.0F * kFar});
    }
    SECTION("Camera") {
        check_owner(world::Camera{.near_plane = 0.1F / kFar,
                                  .far_plane = 3.0F * kFar,
                                  .min_pitch_degrees = -world::kMaxCameraPitchDegrees,
                                  .max_pitch_degrees = world::kMaxCameraPitchDegrees});
    }
    SECTION("the environment") {
        const auto id = aurore::core::AssetId::from_string("11111111-2222-4333-8444-555555555555");
        check_owner(world::EnvironmentSettings{.asset = id}, {"asset"});
    }
    SECTION("the exposure, the sky, the fog and the wind") {
        check_owner(world::ExposureSettings{});
        // The limits leave each other their whole range.
        check_owner(world::ExposureSettings{.adaptive = true,
                                            .min_ev100 = aurore::core::kMinEv100,
                                            .max_ev100 = aurore::core::kMaxEv100});
        check_owner(world::TimeOfDay{});
        check_owner(world::SkySettings{});
        check_owner(world::FogSettings{});
        check_owner(world::WindSettings{});
    }
    SECTION("the clouds, the particles and the steps of the weather") {
        check_owner(world::CloudSettings{});
        check_owner(world::ParticleSettings{});
        check_owner(world::WeatherStep{}, {"state"});
    }
}

TEST_CASE("settling an edited field leaves the values of the others", "[world]") {
    // A file may hold more than the editor offers: only what was edited is brought into its range.
    world::Light light = world::default_light(world::LightType::Point);
    light.range = 5000.0F;
    light.intensity = -1.0F;
    for (const world::Field<world::Light>& field : world::fields_of<world::Light>()) {
        if (std::string(field.name) == "intensity") {
            world::settle_field(field, light);
        }
    }
    CHECK(light.intensity == 0.0F);
    CHECK(light.range == 5000.0F);
}

TEST_CASE("the inner angle of a spot stays at or below the outer one", "[world]") {
    const auto field = [](std::string_view name) -> const world::Field<world::Light>& {
        return *std::ranges::find_if(world::fields_of<world::Light>(),
                                     [&](const auto& each) { return each.name == name; });
    };
    world::Light spot = world::default_light(world::LightType::Spot);
    // The editor stops each one at the other.
    CHECK(field("inner_angle_degrees").most(spot) == 45.0F);
    CHECK(field("outer_angle_degrees").least(spot) == 30.0F);
    // An edit that passes it all the same, such as one shared by a group, moves the outer one.
    spot.inner_angle_degrees = 70.0F;
    world::settle_field(field("inner_angle_degrees"), spot);
    CHECK(spot.inner_angle_degrees == 70.0F);
    CHECK(spot.outer_angle_degrees == 70.0F);
    spot.outer_angle_degrees = 20.0F;
    world::settle_field(field("outer_angle_degrees"), spot);
    CHECK(spot.outer_angle_degrees == 70.0F);
}
