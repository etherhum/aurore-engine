// Ported from textured_mesh.frag (GLSL) to Slang per M5 (ADR-0007).
// Bindless texture array (M3's Descriptor Indexing model): a single
// update-after-bind combined image/sampler array at set 0, binding 0,
// indexed by the push constant's bindless_texture_index. NonUniform
// indexing is required since the index is a per-draw dynamic value,
// not a compile-time constant (matches the original GLSL's
// `nonuniformEXT` - Slang/HLSL's equivalent is
// NonUniformResourceIndex()).
//
// USE_ALPHA_TEST permutation (T014, given its real use by 0038:T001, ADR-0037 section 2): 1 adds
// the alpha test of masked materials (material flag bit 0, the material's cutoff, mip-sharpened
// alpha); the scene renderer draws masked materials with the USE_ALPHA_TEST = 1 pipelines and
// every other material with the 0 ones, so opaque draws keep their early depth test. Defaults to 0
// if compiled without a -D flag at all (e.g. ad hoc manual slangc invocations).
//
// DEBUG_HEATMAP permutation (spec 0008 T012): when enabled, replaces
// this fragment's lit color with a per-cluster light-count heatmap
// (blue = 0 lights, red = kMaxLightsPerCluster) - concrete, inspectable
// evidence that culling actually varies per-cluster (R7), toggled by
// samples/lighting_demo at runtime (swaps which pre-compiled pipeline
// is bound - no extra push-constant bytes needed, the push constant
// is already at its 128-byte maximum, see T010).
//
// Material parameters (spec 0006 T007, widened by 0022:T003a): a single fixed-capacity
// storage buffer at set 0, binding 1 (kMaterialBufferDescriptorBinding,
// engine/rhi/include/aurore/rhi/descriptor.hpp), indexed by the push
// constant's material_index - not a descriptor array (see
// research.md). MaterialParams' field order/sizes here must match
// aurore::materials::MaterialParams
// (engine/materials/include/aurore/materials/material_params.hpp)
// exactly, byte-for-byte (64 B, std430) - tests/test_shader_ports.cpp compares the field
// offsets slangc reflects for the `materials` buffer with the C++ struct.
//
// The lighting (BRDF, clustered lights, cascaded shadows, environment ambient, preview rig and the
// output convention) lives in lit_common.slang since 0037:T002a, shared with the terrain
// fragment stage (terrain.frag.slang); its history notes moved with it. This file keeps the
// material inputs: MaterialParams, its maps and the instance colour.

#ifndef USE_ALPHA_TEST
#define USE_ALPHA_TEST 0
#endif

#ifndef DEBUG_HEATMAP
#define DEBUG_HEATMAP 0
#endif

// spec 0009 T013 - runtime shadow on/off toggle (samples/lighting_demo's
// Key::G, mirrors spec 0008 T012's DEBUG_HEATMAP/Key::H precedent:
// compile both permutation variants, swap the bound pipeline - the
// push constant is already at its 128-byte maximum, see T010, so a
// push-constant flag wasn't an option). Defaults to 1 (enabled) if
// compiled without a -D flag at all (e.g. ad hoc manual slangc
// invocations) - matches this shader's behavior immediately after
// T012 landed, before this toggle existed. samples/textured_mesh_demo/
// samples/pbr_demo (which never call update_shadow_cascades(), per
// plan.md's "not extended with shadows") load the ENABLE_SHADOWS=0
// variant instead, compiling the shadow-sampling code out entirely -
// not just relying on T012's identity-matrix fallback, a stronger
// "not extended with shadows" guarantee.
#ifndef ENABLE_SHADOWS
#define ENABLE_SHADOWS 1
#endif

// 0021:T001a (ADR-0020 section 1): permutation keys of the scene renderer. Both default to 0 so
// every pre-existing permutation (pbr_demo, textured_mesh_demo, lighting_demo) keeps its
// behavior. INSTANCED_TRANSFORM = 1 must match textured_mesh.vert.slang's key (it adds the
// instance-colour/entity-id/flags varyings); ENTITY_ID_OUTPUT = 1 adds the id target.
#ifndef INSTANCED_TRANSFORM
#define INSTANCED_TRANSFORM 0
#endif

#ifndef ENTITY_ID_OUTPUT
#define ENTITY_ID_OUTPUT 0
#endif

#include "lit_common.slang"

// MaterialParams, the `materials` buffer and the alpha test (0038:T001) are shared with the
// alpha-tested shadow caster.
#include "material_params.slang"

