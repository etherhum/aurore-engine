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
// DEBUG_HEATMAP permutation (spec 0008 T012): when enabled, replaces
// this fragment's lit color with a per-cluster light-count heatmap
// (blue = 0 lights, red = kMaxLightsPerCluster) - concrete, inspectable
// evidence that culling actually varies per-cluster (R7), toggled by
// samples/lighting_demo at runtime (swaps which pre-compiled pipeline
// is bound - no extra push-constant bytes needed, the push constant
// is already at its 128-byte maximum, see T010).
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
//
// Multi-light clustered lookup (spec 0008 T010): this fragment's
// cluster index is computed from screen-space tile (gl_FragCoord.xy /
// screen dimensions) and a logarithmic depth slice (view-space depth,
// reconstructed here as dot(worldPosition - camera_position,
// camera_forward) rather than via a full view matrix - cheaper and
// avoids needing the view matrix in this shader at all). This MUST
// match light_culling.comp.slang's slice_to_z() formula exactly (same
// near/far/kClusterGridZ constants) - both are duplicated, cross-
// checked constants, not a shared include (mirrors this codebase's
// existing MaterialParams/LightData duplication pattern). The always-
// on directional light (LightData[0] - see research.md Question 3) is
// added unconditionally; the cluster's culled point lights (from the
// cluster range + light index list buffers, populated by the compute
// pass) are accumulated on top. A minimal constant ambient term (not
// part of LightData) rounds out the direct lighting. Tone-mapped with
// an approximated ACES curve (Narkowicz) before output; the swapchain
// image format is VK_FORMAT_B8G8R8A8_SRGB (confirmed T001), so this
// shader must NOT also apply an explicit gamma-encode - the swapchain
// already linear-to-sRGB-encodes on write.

#ifndef USE_ALPHA_TEST
#define USE_ALPHA_TEST 0
#endif

#ifndef DEBUG_HEATMAP
#define DEBUG_HEATMAP 0
#endif

static const uint kInvalidBindlessIndex = 0xFFFFFFFFu;
static const float kPi = 3.14159265358979323846;

// Must match engine/lighting/include/aurore/lighting/cluster_config.hpp
// exactly (see light_culling.comp.slang's identical duplication).
static const uint kClusterGridX = 16;
static const uint kClusterGridY = 9;
static const uint kClusterGridZ = 24;
static const uint kMaxLightsPerCluster = 32;
static const uint kLightTypePoint = 1;

struct PushConstants {
    float4x4 view_projection;
    uint bindless_texture_index;
    uint material_index;
    float3 camera_position;
    float3 camera_forward;
    float screen_width;
    float screen_height;
    float near_plane;
    float far_plane;
};

struct MaterialParams {
    float4 albedo;
    float roughness;
    float metallic;
    uint albedo_texture_index;
    uint _padding;
};

// Must match aurore::lighting::LightData
// (engine/lighting/include/aurore/lighting/light_data.hpp) byte-for-
// byte under std430 (storage buffer) layout rules - verified via
// `slangc -target glsl`, not assumed.
struct LightData {
    float3 position_or_direction;
    float range;
    float3 color;
    float intensity;
    uint type;
    float3 _pad;
};

// Must match aurore::lighting::ClusterLightRange exactly.
struct ClusterLightRange {
    uint offset;
    uint count;
};

[[vk::push_constant]]
PushConstants pc;

[[vk::binding(0, 0)]]
Sampler2D textures[];

[[vk::binding(1, 0)]]
StructuredBuffer<MaterialParams> materials;

[[vk::binding(2, 0)]]
StructuredBuffer<LightData> lights;

[[vk::binding(3, 0)]]
StructuredBuffer<ClusterLightRange> clusterRanges;

[[vk::binding(4, 0)]]
StructuredBuffer<uint> lightIndexList;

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

// Cook-Torrance BRDF for one light's already-attenuated radiance
// (spec 0007 T006, factored into a function in T010 so it can be
// evaluated once for the directional light and once per culled point
// light without duplicating the math).
float3 evaluate_brdf(float3 N, float3 V, float3 L, float3 albedo, float roughness, float metallic,
                     float3 radiance) {
    const float3 H = normalize(V + L);
    const float NoV = max(dot(N, V), 1e-4);
    const float NoL = max(dot(N, L), 0.0);
    const float NoH = max(dot(N, H), 0.0);
    const float VoH = max(dot(V, H), 0.0);

    const float a2 = max(roughness * roughness, 1e-6);

    const float3 F0 = lerp(float3(0.04, 0.04, 0.04), albedo, metallic);
    const float3 F = F0 + (float3(1.0, 1.0, 1.0) - F0) * pow(1.0 - VoH, 5.0);

    const float d_denom = (NoH * NoH * (a2 - 1.0) + 1.0);
    const float D = a2 / (kPi * d_denom * d_denom);

    const float v_denom =
        NoL * sqrt(NoV * NoV * (1.0 - a2) + a2) + NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
    const float vis = 0.5 / max(v_denom, 1e-5);

    const float3 specular = D * vis * F;
    const float3 kd = (1.0 - metallic) * (float3(1.0, 1.0, 1.0) - F);
    const float3 diffuse = kd * albedo / kPi;

    return (diffuse + specular) * radiance * NoL;
}

