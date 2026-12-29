// atmosphere_sky_view.comp.slang - ADR-0033 section 1 (0035:T002): the per-frame sky-view lookup.
// Texel (x, y) is the view direction of the sky-view mapping (atmosphere_common.slang: x from the
// azimuth relative to the sun, y from the zenith angle with the horizon at 0.5) seen from the
// camera of the frame's AtmosphereParams record: the single-scattered (Rayleigh and Mie) and
// multiple-scattered luminance per unit sun illuminance along that ray, marched in `steps` uniform
// steps to the ground or the top of the atmosphere, plus the ground's Lambert bounce. The sun's
// transmittance and the multiple scattering come from the settings-dependent lookups (in
// ComputeShaderReadOnly while this runs). Everything is in the pass block. Mirrors
// lighting::reference_sky_view_texel (the CPU oracle).
//
// Layer z is the sky of source z (atmosphere_source): with a moon there are two (ADR-0059).
import layouts.atmosphere;
#include "atmosphere_common.slang"

struct PassResources {
    StructuredBuffer<AtmosphereParams> atmosphere;
    Texture2D<float4> transmittance;
    Texture2D<float4> multi_scattering;
    SamplerState linear_clamp;
    [format("rgba16f")]
    RWTexture2DArray<float4> destination;
};

ParameterBlock<PassResources> pass;

[[vk::push_constant]]
SkyViewPushConstants pc;

float3 sun_transmittance(AtmosphereParams params, float r, float mu_s) {
    if (mu_s < -planet_horizon_sine(params, r)) {
        return float3(0.0, 0.0, 0.0);
    }
    const float2 uv = transmittance_lookup_uv(params, r, mu_s,
                                              float2(pc.transmittance_width, pc.transmittance_height));
    float3 transmittance = pass.transmittance.SampleLevel(pass.linear_clamp, uv, 0.0).rgb;
    if ((params.flags & kAtmosphereFlagNight) != 0u) {
        transmittance *= setting_strength(params, r, mu_s);
    }
    return transmittance;
}

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.width || id.y >= pc.height) {
        return;
    }
    const AtmosphereParams params = pass.atmosphere[0];
    const AtmosphereSource light = atmosphere_source(params, id.z);
    const bool night = (params.flags & kAtmosphereFlagNight) != 0u;
    const float r = length(params.camera_position);
    const float3 up = r > 0.0 ? params.camera_position / r : float3(0.0, 1.0, 0.0);
    const float mu_s = clamp(dot(up, light.direction), -1.0, 1.0);

    const float2 unit = float2(id.xy) / float2(pc.width - 1, pc.height - 1);
    const float2 view = sky_view_view_from_unit(params, r, unit);
    const float mu = view.x;
    const float cos_azimuth = view.y;

    // The lookup's local frame: up is +y and the sun lies in the xy plane toward +x.
    const float3 origin = float3(0.0, r, 0.0);
    const float3 sun = float3(sqrt(max(0.0, 1.0 - mu_s * mu_s)), mu_s, 0.0);
    const float sin_theta = sqrt(max(0.0, 1.0 - mu * mu));
    const float sin_azimuth = sqrt(max(0.0, 1.0 - cos_azimuth * cos_azimuth));
    const float3 direction = float3(sin_theta * cos_azimuth, mu, sin_theta * sin_azimuth);

    float distance = ray_sphere_nearest(origin, direction, params.bottom_radius);
    const bool ground = distance >= 0.0;
    if (!ground) {
        distance = ray_sphere_nearest(origin, direction, params.top_radius);
    }
    float3 luminance = float3(0.0, 0.0, 0.0);
    if (distance > 0.0) {
        const float cos_theta = dot(direction, sun);
        const float phase_rayleigh = rayleigh_phase(cos_theta);
        const float phase_mie = cornette_shanks_phase(params.mie_phase_g, cos_theta);
        const float dt = distance / float(pc.steps);
        float3 throughput = float3(1.0, 1.0, 1.0);
        for (uint s = 0; s < pc.steps; ++s) {
            const float t = (float(s) + 0.5) * dt;
            const float3 p = origin + direction * t;
            const float ri = length(p);
            const float altitude = ri - params.bottom_radius;
            const AtmosphereMedium medium = sample_atmosphere_medium(params, altitude);
            const float mu_i = dot(p / ri, sun);
            float3 multi = pass.multi_scattering
                                     .SampleLevel(pass.linear_clamp,
                                                  multi_scattering_lookup_uv(
                                                      params, mu_i, altitude, pc.multi_scattering_size),
                                                  0.0)
                                     .rgb;
            if (night) {
                multi = sample_multi_scattering_at_night(pass.multi_scattering, pass.linear_clamp, params,
                                                         mu_i, altitude, pc.multi_scattering_size);
            }
            const float3 source =
                (medium.rayleigh_scattering * phase_rayleigh + medium.mie_scattering * phase_mie) *
                    sun_transmittance(params, ri, mu_i) +
                medium.scattering * multi;
            const float3 segment = exp(-medium.extinction * dt);
            luminance += throughput * segment_integral(source, medium.extinction, segment, dt);
            throughput *= segment;
        }
        if (ground) {
            const float3 ground_up = normalize(origin + direction * distance);
            const float mu_g = dot(ground_up, sun);
            luminance += throughput * sun_transmittance(params, params.bottom_radius, mu_g) *
                         max(mu_g, 0.0) * params.ground_albedo / kAtmospherePi;
        }
    }
    if (night) {
        luminance *= light.lookup_scale;
    }
    pass.destination[id] = float4(luminance, 1.0);
}
