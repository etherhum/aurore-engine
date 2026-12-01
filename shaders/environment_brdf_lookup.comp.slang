// environment_brdf_lookup.comp.slang - ADR-0023 section 3 (0024:T003): the split-sum BRDF lookup
// (Karis 2013). Texel (x, y) holds the scale (r) and bias (g) of F0 for NoV = (x + 0.5) / size and
// perceptual roughness (y + 0.5) / size, integrated with Hammersley samples of GGX and the
// Smith-Schlick visibility with k = alpha / 2 (the IBL remapping).
#include "environment_common.slang"

[[vk::binding(2, 1)]] [format("rgba16f")]
RWTexture2DArray<float4> destination;

struct PushConstants {
    uint size;
    uint sample_count;
    uint _pad0;
    uint _pad1;
};

[[vk::push_constant]]
PushConstants pc;

float smith_schlick_ggx(float n_dot_x, float k) {
    return n_dot_x / (n_dot_x * (1.0 - k) + k);
}

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.size || id.y >= pc.size) {
        return;
    }
    const float n_dot_v = (float(id.x) + 0.5) / float(pc.size);
    const float roughness = (float(id.y) + 0.5) / float(pc.size);
    const float a = roughness * roughness;
    const float k = a * 0.5;
    const float3 v = float3(sqrt(1.0 - n_dot_v * n_dot_v), 0.0, n_dot_v);
    const float3 n = float3(0.0, 0.0, 1.0);

    float scale = 0.0;
    float bias = 0.0;
    for (uint i = 0; i < pc.sample_count; ++i) {
        const float3 h = importance_sample_ggx(hammersley(i, pc.sample_count), a, n);
        const float3 l = 2.0 * dot(v, h) * h - v;
        const float n_dot_l = saturate(l.z);
        const float n_dot_h = saturate(h.z);
        const float v_dot_h = saturate(dot(v, h));
        if (n_dot_l > 0.0) {
            const float g = smith_schlick_ggx(n_dot_v, k) * smith_schlick_ggx(n_dot_l, k);
            const float g_vis = g * v_dot_h / (n_dot_h * n_dot_v);
            const float fc = pow(1.0 - v_dot_h, 5.0);
            scale += (1.0 - fc) * g_vis;
            bias += fc * g_vis;
        }
    }
    destination[uint3(id.xy, 0)] = float4(scale / float(pc.sample_count), bias / float(pc.sample_count), 0.0, 1.0);
}
