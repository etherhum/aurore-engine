#include "aurore/world/fields.hpp"

namespace aurore::world {

namespace {

constexpr FieldRange kNotNegative{.low = 0.0F};
constexpr FieldRange kPositive{.low = 0.0F, .low_excluded = true};
constexpr FieldRange kZeroToOne{.low = 0.0F, .high = 1.0F};

// In the order of LightType.
constexpr std::array<FieldChoice, 3> kLightTypes{{
    {.name = "directional", .label = "Directional"},
    {.name = "point", .label = "Point"},
    {.name = "spot", .label = "Spot"},
}};
constexpr std::array<FieldChoice, 3> kMotionTypes{{
    {.name = "static", .label = "Static"},
    {.name = "kinematic", .label = "Kinematic"},
    {.name = "dynamic", .label = "Dynamic"},
}};
constexpr std::array<physics::MotionType, 3> kMotionValues{
    physics::MotionType::Static, physics::MotionType::Kinematic, physics::MotionType::Dynamic};

constexpr bool is_directional(const Light& light) {
    return light.type == LightType::Directional;
}
constexpr bool is_spot(const Light& light) {
    return light.type == LightType::Spot;
}
// It has a position and a range.
constexpr bool is_local(const Light& light) {
    return !is_directional(light);
}
constexpr bool can_cast_shadows(const Light& light) {
    return light.type != LightType::Point;
}

} // namespace

template <> std::span<const Field<Transform>> fields_of<Transform>() {
    static constexpr std::array<Field<Transform>, 3> kFields{{
        {.name = "position", .label = "Position", .member = &Transform::position, .step = 0.05F},
        {.name = "rotation", .label = "Rotation", .member = &Transform::rotation, .step = 1.0F},
        {.name = "scale", .label = "Scale", .member = &Transform::scale, .step = 0.05F},
    }};
    return kFields;
}

// Physical units (ADR-0033 section 5): lux for a directional light, candela for the others.
template <> std::span<const Field<Light>> fields_of<Light>() {
    static constexpr FieldRange kIntensities{.low = 0.0F, .high = kMaxLightIntensity};
    static constexpr FieldRange kConeAngles{.low = 0.0F, .high = 180.0F, .high_excluded = true};
    static constexpr std::array<Field<Light>, 9> kFields{{
        {.name = "type",
         .label = "Type",
         .member =
             ChoiceMember<Light>{
                 .choices = kLightTypes,
                 .get = [](const Light& light) { return static_cast<std::size_t>(light.type); }}},
        {.name = "color",
         .label = "Color",
         .member = ColorMember<Light>{&Light::color},
         .valid = kNotNegative,
         .offered = kNotNegative},
        {.name = "intensity",
         .label = "Intensity",
         .member = &Light::intensity,
         .unit = "lux",
         .valid = kNotNegative,
         .offered = kIntensities,
         .shown = &is_directional,
         .step = 1.0F,
         .relative_step = 0.005F,
         .decimals = 0},
        {.name = "intensity",
         .label = "Intensity",
         .member = &Light::intensity,
         .unit = "cd",
         .valid = kNotNegative,
         .offered = kIntensities,
         .shown = &is_local,
         .step = 1.0F,
         .relative_step = 0.005F,
         .decimals = 0},
        {.name = "range",
         .label = "Range",
         .member = &Light::range,
         .unit = "m",
         .valid = kPositive,
         .offered = {.low = kMinLightRange, .high = kMaxLightRange},
         .shown = &is_local,
         .step = 0.05F,
         .decimals = 2},
        {.name = "inner_angle_degrees",
         .label = "Inner Angle",
         .member = &Light::inner_angle_degrees,
         .unit = "deg",
         .help = "The cone of full brightness. The light fades from here to the outer angle.",
         .valid = kConeAngles,
         .offered = {.low = 0.0F, .high = kMaxSpotAngleDegrees},
         .most = [](const Light& light) { return light.outer_angle_degrees; },
         .shown = &is_spot,
         .step = 0.25F,
         .decimals = 1},
        {.name = "outer_angle_degrees",
         .label = "Outer Angle",
         .member = &Light::outer_angle_degrees,
         .unit = "deg",
         .help = "The whole cone. Nothing outside it is lit.",
         .valid = {.low = 0.0F, .high = 180.0F, .low_excluded = true, .high_excluded = true},
         .offered = {.low = kMinSpotAngleDegrees, .high = kMaxSpotAngleDegrees},
         .least = [](const Light& light) { return light.inner_angle_degrees; },
         .shown = &is_spot,
         .step = 0.25F,
         .decimals = 1},
        {.name = "cast_shadows",
         .label = "Cast Shadows",
         .member = &Light::cast_shadows,
         .shown = &can_cast_shadows},
        {.name = "fog_strength",
         .label = "Fog Strength",
         .member = &Light::fog_strength,
         .help = "How much of this light the fog shows. Surfaces keep theirs.",
         .valid = kNotNegative,
         .offered = {.low = 0.0F, .high = kMaxLightFogStrength},
         .shown = &is_local,
         .decimals = 2},
    }};
    return kFields;
}

template <> std::span<const Field<RigidBody>> fields_of<RigidBody>() {
    static constexpr std::array<Field<RigidBody>, 4> kFields{{
        {.name = "motion_type",
         .label = "Motion",
         .member = ChoiceMember<RigidBody>{
             .choices = kMotionTypes,
             .get =
                 [](const RigidBody& body) {
                     return static_cast<std::size_t>(
                         std::ranges::find(kMotionValues, body.motion_type) -
                         kMotionValues.begin());
                 },
             .set = [](RigidBody& body,
                       std::size_t choice) { body.motion_type = kMotionValues.at(choice); }}},
        {.name = "mass",
         .label = "Mass",
         .member = &RigidBody::mass,
         .unit = "kg",
         .valid = kPositive,
         .offered = {.low = kMinMass, .high = kMaxMass},
         .logarithmic = true},
        {.name = "friction",
         .label = "Friction",
         .member = &RigidBody::friction,
         .valid = kNotNegative,
         .offered = {.low = 0.0F, .high = kMaxFriction}},
        {.name = "restitution",
         .label = "Restitution",
         .member = &RigidBody::restitution,
         .valid = kZeroToOne,
         .offered = kZeroToOne},
    }};
    return kFields;
}

template <> std::span<const Field<CharacterController>> fields_of<CharacterController>() {
    using Owner = CharacterController;
    static constexpr FieldRange kSpeed{.low = 0.0F, .high = kMaxCharacterSpeed};
    static constexpr std::array<Field<Owner>, 8> kFields{{
        {.name = "radius",
         .label = "Radius",
         .member = &Owner::radius,
         .unit = "m",
         .valid = kPositive,
         .offered = {.low = kMinCharacterRadius, .high = kMaxCharacterRadius}},
        {.name = "height",
         .label = "Height",
         .member = &Owner::height,
         .unit = "m",
         .valid = kPositive,
         .offered = {.low = 2.0F * kMinCharacterRadius, .high = kMaxCharacterHeight},
         .least = [](const Owner& character) { return 2.0F * character.radius; }},
        {.name = "walk_speed",
         .label = "Walk Speed",
         .member = &Owner::walk_speed,
         .unit = "m/s",
         .valid = kSpeed,
         .offered = kSpeed,
         .decimals = 2},
        {.name = "run_speed",
         .label = "Run Speed",
         .member = &Owner::run_speed,
         .unit = "m/s",
         .valid = kSpeed,
         .offered = kSpeed,
         .decimals = 2},
        {.name = "acceleration",
         .label = "Acceleration",
         .member = &Owner::acceleration,
         .unit = "m/s2",
         .help = "How fast it reaches its speed on the ground (0: at once).",
         .valid = kNotNegative,
         .offered = {.low = 0.0F, .high = kMaxCharacterAcceleration},
         .step = 0.05F,
         .decimals = 1},
        {.name = "jump_height",
         .label = "Jump Height",
         .member = &Owner::jump_height,
         .unit = "m",
         .valid = kNotNegative,
         .offered = {.low = 0.0F, .high = kMaxCharacterJumpHeight}},
        {.name = "max_slope_degrees",
         .label = "Max Slope",
         .member = &Owner::max_slope_degrees,
         .unit = "deg",
         .valid = {.low = 0.0F, .high = 90.0F, .low_excluded = true, .high_excluded = true},
         .offered = {.low = kMinCharacterSlopeDegrees, .high = kMaxCharacterSlopeDegrees},
         .decimals = 1},
        {.name = "step_height",
         .label = "Step Height",
         .member = &Owner::step_height,
         .unit = "m",
         .valid = kNotNegative,
         .offered = {.low = 0.0F, .high = kMaxCharacterStepHeight}},
    }};
    return kFields;
}

template <> std::span<const Field<Camera>> fields_of<Camera>() {
    static constexpr FieldRange kFov{.low = kMinCameraFovDegrees, .high = kMaxCameraFovDegrees};
    static constexpr FieldRange kDistance{.low = kMinCameraDistance, .high = kMaxCameraDistance};
    static constexpr FieldRange kPivot{.low = 0.0F, .high = kMaxCameraPivotHeight};
    static constexpr FieldRange kDamping{.low = 0.0F, .high = kMaxCameraFollowDamping};
    static constexpr std::array<Field<Camera>, 10> kFields{{
        {.name = "fov_degrees",
         .label = "Field of View",
         .member = &Camera::fov_degrees,
         .unit = "deg",
         .valid = kFov,
         .offered = kFov,
         .step = 0.1F,
         .decimals = 1},
        {.name = "near",
         .label = "Near",
         .member = &Camera::near_plane,
         .unit = "m",
         .valid = kPositive,
         .offered = {.low = kMinCameraNearPlane, .high = kMaxCameraNearPlane},
         .step = 0.001F},
        {.name = "far",
         .label = "Far",
         .member = &Camera::far_plane,
         .unit = "m",
         .valid = kPositive,
         .offered = {.low = kMinCameraNearPlane, .high = kMaxCameraFarPlane},
         .least = [](const Camera& camera) { return camera.near_plane + kMinCameraPlaneGap; },
         .step = 0.5F,
         .decimals = 1},
        {.name = "distance",
         .label = "Distance",
         .member = &Camera::distance,
         .unit = "m",
         .valid = kDistance,
         .offered = kDistance,
         .decimals = 2},
        {.name = "pivot_height",
         .label = "Pivot Height",
         .member = &Camera::pivot_height,
         .unit = "m",
         .valid = kPivot,
         .offered = kPivot,
         .decimals = 2},
        {.name = "min_pitch_degrees",
         .label = "Min Pitch",
         .member = &Camera::min_pitch_degrees,
         .unit = "deg",
         .valid = {.low = -kMaxCameraPitchDegrees,
                   .high = kMaxCameraPitchDegrees,
                   .high_excluded = true},
         .offered = {.low = -kMaxCameraPitchDegrees,
                     .high = kMaxCameraPitchDegrees - kMinCameraPitchGapDegrees},
         .most =
             [](const Camera& camera) {
                 return camera.max_pitch_degrees - kMinCameraPitchGapDegrees;
             },
         .step = 0.1F,
         .decimals = 1},
        {.name = "max_pitch_degrees",
         .label = "Max Pitch",
         .member = &Camera::max_pitch_degrees,
         .unit = "deg",
         .valid = {.low = -kMaxCameraPitchDegrees,
                   .high = kMaxCameraPitchDegrees,
                   .low_excluded = true},
         .offered = {.low = kMinCameraPitchGapDegrees - kMaxCameraPitchDegrees,
                     .high = kMaxCameraPitchDegrees},
         .least =
             [](const Camera& camera) {
                 return camera.min_pitch_degrees + kMinCameraPitchGapDegrees;
             },
         .step = 0.1F,
         .decimals = 1},
        {.name = "sensitivity",
         .label = "Sensitivity",
         .member = &Camera::sensitivity,
         .unit = "rad/count",
         .valid = {.low = 0.0F, .high = kMaxCameraSensitivity, .low_excluded = true},
         .offered = {.low = kMinCameraSensitivity, .high = kMaxCameraSensitivity},
         .step = 0.0001F,
         .decimals = 4},
        {.name = "follow_damping",
         .label = "Follow Damping",
         .member = &Camera::follow_damping,
         .unit = "s",
         .valid = kDamping,
         .offered = kDamping,
         .decimals = 2},
        {.name = "collision_radius",
         .label = "Collision Radius",
         .member = &Camera::collision_radius,
         .unit = "m",
         .valid = {.low = 0.0F, .high = kMaxCameraCollisionRadius, .low_excluded = true},
         .offered = {.low = kMinCameraCollisionRadius, .high = kMaxCameraCollisionRadius},
         .step = 0.001F},
    }};
    return kFields;
}

template <> std::span<const Field<EnvironmentSettings>> fields_of<EnvironmentSettings>() {
    using Owner = EnvironmentSettings;
    static constexpr std::array<Field<Owner>, 3> kFields{{
        {.name = "intensity",
         .label = "Intensity",
         .member = &Owner::intensity,
         .valid = kNotNegative,
         .offered = {.low = 0.0F, .high = kMaxEnvironmentIntensity},
         .step = 1.0F,
         .relative_step = 0.005F,
         .decimals = 0},
        {.name = "yaw_degrees",
         .label = "Yaw",
         .member = &Owner::yaw_degrees,
         .unit = "deg",
         .offered = {.low = -kMaxEnvironmentYawDegrees, .high = kMaxEnvironmentYawDegrees},
         .step = 0.5F,
         .decimals = 1},
        {.name = "visible",
         .label = "Show as background",
         .member = &Owner::visible,
         .help = "Draws the environment behind the scene in the lit view (the unlit view keeps its "
                 "flat background)."},
    }};
    return kFields;
}

template <> std::span<const Field<ExposureSettings>> fields_of<ExposureSettings>() {
    using Owner = ExposureSettings;
    static constexpr FieldRange kRange{.low = core::kMinEv100, .high = core::kMaxEv100};
    static constexpr FieldRange kCompensation{.low = -10.0F, .high = 10.0F};
    static constexpr FieldRange kSpeed{.low = 0.05F, .high = 100.0F};
    static constexpr auto kAdapts = [](const Owner& exposure) { return exposure.adaptive; };
    static constexpr std::array<Field<Owner>, 7> kFields{{
        {.name = "adaptive",
         .label = "Adapts to the image",
         .member = &Owner::adaptive,
         .help = "The brightness follows what the camera sees, as an eye does."},
        {.name = "ev100",
         .label = "Exposure",
         .member = &Owner::ev100,
         .unit = "EV100",
         .help = "Higher values darken the lit view (15: a sunny day, about 9: an interior).",
         .valid = kRange,
         .offered = kRange,
         .shown = [](const Owner& exposure) { return !exposure.adaptive; },
         .step = 0.05F,
         .decimals = 2},
        {.name = "min_ev100",
         .label = "Darkest place",
         .member = &Owner::min_ev100,
         .unit = "EV100",
         .help = "It brightens no further than this. A higher value keeps a night dark.",
         .valid = kRange,
         .offered = kRange,
         .most = [](const Owner& exposure) { return exposure.max_ev100; },
         .shown = kAdapts,
         .step = 0.05F,
         .decimals = 2},
        {.name = "max_ev100",
         .label = "Brightest place",
         .member = &Owner::max_ev100,
         .unit = "EV100",
         .help = "It darkens no further than this (15: a sunny day).",
         .valid = kRange,
         .offered = kRange,
         .least = [](const Owner& exposure) { return exposure.min_ev100; },
         .shown = kAdapts,
         .step = 0.05F,
         .decimals = 2},
        {.name = "compensation",
         .label = "Compensation",
         .member = &Owner::compensation,
         .unit = "EV",
         .help = "Above 0 brightens the image, below 0 darkens it.",
         .valid = kCompensation,
         .offered = kCompensation,
         .shown = kAdapts,
         .step = 0.02F,
         .decimals = 2},
        {.name = "brighten_speed",
         .label = "Brightening",
         .member = &Owner::brighten_speed,
         .unit = "EV/s",
         .help = "How fast the image brightens after a step into a darker place.",
         .valid = kSpeed,
         .offered = kSpeed,
         .shown = kAdapts,
         .step = 0.02F,
         .decimals = 2},
        {.name = "darken_speed",
         .label = "Darkening",
         .member = &Owner::darken_speed,
         .unit = "EV/s",
         .help = "How fast it darkens after a step into a brighter place.",
         .valid = kSpeed,
         .offered = kSpeed,
         .shown = kAdapts,
         .step = 0.02F,
         .decimals = 2},
    }};
    return kFields;
}

template <> std::span<const Field<TimeOfDay>> fields_of<TimeOfDay>() {
    using Owner = TimeOfDay;
    static constexpr FieldRange kHours{.low = 0.0F, .high = kHoursPerDay};
    static constexpr FieldRange kLength{.low = kMinDayMinutes, .high = kMaxDayMinutes};
    static constexpr FieldRange kElevation{.low = 5.0F, .high = 90.0F};
    static constexpr FieldRange kTurn{.low = -360.0F, .high = 360.0F};
    static constexpr std::array<Field<Owner>, 6> kFields{{
        {.name = "hour",
         .label = "Hour",
         .member = &Owner::hour,
         .unit = "h",
         .help = "The sun rises at 6, stands highest at 12 and sets at 18. Play starts here.",
         .valid = kHours,
         .offered = kHours,
         .step = 0.02F,
         .decimals = 2,
         .slider = true},
        {.name = "passes",
         .label = "Passes in Play",
         .member = &Owner::passes,
         .help = "Off, the sun stands still at this hour."},
        {.name = "day_minutes",
         .label = "Length of a day",
         .member = &Owner::day_minutes,
         .unit = "min",
         .help = "How long a whole day and night take in Play.",
         .valid = kLength,
         .offered = kLength,
         .shown = [](const Owner& time) { return time.passes; },
         .step = 0.05F,
         .relative_step = 0.01F,
         .decimals = 1,
         .logarithmic = true},
        {.name = "noon_elevation_degrees",
         .label = "Height at noon",
         .member = &Owner::noon_elevation_degrees,
         .unit = "deg",
         .help = "How high the sun stands at noon: low in winter or far north, 90 overhead.",
         .valid = kElevation,
         .offered = kElevation,
         .step = 0.2F,
         .decimals = 1},
        {.name = "north_degrees",
         .label = "North",
         .member = &Owner::north_degrees,
         .unit = "deg",
         .help = "Turns the path of the sun. At 0 north is -Z and the sun rises towards +X.",
         .valid = kTurn,
         .offered = kTurn,
         .step = 0.5F,
         .decimals = 1},
        {.name = "moon_phase",
         .label = "Moon phase",
         .member = &Owner::moon_phase,
         .help = "0 is a new moon, 0.5 a full moon that rises when the sun sets.",
         .valid = kZeroToOne,
         .offered = kZeroToOne,
         .step = 0.005F,
         .decimals = 2,
         .slider = true},
    }};
    return kFields;
}

template <> std::span<const Field<SkySettings>> fields_of<SkySettings>() {
    static constexpr std::array<Field<SkySettings>, 2> kFields{{
        {.name = "aerosol_density",
         .label = "Aerosol density",
         .member = &SkySettings::aerosol_density,
         .help = "Haze: 1 is the Earth's; hundreds to thousands haze a courtyard.",
         .valid = kNotNegative,
         .offered = {.low = 0.0F, .high = kMaxAuthoredAerosolDensity},
         .relative_step = 0.01F,
         .decimals = 2,
         .logarithmic = true},
        {.name = "ground_albedo",
         .label = "Ground albedo",
         .member = ColorMember<SkySettings>{&SkySettings::ground_albedo},
         .valid = kZeroToOne,
         .offered = kZeroToOne},
    }};
    return kFields;
}

template <> std::span<const Field<FogSettings>> fields_of<FogSettings>() {
    using Owner = FogSettings;
    static constexpr FieldRange kAnisotropy{.low = -kFogMaxAnisotropy, .high = kFogMaxAnisotropy};
    static constexpr FieldRange kVolumetric{.low = kFogMinVolumetricDistance,
                                            .high = kFogMaxVolumetricDistance};
    static constexpr std::array<Field<Owner>, 8> kFields{{
        {.name = "density",
         .label = "Density",
         .member = &Owner::density,
         .unit = "1/m",
         .help = "Extinction at and below the base height: 0.01 is light haze, 0.1 thick fog.",
         .valid = kNotNegative,
         .offered = {.low = 0.0F, .high = kMaxAuthoredFogDensity},
         .step = 0.0005F,
         .decimals = 4,
         .logarithmic = true},
        {.name = "base_height",
         .label = "Base height",
         .member = &Owner::base_height,
         .unit = "m",
         .help = "The fog is constant below it and thins above it.",
         .offered = {.low = -kMaxAuthoredFogBaseHeight, .high = kMaxAuthoredFogBaseHeight},
         .step = 0.05F,
         .decimals = 2},
        {.name = "height_falloff",
         .label = "Height falloff",
         .member = &Owner::height_falloff,
         .unit = "1/m",
         .help = "How fast the fog thins above the base height (0: the same everywhere).",
         .valid = kNotNegative,
         .offered = {.low = 0.0F, .high = kMaxAuthoredFogHeightFalloff},
         .step = 0.005F,
         .logarithmic = true},
        {.name = "albedo",
         .label = "Albedo",
         .member = ColorMember<Owner>{&Owner::albedo},
         .valid = kZeroToOne,
         .offered = kZeroToOne},
        {.name = "anisotropy",
         .label = "Anisotropy",
         .member = &Owner::anisotropy,
         .help = "Forward scattering toward the light above 0 (bright halos around the sun and the "
                 "lamps).",
         .valid = kAnisotropy,
         .offered = kAnisotropy,
         .step = 0.005F},
        {.name = "noise_strength",
         .label = "Noise strength",
         .member = &Owner::noise_strength,
         .help = "How much the drifting noise breaks the fog up.",
         .valid = kZeroToOne,
         .offered = kZeroToOne,
         .step = 0.005F},
        {.name = "noise_scale",
         .label = "Noise scale",
         .member = &Owner::noise_scale,
         .unit = "m",
         .help = "The size of the noise's features.",
         .valid = kPositive,
         .offered = {.low = kMinAuthoredFogNoiseScale, .high = kMaxAuthoredFogNoiseScale},
         .step = 0.1F,
         .decimals = 2,
         .logarithmic = true},
        {.name = "volumetric_distance",
         .label = "Volumetric distance",
         .member = &Owner::volumetric_distance,
         .unit = "m",
         .help = "The fog is volumetric (shafts, lamps) up to this distance and analytic beyond.",
         .valid = kVolumetric,
         .offered = kVolumetric,
         .step = 0.5F,
         .decimals = 1,
         .logarithmic = true},
    }};
    return kFields;
}

template <> std::span<const Field<WindSettings>> fields_of<WindSettings>() {
    static constexpr std::array<Field<WindSettings>, 2> kFields{{
        {.name = "velocity",
         .label = "Velocity",
         .member = &WindSettings::velocity,
         .unit = "m/s",
         .offered = {.low = -kMaxAuthoredWindSpeed, .high = kMaxAuthoredWindSpeed},
         .step = 0.05F,
         .decimals = 2},
        {.name = "gustiness",
         .label = "Gustiness",
         .member = &WindSettings::gustiness,
         .valid = kZeroToOne,
         .offered = kZeroToOne,
         .decimals = 2,
         .slider = true},
    }};
    return kFields;
}

template <> std::span<const Field<CloudSettings>> fields_of<CloudSettings>() {
    using Owner = CloudSettings;
    static constexpr FieldRange kBase{.low = 0.0F, .high = kMaxCloudBaseHeight};
    static constexpr FieldRange kThickness{.low = kMinCloudThickness, .high = kMaxCloudThickness};
    static constexpr std::array<Field<Owner>, 10> kFields{{
        {.name = "low_coverage",
         .label = "Low coverage",
         .member = &Owner::low_coverage,
         .help = "The part of the sky that the low clouds cover (0: none).",
         .valid = kZeroToOne,
         .offered = kZeroToOne,
         .decimals = 2,
         .slider = true},
        {.name = "low_kind",
         .label = "Low kind",
         .member = &Owner::low_kind,
         .help = "0: flat, 0.5: heaped, 1: towering.",
         .valid = kZeroToOne,
         .offered = kZeroToOne,
         .decimals = 2,
         .slider = true},
        {.name = "low_base_height",
         .label = "Low base height",
         .member = &Owner::low_base_height,
         .unit = "m",
         .valid = kBase,
         .offered = kBase,
         .step = 10.0F,
         .decimals = 0},
        {.name = "low_thickness",
         .label = "Low thickness",
         .member = &Owner::low_thickness,
         .unit = "m",
         .valid = kThickness,
         .offered = kThickness,
         .step = 10.0F,
         .decimals = 0},
        {.name = "high_coverage",
         .label = "High coverage",
         .member = &Owner::high_coverage,
         .help = "The part of the sky that the high clouds cover (0: none).",
         .valid = kZeroToOne,
         .offered = kZeroToOne,
         .decimals = 2,
         .slider = true},
        {.name = "high_kind",
         .label = "High kind",
         .member = &Owner::high_kind,
         .help = "0: flat, 0.5: heaped, 1: towering.",
         .valid = kZeroToOne,
         .offered = kZeroToOne,
         .decimals = 2,
         .slider = true},
        {.name = "high_base_height",
         .label = "High base height",
         .member = &Owner::high_base_height,
         .unit = "m",
         .valid = kBase,
         .offered = kBase,
         .step = 10.0F,
         .decimals = 0},
        {.name = "high_thickness",
         .label = "High thickness",
         .member = &Owner::high_thickness,
         .unit = "m",
         .valid = kThickness,
         .offered = kThickness,
         .step = 10.0F,
         .decimals = 0},
        {.name = "thin_coverage",
         .label = "Thin coverage",
         .member = &Owner::thin_coverage,
         .help = "The part of the sky that the thin clouds at 8 km cover (0: none).",
         .valid = kZeroToOne,
         .offered = kZeroToOne,
         .decimals = 2,
         .slider = true},
        {.name = "density",
         .label = "Density",
         .member = &Owner::density,
         .unit = "1/m",
         .help = "Extinction in the heart of a cloud: 0.01 is a veil, 0.1 a dark cloud.",
         .valid = kNotNegative,
         .offered = {.low = 0.0F, .high = kMaxAuthoredCloudDensity},
         .step = 0.0005F,
         .decimals = 4,
         .logarithmic = true},
    }};
    return kFields;
}

template <> std::span<const Field<ParticleSettings>> fields_of<ParticleSettings>() {
    using Owner = ParticleSettings;
    static constexpr std::array<Field<Owner>, 7> kFields{{
        {.name = "dust",
         .label = "Dust",
         .member = &Owner::dust,
         .help = "Fine specks that drift with the wind and shine in the sun.",
         .valid = kZeroToOne,
         .offered = kZeroToOne,
         .decimals = 2,
         .slider = true},
        {.name = "pollen",
         .label = "Pollen",
         .member = &Owner::pollen,
         .help = "Larger, lighter specks than dust.",
         .valid = kZeroToOne,
         .offered = kZeroToOne,
         .decimals = 2,
         .slider = true},
        {.name = "leaves",
         .label = "Leaves",
         .member = &Owner::leaves,
         .help = "Leaves that fall from the trees near the camera and lie on the ground.",
         .valid = kZeroToOne,
         .offered = kZeroToOne,
         .decimals = 2,
         .slider = true},
        {.name = "rain",
         .label = "Rain",
         .member = &Owner::rain,
         .help = "Rain, which wets what lies under the open sky.",
         .valid = kZeroToOne,
         .offered = kZeroToOne,
         .decimals = 2,
         .slider = true},
        {.name = "snow",
         .label = "Snow",
         .member = &Owner::snow,
         .help = "Flakes that fall slowly.",
         .valid = kZeroToOne,
         .offered = kZeroToOne,
         .decimals = 2,
         .slider = true},
        {.name = "leaf_color_first",
         .label = "Leaf color, first",
         .member = ColorMember<Owner>{&Owner::leaf_color_first},
         .help = "Each leaf has a colour between the two.",
         .valid = kZeroToOne,
         .offered = kZeroToOne},
        {.name = "leaf_color_second",
         .label = "Leaf color, second",
         .member = ColorMember<Owner>{&Owner::leaf_color_second},
         .help = "Each leaf has a colour between the two.",
         .valid = kZeroToOne,
         .offered = kZeroToOne},
    }};
    return kFields;
}

template <> std::span<const Field<WeatherStep>> fields_of<WeatherStep>() {
    static constexpr std::array<Field<WeatherStep>, 2> kFields{{
        {.name = "hold",
         .label = "Hold",
         .member = &WeatherStep::hold,
         .unit = "s",
         .help = "How long the weather stays in this state.",
         .valid = kNotNegative,
         .offered = {.low = 0.0F, .high = kMaxAuthoredWeatherTime},
         .step = 0.5F,
         .decimals = 1},
        {.name = "transition",
         .label = "Transition",
         .member = &WeatherStep::transition,
         .unit = "s",
         .help = "How long the change to the next state takes.",
         .valid = {.low = kMinWeatherTransition},
         .offered = {.low = kMinWeatherTransition, .high = kMaxAuthoredWeatherTime},
         .step = 0.5F,
         .decimals = 1},
    }};
    return kFields;
}

} // namespace aurore::world
