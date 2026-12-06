// atmosphere_sky_cube.comp.slang - ADR-0033 section 4 (0035:T002b): the sky's radiance rendered
// into mip 0 of the source cube of the sky environment, the input of the M22 prefilter chain and of
// the GPU diffuse projection. One job (Device::run_compute_job) writes the six faces: each texel
// looks up the per-frame sky-view lookup (bound at the job's 2D-array sampler slot, in
// ComputeShaderReadOnly while this runs) along its direction exactly as the sky background does,
// times the sun's top-of-atmosphere illuminance, without the sun disc (the disc is the direct
// light). A job sees no set 0, so the few record fields the sky-view mapping needs come in the push
// constants. The radiance is capped to the half-float range like every environment source.
#include "atmosphere_common.slang"
#include "environment_common.slang"

[[vk::binding(0, 1)]]
Sampler2DArray<float4> skyView;

[[vk::binding(2, 1)]] [format("rgba16f")]
RWTexture2DArray<float4> destination;

// Matches aurore::scene_renderer's SkyCubePushConstants (48 B): the record's camera position and
// sun rows of the frame that wrote the sky view, and its planet radius.
struct PushConstants {
    float3 camera_position; // km from the planet's centre
    uint face_size;
    float3 sun_direction;   // unit, toward the sun
    float bottom_radius;    // km
    float3 sun_illuminance; // top of the atmosphere
    float _pad0;
};

[[vk::push_constant]]
PushConstants pc;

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
    params.camera_position = pc.camera_position;

    const float r = length(pc.camera_position);
    const float3 up = r > 0.0 ? pc.camera_position / r : float3(0.0, 1.0, 0.0);
    const float mu = dot(ray, up);
    // The azimuth relative to the sun, about the local up vector (1 when either is vertical), as
    // environment_background.frag.slang computes it.
    const float3 ray_flat = ray - up * mu;
    const float3 sun_flat = pc.sun_direction - up * dot(pc.sun_direction, up);
    const float flat_lengths = length(ray_flat) * length(sun_flat);
    const float cos_azimuth =
        flat_lengths > 1e-6 ? clamp(dot(ray_flat, sun_flat) / flat_lengths, -1.0, 1.0) : 1.0;

    uint width;
    uint height;
    uint layers;
    skyView.GetDimensions(width, height, layers);
    const float2 unit = sky_view_unit_from_view(params, r, mu, cos_azimuth);
    const float2 uv = float2(lookup_uv_from_unit(unit.x, float(width)),
                             lookup_uv_from_unit(unit.y, float(height)));
    const float3 radiance = skyView.SampleLevel(float3(uv, 0.0), 0.0).rgb * pc.sun_illuminance;
    destination[id] = float4(clamp(radiance, 0.0, kHalfFloatMax), 1.0);
}
