#pragma once

// The fields of the simple components and of the scene's settings, described once (ADR-0054
// Decision 6, 0051:T008): the editor draws them from here. The scene files keep their own code, and
// tests/test_world_fields.cpp compares both. Terrain, Vegetation, materials and the shape of a
// collider are not described.

#include <aurore/core/light_units.hpp>
#include <aurore/core/math.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <glm/gtc/quaternion.hpp>
#include <limits>
#include <span>
#include <variant>

#include "aurore/world/cloud_settings.hpp"
#include "aurore/world/components.hpp"
#include "aurore/world/environment_settings.hpp"
#include "aurore/world/fog_settings.hpp"
#include "aurore/world/particle_settings.hpp"
#include "aurore/world/sky_settings.hpp"
#include "aurore/world/time_of_day.hpp"
#include "aurore/world/weather.hpp"
#include "aurore/world/wind_settings.hpp"

namespace aurore::world {

inline constexpr float kUnlimited = std::numeric_limits<float>::infinity();

// The numbers between `low` and `high`. An excluded bound is not one of them.
struct FieldRange {
    float low = -kUnlimited;
    float high = kUnlimited;
    bool low_excluded = false;
    bool high_excluded = false;

    [[nodiscard]] constexpr bool contains(float value) const noexcept {
        return (low_excluded ? value > low : value >= low) &&
               (high_excluded ? value < high : value <= high);
    }
};

struct FieldChoice {
    const char* name;  // in the scene file
    const char* label; // in the editor
};

// One of several named values.
template <typename Owner> struct ChoiceMember {
    std::span<const FieldChoice> choices;
    std::size_t (*get)(const Owner&) = nullptr;
    void (*set)(Owner&, std::size_t) = nullptr; // null: chosen when the component is created
};

// Three numbers edited as a colour, linear RGB.
template <typename Owner> struct ColorMember {
    std::array<float, 3> Owner::* value;
};

template <typename Owner> struct Field {
    using Member =
        std::variant<float Owner::*, bool Owner::*, core::Vec3 Owner::*,
                     glm::quat Owner::*, // edited as angles in degrees
                     std::array<float, 3> Owner::*, ColorMember<Owner>, ChoiceMember<Owner>>;

    const char* name; // its key in the scene file
    const char* label;
    Member member;
    const char* unit = "";
    const char* help = "";
    FieldRange valid{};   // of each number: what a scene file may hold
    FieldRange offered{}; // what the editor lets one enter, inside `valid`
    // The bounds that another field moves: this one stays at or above `least` of an earlier field,
    // and the editor stops it at `most` of a later one.
    float (*least)(const Owner&) = nullptr;
    float (*most)(const Owner&) = nullptr;
    bool (*shown)(const Owner&) = nullptr; // null: always
    float step = 0.01F;                    // the change per unit that the pointer moves
    float relative_step = 0.0F;            // the same as a part of the value, for large ones
    int decimals = 3;
    bool logarithmic = false; // finer near zero
    bool slider = false;      // shown as a part of its range
};

// In the order in which they are drawn. A field may appear twice, each time for other owners
// (`shown`).
template <typename Owner> [[nodiscard]] std::span<const Field<Owner>> fields_of();
template <> std::span<const Field<Transform>> fields_of<Transform>();
template <> std::span<const Field<Light>> fields_of<Light>();
template <> std::span<const Field<RigidBody>> fields_of<RigidBody>();
template <> std::span<const Field<CharacterController>> fields_of<CharacterController>();
template <> std::span<const Field<Camera>> fields_of<Camera>();
// Its asset is not described: choosing one needs the project.
template <> std::span<const Field<EnvironmentSettings>> fields_of<EnvironmentSettings>();
// Only the fixed exposure is described: the adaptive one has no effect yet (0055:T004).
template <> std::span<const Field<ExposureSettings>> fields_of<ExposureSettings>();
template <> std::span<const Field<TimeOfDay>> fields_of<TimeOfDay>();
template <> std::span<const Field<SkySettings>> fields_of<SkySettings>();
template <> std::span<const Field<FogSettings>> fields_of<FogSettings>();
template <> std::span<const Field<WindSettings>> fields_of<WindSettings>();
template <> std::span<const Field<CloudSettings>> fields_of<CloudSettings>();
template <> std::span<const Field<ParticleSettings>> fields_of<ParticleSettings>();
// Its state is not described: choosing one needs the weather.
template <> std::span<const Field<WeatherStep>> fields_of<WeatherStep>();

// The numbers of `field`; none for a switch, a choice or a rotation.
template <typename Owner>
[[nodiscard]] std::span<float> field_numbers(const Field<Owner>& field, Owner& owner) {
    if (const auto* number = std::get_if<float Owner::*>(&field.member)) {
        return {&(owner.**number), 1};
    }
    if (const auto* vector = std::get_if<core::Vec3 Owner::*>(&field.member)) {
        return {&(owner.**vector).x, 3};
    }
    if (const auto* numbers = std::get_if<std::array<float, 3> Owner::*>(&field.member)) {
        return owner.**numbers;
    }
    if (const auto* color = std::get_if<ColorMember<Owner>>(&field.member)) {
        return owner.*(color->value);
    }
    return {};
}

// After an edit of `field`: brings it into the range the editor offers, and raises the fields that
// must stay above it. A number that is not finite takes its default. The other fields keep their
// values, also those that the editor would not offer.
template <typename Owner> void settle_field(const Field<Owner>& field, Owner& owner) {
    Owner defaults{};
    const std::span<float> numbers = field_numbers(field, owner);
    const std::span<float> fallback = field_numbers(field, defaults);
    for (std::size_t i = 0; i < numbers.size(); ++i) {
        const float value = std::isfinite(numbers[i]) ? numbers[i] : fallback[i];
        numbers[i] = std::clamp(value, field.offered.low, field.offered.high);
    }
    for (const Field<Owner>& other : fields_of<Owner>()) {
        if (other.least != nullptr) {
            float& number = field_numbers(other, owner).front();
            number = std::max(number, other.least(owner));
        }
    }
}

// The limits below are unmeasured initial constants. Every value inside them is one that the scene
// files accept.
inline constexpr float kMinMass = 0.001F; // kilograms (ADR-0025 section 7)
inline constexpr float kMaxMass = 100000.0F;
inline constexpr float kMaxFriction = 10.0F;
inline constexpr float kMinCharacterRadius = 0.05F; // meters (ADR-0028 section 4)
inline constexpr float kMaxCharacterRadius = 5.0F;
inline constexpr float kMaxCharacterHeight = 20.0F;        // at least twice the radius
inline constexpr float kMaxCharacterAcceleration = 100.0F; // m/s^2
inline constexpr float kMaxCharacterJumpHeight = 10.0F;
inline constexpr float kMinCharacterSlopeDegrees = 1.0F;
inline constexpr float kMaxCharacterSlopeDegrees = 89.0F;
inline constexpr float kMaxCharacterStepHeight = 2.0F;
inline constexpr float kMinCameraNearPlane = 0.01F; // meters (ADR-0029 section 1)
inline constexpr float kMaxCameraNearPlane = 10.0F;
inline constexpr float kMaxCameraFarPlane = 10000.0F;
inline constexpr float kMinCameraPlaneGap = 0.01F;       // from the near to the far plane
inline constexpr float kMinCameraPitchGapDegrees = 1.0F; // between the two pitch limits
inline constexpr float kMinCameraSensitivity = 0.0001F;  // radians per `look` count
inline constexpr float kMinCameraCollisionRadius = 0.01F;
inline constexpr float kMinLightRange = 0.01F; // meters
inline constexpr float kMaxLightRange = 1000.0F;
inline constexpr float kMinSpotAngleDegrees = 1.0F; // of the whole outer cone
inline constexpr float kMaxSpotAngleDegrees = 170.0F;
inline constexpr float kMaxLightFogStrength = 10.0F;
// 1000 times the maximum of scene format version 1 (ADR-0033 section 6).
inline constexpr float kMaxLightIntensity = 1000.0F * core::kRelativeIntensityScale;
inline constexpr float kMaxEnvironmentIntensity = 100.0F * core::kRelativeIntensityScale;
inline constexpr float kMaxEnvironmentYawDegrees = 360.0F;
// Thousands of times the Earth's haze a courtyard (0035:T002a).
inline constexpr float kMaxAuthoredAerosolDensity = 10000.0F;
inline constexpr float kMaxAuthoredFogDensity = 1.0F;       // 1/m: hides geometry a few metres away
inline constexpr float kMaxAuthoredFogBaseHeight = 1000.0F; // meters, below zero too
inline constexpr float kMaxAuthoredFogHeightFalloff = 10.0F;
inline constexpr float kMinAuthoredFogNoiseScale = 0.1F; // meters
inline constexpr float kMaxAuthoredFogNoiseScale = 1000.0F;
inline constexpr float kMaxAuthoredWindSpeed = 100.0F;    // m/s, per axis
inline constexpr float kMaxAuthoredCloudDensity = 0.5F;   // 1/m: opaque after a few metres
inline constexpr float kMaxAuthoredWeatherTime = 3600.0F; // s

} // namespace aurore::world
