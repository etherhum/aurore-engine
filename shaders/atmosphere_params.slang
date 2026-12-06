// atmosphere_params.slang - the device-global atmosphere record (ADR-0033 sections 1 and 2,
// 0035:T001a). Included (never compiled alone) by every shader that reads the atmosphere.
//
// The layout must match aurore::lighting::AtmosphereParams byte-for-byte (144 B, the size of the
// storage buffer at set 0, binding 14): tests/test_shader_ports.cpp compiles a probe that includes
// this file and compares every field offset with the C++ struct. Each float3 is followed by the
// scalar that shares its 16-byte row. Lengths in km, coefficients in 1/km, the planet centre at
// the origin, +y up.

static const uint kAtmosphereFlagHasAtmosphere = 1;
// Per frame (0035:T002a): the bound aerial-perspective volume has been written; the lit shader
// applies it.
static const uint kAtmosphereFlagAerialPerspective = 2;

struct AtmosphereParams {
    float bottom_radius;
    float top_radius;
    float rayleigh_exp_scale; // density = exp(altitude * this)
    float mie_exp_scale;
    float3 rayleigh_scattering;
    float mie_phase_g;
    float3 mie_scattering;
    float ozone_center;
    float3 mie_extinction;
    float ozone_half_width;
    float3 ozone_absorption;
    float sun_angular_radius;
    float3 ground_albedo;
    uint flags;
    // The frame's sun and camera (0035:T002): the unit direction toward the sun, its illuminance
    // (lux) at the top of the atmosphere and the camera in the planet frame (km).
    float3 sun_direction;
    float _pad0;
    float3 sun_illuminance;
    float _pad1;
    float3 camera_position;
    float _pad2;
};
