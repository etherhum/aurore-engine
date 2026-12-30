// environment_params.slang - the functions that read the environment record and the exposure
// (EnvironmentParams and ExposureState of layouts/environment.slang). Included, never compiled alone.
import layouts.environment;

// The radiance multiplier of the frame's exposure, 1 / (1.2 * 2^EV100) (core::exposure_from_ev100):
// the lit and background shaders apply it before the tone map. kDefaultExposure is the value at
// EV100 15 (core::kDefaultEv100); kRelativeIntensityScale = 1 / kDefaultExposure is the factor of
// the version 1 to 2 migration (core::kRelativeIntensityScale).
static const float kRelativeIntensityScale = 1.2 * 32768.0;
static const float kDefaultExposure = 1.0 / kRelativeIntensityScale;
float exposure_multiplier(ExposureState exposure) {
    return kDefaultExposure * exp2(-exposure.ev100_offset);
}

// Irradiance / pi of the environment for the unit direction `n` (the same coordinate frame as the
// source image: y up, -z forward). A constant environment of radiance L returns L.
float3 evaluate_environment_diffuse_sh(EnvironmentDiffuse diffuse, float3 n) {
    return diffuse.coefficients[0].rgb + diffuse.coefficients[1].rgb * n.y +
           diffuse.coefficients[2].rgb * n.z + diffuse.coefficients[3].rgb * n.x +
           diffuse.coefficients[4].rgb * (n.x * n.y) + diffuse.coefficients[5].rgb * (n.y * n.z) +
           diffuse.coefficients[6].rgb * (3.0 * n.z * n.z - 1.0) +
           diffuse.coefficients[7].rgb * (n.x * n.z) +
           diffuse.coefficients[8].rgb * (n.x * n.x - n.y * n.y);
}

// Rotates a world direction into the environment's own frame (ADR-0023 section 7, 0024:T003a). The
// environment is rotated about +y by the authored yaw (`yaw_cos`, `yaw_sin`), so every lookup
// uses the inverse rotation: the content at environment direction e appears at world direction
// R_y(yaw) * e. The lit shader's ambient light and the visible background use this one function.
float3 environment_direction(EnvironmentParams env, float3 d) {
    return float3(env.yaw_cos * d.x - env.yaw_sin * d.z, d.y, env.yaw_sin * d.x + env.yaw_cos * d.z);
}
