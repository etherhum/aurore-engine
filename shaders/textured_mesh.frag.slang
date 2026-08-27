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
// declaration order.
//
// PBR BRDF (spec 0007 T006): Cook-Torrance microfacet model - GGX
// (Trowbridge-Reitz) normal distribution, Smith height-correlated
// visibility (Filament's combined V term, avoids a separate division
// by 4*NoV*NoL), Schlick Fresnel, standard metallic/roughness workflow
// (F0 = lerp(0.04, albedo, metallic), diffuse scaled by (1-metallic)).
// One hardcoded directional light (LightParams, binding 2) plus a
// minimal constant ambient term - not a general lighting system, see
// spec 0007's Motivation/non-goals (Phase 8 boundary). Tone-mapped with
// an approximated ACES curve (Narkowicz) before output; the swapchain
// image format is VK_FORMAT_B8G8R8A8_SRGB (confirmed T001), so this
// shader must NOT also apply an explicit gamma-encode - the swapchain
// already linear-to-sRGB-encodes on write.

#ifndef USE_ALPHA_TEST
#define USE_ALPHA_TEST 0
#endif

static const uint kInvalidBindlessIndex = 0xFFFFFFFFu;
static const float kPi = 3.14159265358979323846;

struct PushConstants {
    float4x4 view_projection;
    uint bindless_texture_index;
    uint material_index;
    float3 camera_position;
};

struct MaterialParams {
    float4 albedo;
    float roughness;
    float metallic;
    uint albedo_texture_index;
    uint _padding;
};

// Must match aurore::materials::LightParams
// (engine/materials/include/aurore/materials/light_params.hpp)
// byte-for-byte under std140 (uniform buffer) layout rules - verified
// via `slangc -target glsl`, not assumed.
struct LightParams {
    float3 direction;
    float3 color;
    float intensity;
    float3 ambient_color;
};

[[vk::push_constant]]
PushConstants pc;

[[vk::binding(0, 0)]]
Sampler2D textures[];

[[vk::binding(1, 0)]]
StructuredBuffer<MaterialParams> materials;

[[vk::binding(2, 0)]]
ConstantBuffer<LightParams> light;

// Narkowicz's approximated ACES filmic tone-mapping curve (see
// research.md) - applied last, after all lighting math, before writing
// to the (sRGB) swapchain image.
float3 aces_approx(float3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

[shader("fragment")] float4 main(float2 fragUV : TEXCOORD0, float3 worldPosition : TEXCOORD1,
                                 float3 worldNormal : NORMAL0)
    : SV_Target {
    MaterialParams material = materials[NonUniformResourceIndex(pc.material_index)];
    const uint texture_index = material.albedo_texture_index != kInvalidBindlessIndex
                                   ? material.albedo_texture_index
                                   : pc.bindless_texture_index;
    const float4 sampled = textures[NonUniformResourceIndex(texture_index)].Sample(fragUV);
    const float3 albedo = sampled.rgb * material.albedo.rgb;
#if USE_ALPHA_TEST
    if (sampled.a * material.albedo.a < 0.5) {
        discard;
    }
#endif

    const float3 N = normalize(worldNormal);
    const float3 V = normalize(pc.camera_position - worldPosition);
    const float3 L = normalize(-light.direction);
    const float3 H = normalize(V + L);

    const float NoV = max(dot(N, V), 1e-4);
    const float NoL = max(dot(N, L), 0.0);
    const float NoH = max(dot(N, H), 0.0);
    const float VoH = max(dot(V, H), 0.0);

    // Perceptual-roughness remap (Disney/UE4 convention, research.md).
    const float roughness = material.roughness * material.roughness;
    const float a2 = max(roughness * roughness, 1e-6);

    // Schlick Fresnel.
    const float3 F0 = lerp(float3(0.04, 0.04, 0.04), albedo, material.metallic);
    const float3 F = F0 + (float3(1.0, 1.0, 1.0) - F0) * pow(1.0 - VoH, 5.0);

    // GGX (Trowbridge-Reitz) normal distribution.
    const float d_denom = (NoH * NoH * (a2 - 1.0) + 1.0);
    const float D = a2 / (kPi * d_denom * d_denom);

    // Smith height-correlated visibility (Filament's combined V term).
    const float v_denom =
        NoL * sqrt(NoV * NoV * (1.0 - a2) + a2) + NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
    const float vis = 0.5 / max(v_denom, 1e-5);

    const float3 specular = D * vis * F;
    const float3 kd = (1.0 - material.metallic) * (float3(1.0, 1.0, 1.0) - F);
    const float3 diffuse = kd * albedo / kPi;

    const float3 direct = (diffuse + specular) * light.color * light.intensity * NoL;
    const float3 ambient = (1.0 - material.metallic) * albedo * light.ambient_color;
    float3 color = direct + ambient;

    color = aces_approx(color);
    return float4(color, sampled.a * material.albedo.a);
}
