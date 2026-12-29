// atmosphere_aerial_perspective.comp.slang - ADR-0033 section 3 (0035:T002a): the per-frame camera
// froxel volume of the aerial perspective. One thread per texel column (x, y): the ray through that
// texel centre of the screen (the camera ray basis in the push constants, NDC y down, as the sky
// background builds it) is marched from the camera of the frame's AtmosphereParams record,
// kAtmosphereAerialPerspectiveStepsPerSlice uniform steps between consecutive slice distances
// (aerial_perspective_slice_distance), and every slice z receives the in-scattered luminance per
// unit sun illuminance (single scattering plus the multiple-scattering lookup) in rgb and the mean
// transmittance in a, from the camera to that slice. The march ignores the planet's ground (the
// scene's geometry ends the ray; below it the medium and the lookups are taken at the ground) and
// stops at the top of the atmosphere. The sun's transmittance and the multiple scattering come
// from the settings-dependent lookups (in ComputeShaderReadOnly while this runs). Everything is in
// the pass block. Mirrors
// lighting::reference_aerial_perspective_column (the CPU oracle).
//
// With a moon (ADR-0059) the light of both sources is added up, over the record's haze_illuminance.
import layouts.atmosphere;
#include "atmosphere_common.slang"

struct PassResources {
    StructuredBuffer<AtmosphereParams> atmosphere;
    Texture2D<float4> transmittance;
    Texture2D<float4> multi_scattering;
    SamplerState linear_clamp;
    [format("rgba16f")]
    RWTexture3D<float4> destination;
};

ParameterBlock<PassResources> pass;

[[vk::push_constant]]
AerialPerspectivePushConstants pc;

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

// The light that a point sends to the camera, per unit length and illuminance of a source with zenith
// cosine `mu` there, `multi` of it scattered more than once.
float3 scattered_light(AtmosphereParams params, AtmosphereMedium medium, float r, float altitude,
                       float mu, float phase_rayleigh, float phase_mie, float3 multi) {
    return (medium.rayleigh_scattering * phase_rayleigh + medium.mie_scattering * phase_mie) *
               sun_transmittance(params, r, mu) +
           medium.scattering * multi;
}

float3 multi_scattering_at_night(AtmosphereParams params, float mu, float altitude) {
    return sample_multi_scattering_at_night(pass.multi_scattering, pass.linear_clamp, params, mu,
                                            altitude, pc.multi_scattering_size);
}

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.size || id.y >= pc.size) {
        return;
    }
    const AtmosphereParams params = pass.atmosphere[0];
    const float2 ndc = (float2(id.xy) + 0.5) / float(pc.size) * 2.0 - 1.0;
    const float3 direction = normalize(pc.forward.xyz + ndc.x * pc.right_scaled.xyz - ndc.y * pc.up_scaled.xyz);
    const float3 origin = params.camera_position;
    const float limit = max(ray_sphere_nearest(origin, direction, params.top_radius), 0.0);
    const float3 sun = params.sun_direction;
    const float cos_theta = dot(direction, sun);
    const float phase_rayleigh = rayleigh_phase(cos_theta);
    const float phase_mie = cornette_shanks_phase(params.mie_phase_g, cos_theta);
    const bool night = (params.flags & kAtmosphereFlagNight) != 0u;
    const float3 other = params.other_direction;
    const float other_cos_theta = dot(direction, other);
    const float other_phase_rayleigh = rayleigh_phase(other_cos_theta);
    const float other_phase_mie = cornette_shanks_phase(params.mie_phase_g, other_cos_theta);

    float3 luminance = float3(0.0, 0.0, 0.0);
    float3 throughput = float3(1.0, 1.0, 1.0);
    float start = 0.0;
    for (uint z = 0; z < pc.size; ++z) {
        const float w = (float(z) + 0.5) / float(pc.size);
        const float end = min(aerial_perspective_slice_distance(w), limit);
        const float dt = max(end - start, 0.0) / float(pc.steps_per_slice);
        for (uint s = 0; s < pc.steps_per_slice; ++s) {
            const float t = start + (float(s) + 0.5) * dt;
            const float3 p = origin + direction * t;
            const float r = max(length(p), params.bottom_radius);
            const float altitude = r - params.bottom_radius;
            const AtmosphereMedium medium = sample_atmosphere_medium(params, altitude);
            const float mu = dot(normalize(p), sun);
            float3 source;
            if (night) {
                const float other_mu = dot(normalize(p), other);
                source = (scattered_light(params, medium, r, altitude, mu, phase_rayleigh, phase_mie,
                                          multi_scattering_at_night(params, mu, altitude)) *
                              params.sun_illuminance +
                          scattered_light(params, medium, r, altitude, other_mu, other_phase_rayleigh,
                                          other_phase_mie,
                                          multi_scattering_at_night(params, other_mu, altitude)) *
                              params.other_illuminance) /
                         max(params.haze_illuminance, 1e-20);
            } else {
                const float2 uv =
                    multi_scattering_lookup_uv(params, mu, altitude, pc.multi_scattering_size);
                source = scattered_light(
                    params, medium, r, altitude, mu, phase_rayleigh, phase_mie,
                    pass.multi_scattering.SampleLevel(pass.linear_clamp, uv, 0.0).rgb);
            }
            const float3 segment = exp(-medium.extinction * dt);
            luminance += throughput * segment_integral(source, medium.extinction, segment, dt);
            throughput *= segment;
        }
        start = max(start, end);
        pass.destination[uint3(id.xy, z)] =
            float4(luminance, (throughput.x + throughput.y + throughput.z) / 3.0);
    }
}
