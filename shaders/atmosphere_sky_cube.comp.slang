// atmosphere_sky_cube.comp.slang - ADR-0033 section 4 (0035:T002b): the sky's radiance rendered
// into mip 0 of the source cube of the sky environment, the input of the M22 prefilter chain and of
// the GPU diffuse projection. One job (Device::run_compute_job) writes the six faces: each texel
// looks up the per-frame sky-view lookup (in the pass block, in
// ComputeShaderReadOnly while this runs) along its direction exactly as the sky background does,
// times the top-of-atmosphere illuminance, for the sun and a moon, without their discs (the disc is
// the direct light) and without the stars. The few record fields the sky-view mapping needs come in the push
// constants. The radiance is capped to the half-float range like every environment source.
import layouts.atmosphere;
#include "atmosphere_common.slang"
#include "environment_common.slang"

struct PassResources {
    Texture2DArray<float4> skyView;
    [format("rgba16f")]
    RWTexture2DArray<float4> destination;
    SamplerState linear_clamp;
};

ParameterBlock<PassResources> pass;

[[vk::push_constant]]
SkyCubePushConstants pc;

static const float kHalfFloatMax = 65504.0;

// The light that comes along `ray` from the air, per unit illuminance of source `layer`.
float3 sky_light(AtmosphereParams params, float r, float3 up, float3 ray, float3 source_direction,
                 uint layer, float2 size) {
    const float2 uv = sky_view_lookup_uv(params, r, up, ray, source_direction, size);
    return pass.skyView.SampleLevel(pass.linear_clamp, float3(uv, float(layer)), 0.0).rgb;
}

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.face_size || id.y >= pc.face_size || id.z >= 6) {
        return;
    }
    const float2 st = (float2(id.xy) + 0.5) / float(pc.face_size);
    const float3 ray = cube_face_direction(id.z, st);

    // The sky-view mapping reads only the planet radius of the record.
    AtmosphereParams params = {};
    params.bottom_radius = pc.bottom_radius;
    params.camera_position = pc.camera_position.xyz;

    const float r = length(pc.camera_position.xyz);
    const float3 up = r > 0.0 ? pc.camera_position.xyz / r : float3(0.0, 1.0, 0.0);
    uint width;
    uint height;
    uint layers;
    pass.skyView.GetDimensions(width, height, layers);
    const float2 size = float2(width, height);
    // Two paths, so that a sky without a clock rounds as it always did.
    float3 radiance;
    if (pc.source_count > 1u) {
        radiance = sky_light(params, r, up, ray, pc.sun_direction.xyz, 0u, size) * pc.sun_illuminance.xyz +
                   sky_light(params, r, up, ray, pc.other_direction.xyz, 1u, size) *
                       pc.other_illuminance.xyz;
    } else {
        radiance = sky_light(params, r, up, ray, pc.sun_direction.xyz, 0u, size) * pc.sun_illuminance.xyz;
    }
    pass.destination[id] = float4(clamp(radiance, 0.0, kHalfFloatMax), 1.0);
}
