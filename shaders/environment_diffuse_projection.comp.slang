// environment_diffuse_projection.comp.slang - ADR-0033 sections 2 and 4 (0035:T002b): projects one
// mip of a cube (bound at the job's cube sampler slot, in ComputeShaderReadOnly) on the nine
// cosine-convolved diffuse spherical-harmonic coefficients of the environment record, on the GPU.
// One workgroup reads every texel of the level at its centre (exact texel values), weights it by
// the texel's exact solid angle and the basis polynomial, reduces in shared memory and writes the
// nine float4 (alpha 0) to the job's storage buffer, the layout of EnvironmentParams::diffuse_sh
// that Device::bind_environment_diffuse copies into the record. Mirrors
// lighting::project_cube_diffuse_sh (the CPU oracle) and its constants.
#include "environment_common.slang"

[[vk::binding(1, 1)]]
SamplerCube<float4> source;

[[vk::binding(5, 1)]]
RWStructuredBuffer<float4> coefficients;

// Matches aurore::scene_renderer's DiffuseProjectionPushConstants (16 B).
struct PushConstants {
    uint face_size; // the face size of the projected level
    float lod;      // that level's mip index in the bound chain
    uint _pad0;
    uint _pad1;
};

[[vk::push_constant]]
PushConstants pc;

static const uint kThreads = 64;
static const float kHalfFloatMax = 65504.0;

// Y_lm constants (without the polynomial) squared, times the cosine-lobe weights A_l / pi: the
// factor from the integral of radiance * polynomial to the coefficient the shader evaluates
// (lighting::project_diffuse_sh).
static const float kShFactor[9] = {
    1.0 * 0.282094791773878 * 0.282094791773878,
    (2.0 / 3.0) * 0.488602511902920 * 0.488602511902920,
    (2.0 / 3.0) * 0.488602511902920 * 0.488602511902920,
    (2.0 / 3.0) * 0.488602511902920 * 0.488602511902920,
    0.25 * 1.092548430592079 * 1.092548430592079,
    0.25 * 1.092548430592079 * 1.092548430592079,
    0.25 * 0.315391565252520 * 0.315391565252520,
    0.25 * 1.092548430592079 * 1.092548430592079,
    0.25 * 0.546274215296040 * 0.546274215296040,
};

groupshared float3 partial[kThreads][9];

// The solid angle of the face area from the face centre to (x, y), in face coordinates [-1, 1].
float face_area(float x, float y) {
    return atan2(x * y, sqrt(x * x + y * y + 1.0));
}

[shader("compute")][numthreads(64, 1, 1)] void main(uint3 thread : SV_GroupThreadID) {
    const uint index = thread.x;
    float3 sum[9];
    for (uint i = 0; i < 9; ++i) {
        sum[i] = float3(0.0);
    }
    const uint n = pc.face_size;
    const uint texels = 6 * n * n;
    const float half_texel = 1.0 / float(n);
    for (uint texel = index; texel < texels; texel += kThreads) {
        const uint face = texel / (n * n);
        const uint within = texel - face * n * n;
        const uint y = within / n;
        const uint x = within - y * n;
        const float2 st = (float2(x, y) + 0.5) / float(n);
        const float3 d = cube_face_direction(face, st);
        const float sc = 2.0 * st.x - 1.0;
        const float tc = 2.0 * st.y - 1.0;
        const float solid_angle = face_area(sc - half_texel, tc - half_texel) -
                                  face_area(sc - half_texel, tc + half_texel) -
                                  face_area(sc + half_texel, tc - half_texel) +
                                  face_area(sc + half_texel, tc + half_texel);
        const float3 radiance =
            clamp(source.SampleLevel(d, pc.lod).rgb, 0.0, kHalfFloatMax) * solid_angle;
        sum[0] += radiance;
        sum[1] += radiance * d.y;
        sum[2] += radiance * d.z;
        sum[3] += radiance * d.x;
        sum[4] += radiance * (d.x * d.y);
        sum[5] += radiance * (d.y * d.z);
        sum[6] += radiance * (3.0 * d.z * d.z - 1.0);
        sum[7] += radiance * (d.x * d.z);
        sum[8] += radiance * (d.x * d.x - d.y * d.y);
    }
    for (uint i = 0; i < 9; ++i) {
        partial[index][i] = sum[i];
    }
    GroupMemoryBarrierWithGroupSync();
    for (uint stride = kThreads / 2; stride > 0; stride /= 2) {
        if (index < stride) {
            for (uint i = 0; i < 9; ++i) {
                partial[index][i] += partial[index + stride][i];
            }
        }
        GroupMemoryBarrierWithGroupSync();
    }
    if (index < 9) {
        coefficients[index] = float4(partial[0][index] * kShFactor[index], 0.0);
    }
}
