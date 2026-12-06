// environment_params.slang - the device-global environment record (ADR-0023 sections 3 and 4,
// 0024:T003). Included (never compiled alone) by the shader that lights with the environment.
//
// The layout must match aurore::lighting::EnvironmentParams byte-for-byte (176 B, the size of the
// storage buffer at set 0, binding 9): tests/test_shader_ports.cpp compiles a probe that
// includes this file and compares every field offset with the C++ struct, so a change to either
// side fails a test. Scalar pads, not a float3 (a float3 pad would be aligned to 16 and move the
// following members, the failure LightData once had).

static const uint kEnvironmentFlagHasEnvironment = 1;

struct EnvironmentParams {
    // Nine RGB coefficients of the cosine-convolved diffuse spherical harmonics, with the basis
    // constants and the lobe weights already folded in: evaluate_environment_diffuse_sh() below is
    // a plain polynomial and returns irradiance / pi, so diffuse = albedo * that.
    float4 diffuse_sh[9];
    float intensity;
    float yaw_cos;
    float yaw_sin;
    float mip_count;
    uint flags;
    // EV100 minus the default 15 (ADR-0033 section 5, 0035:T001b); zero is the default exposure.
    float ev100_offset;
    uint _pad1;
    uint _pad2;
};

// The radiance multiplier of the scene's exposure, 1 / (1.2 * 2^EV100) (core::exposure_from_ev100):
// the lit and background shaders apply it before the tone map. kDefaultExposure is the value at
// EV100 15 (core::kDefaultEv100); kRelativeIntensityScale = 1 / kDefaultExposure is the factor of
// the version 1 to 2 migration (core::kRelativeIntensityScale).
static const float kRelativeIntensityScale = 1.2 * 32768.0;
static const float kDefaultExposure = 1.0 / kRelativeIntensityScale;
float environment_exposure(EnvironmentParams params) {
    return kDefaultExposure * exp2(-params.ev100_offset);
}

// Irradiance / pi of the environment for the unit direction `n` (the same coordinate frame as the
// source image: y up, -z forward). A constant environment of radiance L returns L.
float3 evaluate_environment_diffuse_sh(EnvironmentParams params, float3 n) {
    return params.diffuse_sh[0].rgb + params.diffuse_sh[1].rgb * n.y +
           params.diffuse_sh[2].rgb * n.z + params.diffuse_sh[3].rgb * n.x +
           params.diffuse_sh[4].rgb * (n.x * n.y) + params.diffuse_sh[5].rgb * (n.y * n.z) +
           params.diffuse_sh[6].rgb * (3.0 * n.z * n.z - 1.0) +
           params.diffuse_sh[7].rgb * (n.x * n.z) +
           params.diffuse_sh[8].rgb * (n.x * n.x - n.y * n.y);
}

// Rotates a world direction into the environment's own frame (ADR-0023 section 7, 0024:T003a). The
// environment is rotated about +y by the authored yaw (`yaw_cos`, `yaw_sin`), so every lookup
// uses the inverse rotation: the content at environment direction e appears at world direction
// R_y(yaw) * e. The lit shader's ambient light and the visible background use this one function.
float3 environment_direction(EnvironmentParams env, float3 d) {
    return float3(env.yaw_cos * d.x - env.yaw_sin * d.z, d.y, env.yaw_sin * d.x + env.yaw_cos * d.z);
}
