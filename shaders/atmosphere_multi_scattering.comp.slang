// atmosphere_multi_scattering.comp.slang - ADR-0033 section 1 (0035:T001a): Hillaire's isotropic
// multiple-scattering lookup. Texel (x, y) is the sun zenith cosine x / (size - 1) * 2 - 1 and the
// altitude y / (size - 1) of the atmosphere's height: the second-order in-scattered luminance per
// unit sun illuminance averaged over `directions` sphere directions (each marched in `steps`
// steps, with the ground's Lambert bounce), divided by (1 - f_ms), where f_ms is the transfer of
// one isotropic bounce. The sun's transmittance at each sample comes from the transmittance lookup
// (the compute set's sampled 2D-array slot); the record is the device-global AtmosphereParams.
#include "atmosphere_common.slang"

[[vk::binding(14, 0)]]
StructuredBuffer<AtmosphereParams> atmosphere;

[[vk::binding(0, 1)]]
Sampler2DArray<float4> transmittance;

[[vk::binding(2, 1)]] [format("rgba16f")]
RWTexture2DArray<float4> destination;

struct PushConstants {
    uint size;
    uint directions;
    uint steps;
    uint _pad0;
    float transmittance_width;
    float transmittance_height;
    float _pad1;
    float _pad2;
};

[[vk::push_constant]]
PushConstants pc;

float3 sun_transmittance(AtmosphereParams params, float r, float mu_s) {
    if (mu_s < -planet_horizon_sine(params, r)) {
        return float3(0.0, 0.0, 0.0);
    }
    const float2 unit = transmittance_unit_from_r_mu(params, r, mu_s);
    const float2 uv = float2(lookup_uv_from_unit(unit.x, pc.transmittance_width),
                             lookup_uv_from_unit(unit.y, pc.transmittance_height));
    return transmittance.SampleLevel(float3(uv, 0.0), 0.0).rgb;
}

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.size || id.y >= pc.size) {
        return;
    }
    const AtmosphereParams params = atmosphere[0];
    const float last = float(pc.size - 1);
    const float mu_s = float(id.x) / last * 2.0 - 1.0;
    const float altitude = float(id.y) / last * (params.top_radius - params.bottom_radius);
    // Clamped strictly inside the atmosphere (as the reference does): a ray starting exactly on the
    // top sphere would make its grazing exits a rounding-dependent zero-length hit.
    const float height = params.top_radius - params.bottom_radius;
    const float3 origin = float3(0.0, params.bottom_radius + clamp(altitude, kAtmosphereGroundOffset, max(kAtmosphereGroundOffset, height - kAtmosphereGroundOffset)), 0.0);
    const float3 sun = float3(sqrt(max(0.0, 1.0 - mu_s * mu_s)), mu_s, 0.0);

    float3 second_order = float3(0.0, 0.0, 0.0);
    float3 transfer = float3(0.0, 0.0, 0.0);
    for (uint i = 0; i < pc.directions; ++i) {
        const float3 direction = multi_scattering_direction(i, pc.directions);
        float distance = ray_sphere_nearest(origin, direction, params.bottom_radius);
        const bool ground = distance >= 0.0;
        if (!ground) {
            distance = ray_sphere_nearest(origin, direction, params.top_radius);
        }
        if (distance <= 0.0) {
            continue;
        }
        const float dt = distance / float(pc.steps);
        float3 throughput = float3(1.0, 1.0, 1.0);
        float3 luminance = float3(0.0, 0.0, 0.0);
        float3 as_one = float3(0.0, 0.0, 0.0);
        for (uint s = 0; s < pc.steps; ++s) {
            const float t = (float(s) + 0.5) * dt;
            const float3 p = origin + direction * t;
            const float r = length(p);
            const AtmosphereMedium medium = sample_atmosphere_medium(params, r - params.bottom_radius);
            const float mu = dot(p / r, sun);
            const float3 segment = exp(-medium.extinction * dt);
            luminance += throughput * segment_integral(
                medium.scattering * kAtmosphereIsotropicPhase * sun_transmittance(params, r, mu),
                medium.extinction, segment, dt);
            as_one += throughput * segment_integral(medium.scattering, medium.extinction, segment, dt);
            throughput *= segment;
        }
        if (ground) {
            const float3 up = normalize(origin + direction * distance);
            const float mu = dot(up, sun);
            luminance += throughput * sun_transmittance(params, params.bottom_radius, mu) *
                         max(mu, 0.0) * params.ground_albedo / kAtmospherePi;
        }
        second_order += luminance;
        transfer += as_one;
    }
    second_order /= float(pc.directions);
    transfer /= float(pc.directions);
    const float3 psi = second_order / max(1.0 - transfer, float3(1e-6, 1e-6, 1e-6));
    destination[uint3(id.xy, 0)] = float4(psi, 1.0);
}
