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
//
// Material parameters (spec 0006 T007): a single fixed-capacity
// storage buffer at set 0, binding 1 (kMaterialBufferDescriptorBinding,
// engine/rhi/include/aurore/rhi/descriptor.hpp), indexed by the push
// constant's material_index - not a descriptor array (see
// research.md). MaterialParams' field order/sizes here must match
// aurore::materials::MaterialParams
// (engine/materials/include/aurore/materials/material_params.hpp)
// exactly, byte-for-byte - verified empirically via `slangc -target
// glsl` (mirrors T012's technique), not just assumed from field
// declaration order. Deliberately simple, non-PBR usage per spec
// 0006's "no PBR yet" non-goal: the sampled texture color is just
// multiplied by albedo; a per-material texture index overrides the
// push constant's bindless_texture_index when valid (0xFFFFFFFF =
// "no override", matching aurore::rhi::kInvalidBindlessIndex).

#ifndef USE_ALPHA_TEST
#define USE_ALPHA_TEST 0
#endif

static const uint kInvalidBindlessIndex = 0xFFFFFFFFu;

struct PushConstants {
    float4x4 view_projection;
    uint bindless_texture_index;
    uint material_index;
};

struct MaterialParams {
    float4 albedo;
    float roughness;
    float metallic;
    uint albedo_texture_index;
    uint _padding;
};

[[vk::push_constant]]
PushConstants pc;

[[vk::binding(0, 0)]]
Sampler2D textures[];

[[vk::binding(1, 0)]]
StructuredBuffer<MaterialParams> materials;

[shader("fragment")] float4 main(float2 fragUV : TEXCOORD0) : SV_Target {
    MaterialParams material = materials[NonUniformResourceIndex(pc.material_index)];
    const uint texture_index = material.albedo_texture_index != kInvalidBindlessIndex
                                    ? material.albedo_texture_index
                                    : pc.bindless_texture_index;
    float4 color = textures[NonUniformResourceIndex(texture_index)].Sample(fragUV) * material.albedo;
#if USE_ALPHA_TEST
    if (color.a < 0.5) {
        discard;
    }
#endif
    return color;
}