// Logarithmic depth-slice boundary - MUST match
// light_culling.comp.slang's slice_to_z() exactly.
float slice_to_z(uint slice) {
    return pc.near_plane * pow(pc.far_plane / pc.near_plane, float(slice) / float(kClusterGridZ));
}

// Blue (0 lights) -> cyan -> green -> yellow -> red (kMaxLightsPerCluster
// lights) heatmap, spec 0008 T012 (R7's "concrete, inspectable evidence
// that culling is actually rejecting lights per-cluster").
float3 heatmap_color(uint count) {
    const float t = saturate(float(count) / float(kMaxLightsPerCluster));
    const float3 kStops[5] = {
        float3(0.0, 0.0, 1.0), float3(0.0, 1.0, 1.0), float3(0.0, 1.0, 0.0),
        float3(1.0, 1.0, 0.0), float3(1.0, 0.0, 0.0),
    };
    const float scaled = t * 4.0;
    const uint i0 = min(uint(scaled), 3u);
    const float frac = scaled - float(i0);
    return lerp(kStops[i0], kStops[i0 + 1], frac);
}

[shader("fragment")] float4 main(float2 fragUV : TEXCOORD0, float3 worldPosition : TEXCOORD1,
                                 float3 worldNormal : NORMAL0, float4 fragCoord : SV_Position)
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
    // Perceptual-roughness remap (Disney/UE4 convention, research.md).
    const float roughness = material.roughness * material.roughness;

    static const float3 kAmbientColor = float3(0.03, 0.03, 0.035);
    float3 color = (1.0 - material.metallic) * albedo * kAmbientColor;

    // Always-on directional light (LightData[0] - never culled, see
    // research.md Question 3).
    const LightData sun = lights[0];
    const float3 sun_L = normalize(-sun.position_or_direction);
    color +=
        evaluate_brdf(N, V, sun_L, albedo, roughness, material.metallic, sun.color * sun.intensity);

    // spec 0008 T010: this fragment's cluster, from screen-space tile x
    // logarithmic view-space depth slice.
    const uint tile_x = min(uint(fragCoord.x / max(pc.screen_width, 1.0) * float(kClusterGridX)),
                            kClusterGridX - 1);
    const uint tile_y = min(uint(fragCoord.y / max(pc.screen_height, 1.0) * float(kClusterGridY)),
                            kClusterGridY - 1);
    const float view_z =
        max(dot(worldPosition - pc.camera_position, pc.camera_forward), pc.near_plane);
    const float log_ratio = log(view_z / pc.near_plane) / log(pc.far_plane / pc.near_plane);
    const uint slice = min(uint(max(log_ratio, 0.0) * float(kClusterGridZ)), kClusterGridZ - 1);
    const uint cluster_index =
        tile_x + tile_y * kClusterGridX + slice * kClusterGridX * kClusterGridY;

    const ClusterLightRange range = clusterRanges[cluster_index];

#if DEBUG_HEATMAP
    return float4(heatmap_color(range.count), 1.0);
#else
    for (uint i = 0; i < range.count; ++i) {
        const uint light_index = lightIndexList[range.offset + i];
        const LightData point_light = lights[light_index];
        const float3 to_light = point_light.position_or_direction - worldPosition;
        const float dist = length(to_light);
        const float3 point_L = to_light / max(dist, 1e-4);
        // Windowed inverse-square attenuation (Filament/UE4 standard
        // form, research.md) - smoothly reaches zero at `range`.
        const float dist_over_range = saturate(dist / max(point_light.range, 1e-4));
        const float window = dist_over_range * dist_over_range;
        const float attenuation =
            saturate(1.0 - window * window) * saturate(1.0 - window * window) / (dist * dist + 1.0);
        color += evaluate_brdf(N, V, point_L, albedo, roughness, material.metallic,
                               point_light.color * point_light.intensity * attenuation);
    }

    color = aces_approx(color);
    return float4(color, sampled.a * material.albedo.a);
#endif
}
