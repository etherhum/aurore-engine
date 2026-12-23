// atmosphere_sky_cube.comp.slang - ADR-0033 section 4 (0035:T002b): the sky's radiance rendered
// into mip 0 of the source cube of the sky environment, the input of the M22 prefilter chain and of
// the GPU diffuse projection. One job (Device::run_compute_job) writes the six faces: each texel
// looks up the per-frame sky-view lookup (in the pass block, in
// ComputeShaderReadOnly while this runs) along its direction exactly as the sky background does,
// times the sun's top-of-atmosphere illuminance, without the sun disc (the disc is the direct
// light). The few record fields the sky-view mapping needs come in the push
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
    const float mu = dot(ray, up);
    // The azimuth relative to the sun, about the local up vector (1 when either is vertical), as
    // environment_background.frag.slang computes it.
    const float3 ray_flat = ray - up * mu;
    const float3 sun_flat = pc.sun_direction.xyz - up * dot(pc.sun_direction.xyz, up);
    const float flat_lengths = length(ray_flat) * length(sun_flat);
    const float cos_azimuth =
        flat_lengths > 1e-6 ? clamp(dot(ray_flat, sun_flat) / flat_lengths, -1.0, 1.0) : 1.0;

    uint width;
    uint height;
    uint layers;
    pass.skyView.GetDimensions(width, height, layers);
    const float2 unit = sky_view_unit_from_view(params, r, mu, cos_azimuth);
    const float2 uv = float2(lookup_uv_from_unit(unit.x, float(width)),
                             lookup_uv_from_unit(unit.y, float(height)));
    const float3 radiance =
        pass.skyView.SampleLevel(pass.linear_clamp, float3(uv, 0.0), 0.0).rgb * pc.sun_illuminance.xyz;
    pass.destination[id] = float4(clamp(radiance, 0.0, kHalfFloatMax), 1.0);
}
