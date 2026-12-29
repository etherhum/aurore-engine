// layouts/atmosphere.slang - the atmosphere record (ADR-0033 sections 1 and 2) and its lookups' push
// constants. Lengths in km, coefficients in 1/km, the planet centre at the origin, +y up.
import attributes;
import packed;

// AtmosphereParams::flags. The second is per frame (0035:T002a): the bound aerial-perspective volume
// has been written, so the post pass applies it.
static const uint kAtmosphereFlagHasAtmosphere = 1;
static const uint kAtmosphereFlagAerialPerspective = 2;
// Also per frame (ADR-0059): the sky has a moon and stars, so it takes its light from both rows below,
// and the moon is the key light, whose row is the first.
static const uint kAtmosphereFlagNight = 4;
static const uint kAtmosphereFlagMoonIsKey = 8;

// The aerial-perspective volume: texels per side and integration steps per slice.
static const uint kAtmosphereAerialPerspectiveSize = 32;
static const uint kAtmosphereAerialPerspectiveStepsPerSlice = 4;

struct AtmosphereParams {
    float bottom_radius;
    float top_radius;
    float rayleigh_exp_scale; // density = exp(altitude * this), -1 / scale height
    float mie_exp_scale;
    float3 rayleigh_scattering;
    float mie_phase_g; // Cornette-Shanks asymmetry
    float3 mie_scattering;
    float ozone_center; // altitude of the ozone tent's peak
    float3 mie_extinction;
    float ozone_half_width; // the tent is zero this far from its peak
    float3 ozone_absorption;
    float sun_angular_radius; // radians
    float3 ground_albedo;
    uint flags; // kAtmosphereFlag*
    // The frame's key light and camera (0035:T002): the unit direction toward the sun, or toward the
    // moon while that is the key light, its illuminance (lux) at the top of the atmosphere and the
    // camera in the planet frame.
    float3 sun_direction;
    // The sky view holds the luminance per unit illuminance times this: a sun far below the horizon
    // leaves too little for a half float.
    [CppDefault("1.0F")] float sun_lookup_scale;
    float3 sun_illuminance;
    // The part of the key light that the scene and the clouds get, below 1 while it takes over.
    [CppDefault("1.0F")] float key_strength;
    float3 camera_position;
    float _pad0;
    // The other source with kAtmosphereFlagNight: the moon by day, the sun by night.
    float3 other_direction;
    [CppDefault("1.0F")] float other_lookup_scale;
    float3 other_illuminance;
    float _pad1;
    // What the luminance in the aerial-perspective volume is multiplied by: the sun's illuminance, or
    // with kAtmosphereFlagNight one value for both sources.
    float3 haze_illuminance;
    float _pad2;
    // The rotation (a quaternion, xyzw) from the stars' frame to the world's.
    float4 stars;
};

// atmosphere_transmittance.comp.slang.
struct TransmittancePushConstants {
    uint width;
    uint height;
    uint steps;
    uint _pad0;
};

// atmosphere_multi_scattering.comp.slang.
struct MultiScatteringPushConstants {
    uint size;
    uint directions;
    uint steps;
    uint _pad0;
    float transmittance_width;
    float transmittance_height;
    float _pad1;
    float _pad2;
};

// atmosphere_sky_view.comp.slang.
struct SkyViewPushConstants {
    uint width;
    uint height;
    uint steps;
    uint _pad0;
    float transmittance_width;
    float transmittance_height;
    float multi_scattering_size;
    float _pad1;
};

// atmosphere_aerial_perspective.comp.slang: the camera ray basis (BackgroundPushConstants') and the
// volume's and lookups' sizes.
struct AerialPerspectivePushConstants {
    PackedFloat3 forward;
    float transmittance_width;
    PackedFloat3 right_scaled;
    float transmittance_height;
    PackedFloat3 up_scaled;
    float multi_scattering_size;
    uint size;
    uint steps_per_slice;
    uint _pad0;
    uint _pad1;
};

// atmosphere_sky_cube.comp.slang: the camera and light rows of the frame that wrote the sky view. An
// illuminance is that at the top of the atmosphere over the sky view's scale.
struct SkyCubePushConstants {
    PackedFloat3 camera_position; // km from the planet's centre
    uint face_size;
    PackedFloat3 sun_direction; // unit, toward the key light
    float bottom_radius;
    PackedFloat3 sun_illuminance;
    uint source_count; // 2 with a moon
    PackedFloat3 other_direction;
    float _pad0;
    PackedFloat3 other_illuminance;
    float _pad1;
};
