// Ported from textured_mesh.frag (GLSL) to Slang per M5 (ADR-0007).
// Bindless texture array (M3's Descriptor Indexing model): a single
// update-after-bind combined image/sampler array at set 0, binding 0,
// indexed by the push constant's bindless_texture_index. NonUniform
// indexing is required since the index is a per-draw dynamic value,
// not a compile-time constant (matches the original GLSL's
// `nonuniformEXT` - Slang/HLSL's equivalent is
// NonUniformResourceIndex()).
//
// USE_ALPHA_TEST permutation (T014): a synthetic permutation key
// declared purely to prove the end-to-end permutation mechanism
// (T005/T009) against a real, if trivial, multi-variant shader - not
// because this sample needs alpha testing. See the sibling
// textured_mesh.frag.slang.json metadata file. Defaults to 0
// (disabled - matches the sample's actual behavior) if compiled
// without a -D flag at all (e.g. ad hoc manual slangc invocations).

#ifndef USE_ALPHA_TEST
#define USE_ALPHA_TEST 0
#endif

struct PushConstants {
    float4x4 view_projection;
    uint bindless_texture_index;
};

[[vk::push_constant]]
PushConstants pc;

[[vk::binding(0, 0)]]
Sampler2D textures[];

[shader("fragment")] float4 main(float2 fragUV : TEXCOORD0) : SV_Target {
    float4 color = textures[NonUniformResourceIndex(pc.bindless_texture_index)].Sample(fragUV);
#if USE_ALPHA_TEST
    if (color.a < 0.5) {
        discard;
    }
#endif
    return color;
}
