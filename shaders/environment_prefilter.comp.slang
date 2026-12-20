// environment_prefilter.comp.slang - ADR-0023 section 3 (0024:T003): one roughness level of the
// prefiltered specular chain (split-sum, Karis 2013), by pre-filtered importance sampling of GGX
// with N = V = R (Filament, after Krivanek and Colbert): each sample reads the source cube at the
// mip whose texel solid angle matches the sample's, which removes the noise a few hundred samples
// would otherwise leave. The whole source chain is in the pass block.
import layouts.environment;
#include "environment_common.slang"

struct PassResources {
    TextureCube<float4> source;
    [format("rgba16f")]
    RWTexture2DArray<float4> destination;
    SamplerState linear_clamp;
};

ParameterBlock<PassResources> pass;

[[vk::push_constant]]
PrefilterPushConstants pc;

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 thread : SV_DispatchThreadID) {
    const uint3 id = uint3(thread.xy, thread.z + pc.first_face);
    if (id.x >= pc.face_size || id.y >= pc.face_size || id.z >= 6) {
        return;
    }
    const float2 st = (float2(id.xy) + 0.5) / float(pc.face_size);
    const float3 n = cube_face_direction(id.z, st);
    const float max_lod = float(pc.source_mips - 1);

    if (pc.roughness <= 0.0) {
        // A perfect mirror: the source itself, box-filtered down to this level's resolution.
        const float lod = clamp(log2(float(pc.source_size) / float(pc.face_size)), 0.0, max_lod);
        pass.destination[id] = float4(pass.source.SampleLevel(pass.linear_clamp, n, lod).rgb, 1.0);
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
            sum += pass.source.SampleLevel(pass.linear_clamp, l, lod).rgb * n_dot_l;
            weight += n_dot_l;
        }
    }
    pass.destination[id] = float4(sum / max(weight, 1e-6), 1.0);
}
