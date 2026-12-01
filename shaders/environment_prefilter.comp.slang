// environment_prefilter.comp.slang - ADR-0023 section 3 (0024:T003): one roughness level of the
// prefiltered specular chain (split-sum, Karis 2013), by pre-filtered importance sampling of GGX
// with N = V = R (Filament, after Krivanek and Colbert): each sample reads the source cube at the
// mip whose texel solid angle matches the sample's, which removes the noise a few hundred samples
// would otherwise leave. The whole source chain is bound at the job's cube sampler slot.
#include "environment_common.slang"

[[vk::binding(1, 1)]]
SamplerCube<float4> source;

[[vk::binding(2, 1)]] [format("rgba16f")]
RWTexture2DArray<float4> destination;

struct PushConstants {
    uint face_size;       // the destination level's face size
    uint source_size;     // the source cube's mip 0 face size
    uint source_mips;     // the number of mips of the source chain
    uint sample_count;
    float roughness;      // perceptual roughness of this level
    float _pad0;
    float _pad1;
    float _pad2;
};

[[vk::push_constant]]
PushConstants pc;

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.face_size || id.y >= pc.face_size || id.z >= 6) {
        return;
    }
    const float2 st = (float2(id.xy) + 0.5) / float(pc.face_size);
    const float3 n = cube_face_direction(id.z, st);
    const float max_lod = float(pc.source_mips - 1);

    if (pc.roughness <= 0.0) {
        // A perfect mirror: the source itself, box-filtered down to this level's resolution.
        const float lod = clamp(log2(float(pc.source_size) / float(pc.face_size)), 0.0, max_lod);
        destination[id] = float4(source.SampleLevel(n, lod).rgb, 1.0);
        return;
    }

    const float a = pc.roughness * pc.roughness;
    const float texel_solid_angle = 4.0 * kPi / (6.0 * float(pc.source_size) * float(pc.source_size));
    float3 sum = float3(0.0, 0.0, 0.0);
    float weight = 0.0;
    for (uint i = 0; i < pc.sample_count; ++i) {
        const float3 h = importance_sample_ggx(hammersley(i, pc.sample_count), a, n);
        const float n_dot_h = dot(n, h);
        const float3 l = 2.0 * n_dot_h * h - n;
        const float n_dot_l = dot(n, l);
        if (n_dot_l > 0.0) {
            // V = N, so VoH = NoH and the sample density is D * NoH / (4 * VoH) = D / 4.
            const float pdf = distribution_ggx(n_dot_h, a) * 0.25;
            const float sample_solid_angle = 1.0 / (float(pc.sample_count) * pdf);
            const float lod = clamp(0.5 * log2(sample_solid_angle / texel_solid_angle) + 1.0, 0.0, max_lod);
            sum += source.SampleLevel(l, lod).rgb * n_dot_l;
            weight += n_dot_l;
        }
    }
    destination[id] = float4(sum / max(weight, 1e-6), 1.0);
}