// The 4x4 ordered-dither threshold of a pixel, in (0, 1): (Bayer index + 0.5) / 16 (0038:T003).
float bayer_threshold(uint2 pixel) {
    static const uint kBayer[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
    return (float(kBayer[(pixel.y & 3u) * 4u + (pixel.x & 3u)]) + 0.5) / 16.0;
}

// Fragment inputs, in the same order as textured_mesh.vert.slang's VertexOutput (varying
// locations follow declaration order).
struct FragmentInput {
    float2 uv : TEXCOORD0;
    float3 world_position : TEXCOORD1;
    float3 world_normal : NORMAL0;
#if INSTANCED_TRANSFORM
    float4 instance_color : COLOR0;
    nointerpolation uint2 instance_entity : TEXCOORD2;
    // x: InstanceData::flags, y: InstanceData::reserved (a plant's distance fade, 0038:T003).
    nointerpolation uint2 instance_flags : TEXCOORD3;
    // xyz = world-space tangent, w = handedness (+-1, sign(det) corrected); zero without a basis.
    // Only the instanced permutation has a tangent (0022:T003): the world-space permutation of
    // pbr_demo/textured_mesh_demo ignores the normal map.
    float4 world_tangent : TANGENT0;
#endif
    float4 frag_coord : SV_Position;
    // A double-sided material (flag bit 1, drawn without culling) lights its back faces with the
    // flipped normal (0038:T001, ADR-0037 section 2).
    bool is_front_face : SV_IsFrontFace;
};

// The slot's neutral value is returned for an invalid index (ADR-0021 section 4); the branch is
// on a per-draw record, so it is uniform across a draw and the implicit-derivative Sample is
// well defined.
float4 sample_map(uint texture_index, float2 uv, float4 neutral) {
    if (texture_index == kInvalidBindlessIndex) {
        return neutral;
    }
    return textures[NonUniformResourceIndex(texture_index)].Sample(uv);
}

// The shading normal: the interpolated geometric normal, perturbed by the tangent-space normal
// map (OpenGL convention, +Y up; glTF 2.0 section 3.9.3) when the material has one and the
// vertex has a basis. The basis is orthonormalized against the interpolated normal and the
// bitangent is cross(N, T) * w, the glTF definition the importer's tangents follow.
float3 shading_normal(MaterialParams material, FragmentInput input, float3 N) {
#if INSTANCED_TRANSFORM
    if (material.normal_texture != kInvalidBindlessIndex) {
        // Sampled before any per-pixel test: the implicit derivatives need uniform control flow,
        // and the tangent test below can differ inside a 2x2 quad.
        const float3 sampled =
            textures[NonUniformResourceIndex(material.normal_texture)].Sample(input.uv).xyz * 2.0 -
            1.0;
        const float3 tangent = input.world_tangent.xyz - N * dot(N, input.world_tangent.xyz);
        // A zero tangent (no UVs, light markers) or one parallel to the normal has no basis.
        if (dot(tangent, tangent) > 1e-12) {
            const float3 tangent_normal =
                normalize(float3(sampled.xy * material.normal_scale, max(sampled.z, 1e-4)));
            const float3 T = normalize(tangent);
            const float3 B = cross(N, T) * (input.world_tangent.w < 0.0 ? -1.0 : 1.0);
            return normalize(T * tangent_normal.x + B * tangent_normal.y + N * tangent_normal.z);
        }
    }
#endif
    return N;
}

float4 shade(FragmentInput input) {
    const float2 fragUV = input.uv;
    const float3 worldPosition = input.world_position;
    const float3 worldNormal = input.world_normal;
    const float4 fragCoord = input.frag_coord;

    MaterialParams material = materials[NonUniformResourceIndex(pc.material_index)];
    const uint texture_index = material.base_color_texture != kInvalidBindlessIndex
                                   ? material.base_color_texture
                                   : pc.bindless_texture_index;
    const float4 sampled = textures[NonUniformResourceIndex(texture_index)].Sample(fragUV);
#if INSTANCED_TRANSFORM
    // The instance colour tints the material albedo (the editor's per-entity colour).
    const float3 albedo = sampled.rgb * material.albedo.rgb * input.instance_color.rgb;
    const float alpha = sampled.a * material.albedo.a * input.instance_color.a;
#else
    const float3 albedo = sampled.rgb * material.albedo.rgb;
    const float alpha = sampled.a * material.albedo.a;
#endif
    // ADR-0021 section 2: base-colour alpha is ignored by opaque materials. It only feeds the alpha
    // test of masked ones (ADR-0037 section 2); the written alpha is the pixel kind
    // (kDisplayReferredAlpha), and the alpha that reaches the viewport target, composited by ImGui
    // with alpha, is always 1.
#if USE_ALPHA_TEST
    if (!passes_alpha_test(material, alpha, texture_index, fragUV)) {
        discard;
    }
#if INSTANCED_TRANSFORM
    // A culled plant (InstanceData flag bit 2, ADR-0037 section 3) fades out over the last part of
    // its draw distance: its fade (the low unorm16 of the foliage word in reserved,
    // scene_renderer::foliage_fade, 0038:T003a) is dithered against a 4x4 Bayer threshold. Only
    // the masked permutation, which discards already, so opaque pipelines keep early depth.
    if ((input.instance_flags.x & 4u) != 0u &&
        float(input.instance_flags.y & 0xFFFFu) / 65535.0 <=
            bayer_threshold(uint2(fragCoord.xy))) {
        discard;
    }
#endif
#endif
#if INSTANCED_TRANSFORM
    // Unlit instance flag (bit 0): output the albedo directly, no lighting.
    if ((input.instance_flags.x & 1u) != 0u) {
        return float4(albedo, kDisplayReferredAlpha);
    }
#endif

    // The geometric normal drives the shadow offset and bias (a bumpy normal would make them
    // noisy); the normal-mapped shading normal drives the lighting.
    float3 geometric_normal = normalize(worldNormal);
    float3 N = shading_normal(material, input, geometric_normal);
    // The back face of a double-sided material is lit as a surface facing the viewer.
    if ((material.flags & kMaterialFlagDoubleSided) != 0u && !input.is_front_face) {
        geometric_normal = -geometric_normal;
        N = -N;
    }
    static const float4 kOne = float4(1.0, 1.0, 1.0, 1.0);
    // glTF packing (ADR-0021 section 2): roughness from G, metallic from B, occlusion from R of
    // linear data textures; an absent map samples 1 so the factor alone applies. The perceptual
    // roughness is remapped (Disney/UE4 convention, research.md).
    const float perceptual_roughness =
        material.roughness * sample_map(material.roughness_texture, fragUV, kOne).g;
    const float metallic = material.metallic * sample_map(material.metallic_texture, fragUV, kOne).b;
    // Occlusion attenuates ambient light only (not the direct lights): 1 + strength * (ao - 1).
    const float occlusion =
        1.0 + material.occlusion_strength *
                  (sample_map(material.occlusion_texture, fragUV, kOne).r - 1.0);

#if INSTANCED_TRANSFORM
    // Preview-rig instance flag (bit 1): fixed lights, no sun/cluster/shadow read below.
    if ((input.instance_flags.x & 2u) != 0u) {
        const float3 V = normalize(pc.camera_position - worldPosition);
        return float4(preview_rig_color(N, V, albedo, perceptual_roughness * perceptual_roughness,
                                        metallic, occlusion),
                      kDisplayReferredAlpha);
    }
#endif

    LitSurface surface;
    surface.world_position = worldPosition;
    surface.geometric_normal = geometric_normal;
    surface.normal = N;
    surface.albedo = albedo;
    surface.perceptual_roughness = perceptual_roughness;
    surface.metallic = metallic;
    surface.occlusion = occlusion;
    surface.translucency =
        (material.flags & kMaterialFlagTranslucency) != 0u ? saturate(material.translucency) : 0.0;
    return shade_surface(surface, fragCoord);
}

// ENTITY_ID_OUTPUT = 1 adds the R32G32_UINT full-handle id target (SV_Target1, ADR-0017) for
// pipelines created with an auxiliary attachment: the instance's entity id under
// INSTANCED_TRANSFORM = 1, the null id otherwise. 0 (default) keeps the single colour output.
#if ENTITY_ID_OUTPUT
struct FragmentOutput {
    float4 color : SV_Target0;
    uint2 entity : SV_Target1;
};

[shader("fragment")] FragmentOutput main(FragmentInput input) {
    FragmentOutput output;
    output.color = shade(input);
#if INSTANCED_TRANSFORM
    output.entity = input.instance_entity;
#else
    output.entity = uint2(0xFFFFFFFFu, 0xFFFFFFFFu);
#endif
    return output;
}
#else
[shader("fragment")] float4 main(FragmentInput input) : SV_Target {
    return shade(input);
}
#endif
