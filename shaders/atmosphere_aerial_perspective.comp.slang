// atmosphere_aerial_perspective.comp.slang - ADR-0033 section 3 (0035:T002a): the per-frame camera
// froxel volume of the aerial perspective. One thread per texel column (x, y): the ray through that
// texel centre of the screen (the camera ray basis in the push constants, NDC y down, as the sky
// background builds it) is marched from the camera of the device-global AtmosphereParams record,
// kAtmosphereAerialPerspectiveStepsPerSlice uniform steps between consecutive slice distances
// (aerial_perspective_slice_distance), and every slice z receives the in-scattered luminance per
// unit sun illuminance (single scattering plus the multiple-scattering lookup) in rgb and the mean
// transmittance in a, from the camera to that slice. The march ignores the planet's ground (the
// scene's geometry ends the ray; below it the medium and the lookups are taken at the ground) and
// stops at the top of the atmosphere. The sun's transmittance and the multiple scattering come
// from the device-global lookups (set 0, bindings 10 and 11, in ComputeShaderReadOnly while this
// runs); the output is the storage-volume slot of the compute set. Mirrors
// lighting::reference_aerial_perspective_column (the CPU oracle).
#include "atmosphere_common.slang"

[[vk::binding(10, 0)]]
Sampler2D<float4> atmosphereTransmittance;

[[vk::binding(11, 0)]]
Sampler2D<float4> atmosphereMultiScattering;

[[vk::binding(14, 0)]]
StructuredBuffer<AtmosphereParams> atmosphere;

[[vk::binding(4, 1)]] [format("rgba16f")]
RWTexture3D<float4> destination;

// Matches aurore::scene_renderer's AerialPerspectivePushConstants (64 B).
struct PushConstants {
    float3 forward;
    float transmittance_width;
    float3 right_scaled;
    float transmittance_height;
    float3 up_scaled;
    float multi_scattering_size;
    uint size;
    uint steps_per_slice;
    uint _pad0;
    uint _pad1;
};

[[vk::push_constant]]
PushConstants pc;

float3 sun_transmittance(AtmosphereParams params, float r, float mu_s) {
    if (mu_s < -planet_horizon_sine(params, r)) {
        return float3(0.0, 0.0, 0.0);
    }
    const float2 uv = transmittance_lookup_uv(params, r, mu_s,
                                              float2(pc.transmittance_width, pc.transmittance_height));
    return atmosphereTransmittance.SampleLevel(uv, 0.0).rgb;
}

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.size || id.y >= pc.size) {
        return;
    }
    const AtmosphereParams params = atmosphere[0];
    const float2 ndc = (float2(id.xy) + 0.5) / float(pc.size) * 2.0 - 1.0;
    const float3 direction = normalize(pc.forward + ndc.x * pc.right_scaled - ndc.y * pc.up_scaled);
    const float3 origin = params.camera_position;
    const float3 sun = params.sun_direction;
    const float limit = max(ray_sphere_nearest(origin, direction, params.top_radius), 0.0);
    const float cos_theta = dot(direction, sun);
    const float phase_rayleigh = rayleigh_phase(cos_theta);
    const float phase_mie = cornette_shanks_phase(params.mie_phase_g, cos_theta);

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
            const float3 multi = atmosphereMultiScattering
                                     .SampleLevel(multi_scattering_lookup_uv(
                                                      params, mu, altitude, pc.multi_scattering_size),
                                                  0.0)
                                     .rgb;
            const float3 source =
                (medium.rayleigh_scattering * phase_rayleigh + medium.mie_scattering * phase_mie) *
                    sun_transmittance(params, r, mu) +
                medium.scattering * multi;
            const float3 segment = exp(-medium.extinction * dt);
            luminance += throughput * segment_integral(source, medium.extinction, segment, dt);
            throughput *= segment;
        }
        start = max(start, end);
        destination[uint3(id.xy, z)] =
            float4(luminance, (throughput.x + throughput.y + throughput.z) / 3.0);
    }
}
