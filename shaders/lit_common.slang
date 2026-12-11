// lit_common.slang - the lit forward shading shared by the mesh and terrain fragment stages
// (ADR-0035 section 2 and its consequence "shares the lighting code through a common Slang module
// rather than copying it", 0037:T002a). Moved unchanged from textured_mesh.frag.slang; included
// (never compiled alone) after the includer has set its permutation keys:
//   DEBUG_HEATMAP, ENABLE_SHADOWS, INSTANCED_TRANSFORM (see textured_mesh.frag.slang).
// It declares the push constants, the set 0 lighting, shadow, environment and atmosphere bindings
// and the bindless texture table, and ends with shade_surface(), the lit colour of one surface
// point. The material inputs (MaterialParams at binding 1, or the terrain's layers at binding 17)
// stay in the includer.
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
// part of LightData) rounds out the direct lighting. Scaled by the
// scene's exposure (ADR-0033 section 5), after the aerial perspective of
// a scene with a sky (ADR-0033 section 3), and tone-mapped with
// an approximated ACES curve (Narkowicz) before output; the swapchain
// image format is VK_FORMAT_B8G8R8A8_SRGB (confirmed T001), so this
// shader must NOT also apply an explicit gamma-encode - the swapchain
// already linear-to-sRGB-encodes on write.
//
// Cascaded shadow mapping (spec 0009 T012): per-fragment cascade
// selection against the uploaded far_split_depth values (T004/T005's
// CPU-computed splits/view-projections, ShadowCascadeData - binding
// 5), light-space transform with a normal offset applied before the
// transform and a slope-scaled bias applied to the comparison depth
// (R5), 3x3 PCF against the shadow map array (binding 6, hardware
// comparison sampler set up in T007) using Slang's combined
// Sampler2DArrayShadow type (SampleCmp -> single-tap hardware PCF per
// call, this shader does 9 calls for a 3x3 kernel). Only the
// directional light's contribution is multiplied by the resulting
// shadow factor - point lights are unshadowed (research.md Question 3,
// deferred). bias_min/bias_max/normal-offset magnitude below are
// provisional, honestly-documented placeholder values (plan.md's
// documented expectation: these require scene-specific visual tuning,
// not a first-attempt-correct formula) - T014 tunes them against
// samples/lighting_demo's specific geometry/light setup.

#ifndef DEBUG_HEATMAP
#define DEBUG_HEATMAP 0
#endif

#ifndef ENABLE_SHADOWS
#define ENABLE_SHADOWS 1
#endif

#ifndef INSTANCED_TRANSFORM
#define INSTANCED_TRANSFORM 0
#endif

// 0036:T001 (ADR-0034 section 2 and its 2026-12-06 amendment): the scene renderer's permutation
// (INSTANCED_TRANSFORM = 1) writes the RGBA16F HDR target, which the post pass resolves. Lit pixels
// carry pre-exposed radiance (radiance times the scene's exposure) with alpha 1; display-referred
// pixels (unlit draws, the preview rig, the heatmap) alpha 0, which the post pass passes through.
// The aerial perspective and ACES move to the post pass. The world-space permutation of pbr_demo
// and textured_mesh_demo (INSTANCED_TRANSFORM = 0) still writes the sRGB target directly, so it
// keeps its in-shader aerial perspective, exposure and tone map, and alpha 1.
#if INSTANCED_TRANSFORM
static const float kDisplayReferredAlpha = 0.0;
#else
static const float kDisplayReferredAlpha = 1.0;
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

// Must match engine/shadows/include/aurore/shadows/cascade_data.hpp's
// kCascadeCount/kShadowMapResolution exactly (spec 0009 T012 - shaders
// cannot depend on engine/shadows, per ADR-0003 layering, same
// duplicated-and-cross-checked-constant pattern as the cluster
// constants above).
static const uint kCascadeCount = 4;
static const float kShadowMapResolution = 2048.0;

// Provisional shadow-mapping tuning constants (T014 tunes these against
// real geometry - see file header comment).
// Iteration 1 (2026-09-09, human visual feedback): visible
// square/blocky shadow acne on samples/lighting_demo's ground plane,
// worse toward the top/bottom of the screen (farther cascades - their
// coarser per-texel world-space footprint needs a proportionally
// larger bias/normal-offset than the original values provided). Bumped
// roughly 3x across the board as a first correction pass; a more
// precise fix would scale these per-cascade by each cascade's actual
// world-space texel size (not yet uploaded to the shader - out of
// T014's scope, a possible future-reconsideration point).
static const float kShadowBiasMin = 0.0015;
static const float kShadowBiasMax = 0.01;
// 0038:T005b (the human's 2026-12-11 disposition, "Per-cascade texel offset"): the normal offset is
// this many world-space texels of the receiver's cascade (ShadowCascadeData::texel_world_size),
// not a fixed 1 m, so casters shorter than a meter (grass, ferns) shadow the ground near the
// camera while the coarser far cascades keep a proportionally larger offset against acne. The
// depth bias is already per cascade: light_ndc.z spans each cascade's own depth range.
static const float kShadowNormalOffsetTexels = 2.0;
// The shadow distance's fade (ADR-0036 section 3, 0037:T003d): the last cascade ends at the
// shadow distance; the sun shadow fades out over its last kShadowFadeFraction and is absent beyond
// (scene_renderer::kShadowFadeFraction).
static const float kShadowFadeFraction = 0.1;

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

// Must match aurore::lighting::LightData
// (engine/lighting/include/aurore/lighting/light_data.hpp) byte-for-
// byte under std430 (storage buffer) layout rules - verified via the
// reflection JSON (tests/test_shader_ports.cpp), not assumed. The pad is three
// scalars, not a float3: a float3 is 16-byte aligned in std430, which moved it to
// offset 48 and made the element stride 64 instead of 48 (0021:T004 found that every light
// but a few was read from the wrong offset).
struct LightData {
    float3 position_or_direction;
    float range;
    float3 color;
    float intensity;
    uint type;
    float _pad0;
    float _pad1;
    float _pad2;
};

// Must match aurore::lighting::ClusterLightRange exactly.
struct ClusterLightRange {
    uint offset;
    uint count;
};

// Must match aurore::shadows::ShadowCascadeData
// (engine/shadows/include/aurore/shadows/cascade_data.hpp) byte-for-
// byte under std430 layout rules exactly (spec 0009 T012 - mirrors
// LightData/ClusterLightRange's verification style, `slangc -target
// glsl` layout inspection, not just assumed field order). Compiled out
// entirely when ENABLE_SHADOWS = 0 (spec 0009 T013) - the fixed RHI
// pipeline layout still declares bindings 5/6 regardless (created once,
// shared by every pipeline variant), but this permutation's SPIR-V
// simply never references them, which Vulkan allows.
//
// The pad is three scalars, not a float3: std430 aligns a float3 to 16, which
// put it at offset 80 and made the element stride 96 instead of the CPU's 80
// (0021:T005 found that every cascade but 0 was read from the wrong offset;
// LightData had the same defect, 0021:T004).
#if ENABLE_SHADOWS
struct ShadowCascadeData {
    float4x4 view_projection;
    float far_split_depth;
    float texel_world_size; // m: one shadow-map texel of this cascade (0038:T005b)
    float _pad1;
    float _pad2;
};
#endif

[[vk::push_constant]]
PushConstants pc;

[[vk::binding(0, 0)]]
Sampler2D textures[];

[[vk::binding(2, 0)]]
StructuredBuffer<LightData> lights;

[[vk::binding(3, 0)]]
StructuredBuffer<ClusterLightRange> clusterRanges;

[[vk::binding(4, 0)]]
StructuredBuffer<uint> lightIndexList;

#include "environment_params.slang"

#if ENABLE_SHADOWS
[[vk::binding(5, 0)]]
StructuredBuffer<ShadowCascadeData> shadowCascades;

[[vk::binding(6, 0)]]
Sampler2DArrayShadow shadowMap;
#endif

// The device-global environment (ADR-0023 section 4, 0024:T001 and T003a): set 0, bindings 7 to 9
// (aurore::rhi::kEnvironment*DescriptorBinding). A device that has none bound exposes 1 x 1
// placeholders and a zeroed record (has_environment = 0), so these are always valid to read.
// The record's layout is pinned in environment_params.slang.
[[vk::binding(7, 0)]]
SamplerCube<float4> environmentSpecular;

[[vk::binding(8, 0)]]
Sampler2D environmentBrdf;

[[vk::binding(9, 0)]]
StructuredBuffer<EnvironmentParams> environmentParams;

// The device-global aerial perspective (ADR-0033 section 3, 0035:T002a): the camera froxel volume
// (set 0, binding 13) and the atmosphere record (binding 14). Placeholders and a zeroed record
// without a sky, and the record's aerial-perspective flag is set only once the bound volume has
// been written, so the volume is read only then.
#include "atmosphere_common.slang"

[[vk::binding(13, 0)]]
Sampler3D<float4> atmosphereAerialPerspective;

[[vk::binding(14, 0)]]
StructuredBuffer<AtmosphereParams> atmosphere;

#include "tone_mapping.slang"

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

// Cascaded shadow mapping (spec 0009 T012, R4/R5): selects this
// fragment's cascade by linear-scanning the uploaded far_split_depth
// values (kCascadeCount = 4 is small enough that a loop is not a
// meaningful cost, per plan.md - no binary search needed), applies a
// normal offset before the light-space transform and a slope-scaled
// bias to the comparison depth, then samples the shadow map array
// with a 3x3 PCF kernel (9 hardware-comparison taps, T007's
// SampleCmp-capable sampler). Returns a [0, 1] shadow factor (1 =
// fully lit, 0 = fully in shadow). Compiled out entirely when
// ENABLE_SHADOWS = 0 (spec 0009 T013).
#if ENABLE_SHADOWS
float compute_shadow_factor(float3 worldPosition, float3 N, float3 sun_L, float view_z) {
    const float shadow_end = shadowCascades[kCascadeCount - 1].far_split_depth;
    if (view_z >= shadow_end) {
        return 1.0;
    }
    const float fade = saturate((view_z - shadow_end * (1.0 - kShadowFadeFraction)) /
                                max(shadow_end * kShadowFadeFraction, 1e-4));
    uint cascade_index = kCascadeCount - 1;
    for (uint i = 0; i < kCascadeCount; ++i) {
        if (view_z <= shadowCascades[i].far_split_depth) {
            cascade_index = i;
            break;
        }
    }

    // Normal offset (R5) - nudge the world position along the surface
    // normal before the light-space transform, reducing shadow acne
    // without needing an excessively large depth bias.
    const float3 offset_world_position =
        worldPosition +
        N * (kShadowNormalOffsetTexels * shadowCascades[cascade_index].texel_world_size);

    const float4 light_clip =
        mul(float4(offset_world_position, 1.0), shadowCascades[cascade_index].view_projection);
    const float3 light_ndc = light_clip.xyz / light_clip.w;
    const float2 shadow_uv = light_ndc.xy * 0.5 + 0.5;

    // Slope-scaled bias (R5) - larger bias at grazing angles (low NoL),
    // where a fixed bias would otherwise cause visible acne.
    const float NoL = saturate(dot(N, sun_L));
    const float bias = max(kShadowBiasMax * (1.0 - NoL), kShadowBiasMin);
    const float compare_depth = light_ndc.z - bias;

    const float texel_size = 1.0 / kShadowMapResolution;
    float shadow_sum = 0.0;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const float2 tap_uv = shadow_uv + float2(float(dx), float(dy)) * texel_size;
            shadow_sum += shadowMap.SampleCmp(float3(tap_uv, float(cascade_index)), compare_depth);
        }
    }
    return lerp(shadow_sum / 9.0, 1.0, fade);
}
#endif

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

// The aerial perspective (ADR-0033 section 3, 0035:T002a), before exposure: the radiance leaving
// the surface is attenuated by the mean transmittance to the camera and the in-scattered sunlight
// is added, both read from the froxel volume at this pixel and the fragment's distance (in km,
// along the slice mapping). Nearer than the first slice's centre the volume fades to no effect.
float3 apply_aerial_perspective(float3 color, float2 pixel, float3 worldPosition) {
    const AtmosphereParams params = atmosphere[0];
    if ((params.flags & kAtmosphereFlagAerialPerspective) == 0u) {
        return color;
    }
    const float size = float(kAtmosphereAerialPerspectiveSize);
    const float2 uv = pixel / float2(max(pc.screen_width, 1.0), max(pc.screen_height, 1.0));
    const float distance =
        length(worldPosition - pc.camera_position) * kAtmosphereKilometresPerSceneUnit;
    const float w = aerial_perspective_slice_coordinate(distance);
    const float first = 0.5 / size;
    const float weight = saturate(w / first);
    const float4 haze =
        atmosphereAerialPerspective.SampleLevel(float3(uv, clamp(w, first, 1.0 - first)), 0.0);
    const float transmittance = lerp(1.0, haze.a, weight);
    const float3 inscattering = haze.rgb * params.sun_illuminance * weight;
    return color * transmittance + inscattering;
}

// Image-based ambient light (ADR-0023 sections 3 to 5 and 7, 0024:T003a). The environment image
// is authored in its own frame (environment_direction in environment_params.slang rotates a world
// direction into it by the authored yaw). The path is
//   radiance -> environment intensity -> (plus the lights) -> exposure -> ACES -> sRGB write:
// the cube, the SH and every term stay in float until the tone map, so radiance above 1.0 is
// not clipped early. Since ADR-0033 section 5 (0035:T001b) the intensities are physical (lux,
// candela, cd/m2) and the scene's manual exposure (environment_exposure) scales the sum.

// Diffuse: the cosine-convolved SH (irradiance / pi) times the albedo. Specular: the prefiltered
// chain at the mip of the perceptual roughness (level i holds roughness i / (mip_count - 1)) in
// the mirror direction, times the split-sum scale and bias. The diffuse term loses what the
// specular term reflects; the material's occlusion scales both.
float3 environment_ambient(EnvironmentParams env, float3 N, float3 V, float3 albedo,
                           float perceptual_roughness, float metallic, float occlusion) {
    const float NoV = max(dot(N, V), 1e-4);
    const float3 F0 = lerp(float3(0.04, 0.04, 0.04), albedo, metallic);
    const float2 dfg = environmentBrdf.SampleLevel(float2(NoV, perceptual_roughness), 0.0).rg;
    const float3 specular_weight = F0 * dfg.x + float3(dfg.y, dfg.y, dfg.y);
    const float3 R = reflect(-V, N);
    const float lod = perceptual_roughness * max(env.mip_count - 1.0, 0.0);
    const float3 prefiltered =
        environmentSpecular.SampleLevel(environment_direction(env, R), lod).rgb;
    const float3 irradiance = max(
        evaluate_environment_diffuse_sh(env, environment_direction(env, N)), float3(0.0, 0.0, 0.0));
    const float3 kd = (1.0 - metallic) * saturate(float3(1.0, 1.0, 1.0) - specular_weight);
    return (kd * albedo * irradiance + prefiltered * specular_weight) * (env.intensity * occlusion);
}

// The preview rig (instance flag bit 1, ADR-0022 section 2, 0023:T003): three fixed directional
// lights expressed relative to the camera (key from the upper left, a cooler fill from the right,
// a rim from behind) and a raised constant ambient term. It reads no device light, cluster or
// shadow data, so a thumbnail never depends on the scene's lighting state. The BRDF is the scene's
// own, so a metal stays dark here even when the scene has an environment (ADR-0023 section 5: the
// rig never reads the device-global environment and the preview renderer never writes it).
// The constants are provisional look values, tuned by eye against the real previews.
float3 preview_rig_color(float3 N, float3 V, float3 albedo, float roughness, float metallic,
                         float occlusion) {
    const float3 F = normalize(pc.camera_forward);
    const float3 R = normalize(cross(F, float3(0.0, 1.0, 0.0)));
    const float3 U = cross(R, F);
    // Directions TOWARD the lights.
    const float3 key_L = normalize(-0.5 * F - 0.6 * R + 0.8 * U);
    const float3 fill_L = normalize(-0.8 * F + 0.8 * R + 0.1 * U);
    const float3 rim_L = normalize(0.6 * F + 0.7 * U);
    static const float3 kPreviewAmbient = float3(0.12, 0.12, 0.13);

    float3 color = (1.0 - metallic) * albedo * kPreviewAmbient * occlusion;
    color += evaluate_brdf(N, V, key_L, albedo, roughness, metallic, float3(1.0, 0.98, 0.95) * 3.2);
    color += evaluate_brdf(N, V, fill_L, albedo, roughness, metallic, float3(0.7, 0.8, 1.0) * 1.2);
    color += evaluate_brdf(N, V, rim_L, albedo, roughness, metallic, float3(1.0, 1.0, 1.0) * 2.0);
    return aces_approx(color);
}

// One lit surface point: its world position, the geometric normal (which drives the shadow offset
// and bias: a bumpy normal would make them noisy), the shading normal (which drives the lighting),
// the albedo, the perceptual roughness (squared here, Disney/UE4 convention), the metalness and
// the ambient occlusion (ambient light only, not the direct lights).
struct LitSurface {
    float3 world_position;
    float3 geometric_normal;
    float3 normal;
    float3 albedo;
    float perceptual_roughness;
    float metallic;
    float occlusion;
    // Sun light transmitted through a thin surface lit from behind (0038:T001, ADR-0037 section 2:
    // leaves), 0 for every other surface.
    float translucency;
};

// The lit colour of `surface` at the pixel `frag_coord`: the ambient light, the shadowed sun and
// the cluster's point lights, then the INSTANCED_TRANSFORM output convention (pre-exposed radiance
// with alpha 1, or the aerial perspective, exposure and tone map), or the cluster heatmap.
float4 shade_surface(LitSurface surface, float4 frag_coord) {
    const float3 worldPosition = surface.world_position;
    const float3 N = surface.normal;
    const float3 V = normalize(pc.camera_position - worldPosition);
    const float3 albedo = surface.albedo;
    const float perceptual_roughness = surface.perceptual_roughness;
    const float roughness = perceptual_roughness * perceptual_roughness;
    const float metallic = surface.metallic;
    const float occlusion = surface.occlusion;

    // View-space depth (spec 0008 T010's reconstruction, reused by
    // spec 0009 T012's cascade selection below - both need the same
    // value, computed once here).
    const float view_z =
        max(dot(worldPosition - pc.camera_position, pc.camera_forward), pc.near_plane);

    // In cd/m2 (ADR-0033 section 5): the relative 0.03 of before, scaled like the migrated lights,
    // so at the default exposure it shades exactly as before.
    static const float3 kAmbientColor = float3(0.03, 0.03, 0.035) * kRelativeIntensityScale;
    // Ambient light (ADR-0023 sections 3 to 5): the device-global environment when one is bound
    // (has_environment), the constant term otherwise.
    float3 color;
    const EnvironmentParams environment = environmentParams[0];
    if ((environment.flags & kEnvironmentFlagHasEnvironment) != 0u) {
        color = environment_ambient(environment, N, V, albedo, perceptual_roughness, metallic,
                                    occlusion);
    } else {
        color = (1.0 - metallic) * albedo * kAmbientColor * occlusion;
    }

    // Always-on directional light (LightData[0] - never culled, see
    // research.md Question 3). Its contribution is attenuated by the
    // cascaded shadow map's shadow factor (spec 0009 T012) - point
    // lights below are unshadowed (deferred, research.md Question 3).
    const LightData sun = lights[0];
    const float3 sun_L = normalize(-sun.position_or_direction);
#if ENABLE_SHADOWS
    const float shadow_factor =
        compute_shadow_factor(worldPosition, surface.geometric_normal, sun_L, view_z);
#else
    // spec 0009 T013: shadows disabled - compiled out entirely, not
    // just multiplied by 1.0, so this permutation never touches the
    // shadowCascades/shadowMap bindings at all (samples/
    // textured_mesh_demo, samples/pbr_demo).
    const float shadow_factor = 1.0;
#endif
    color += evaluate_brdf(N, V, sun_L, albedo, roughness, metallic,
                           sun.color * sun.intensity) *
             shadow_factor;
    // Foliage translucency (the simplified Unreal "two-sided foliage" term): a leaf lit from
    // behind lets a diffuse share of the sun through, tinted by its albedo and attenuated by the
    // same shadow as the front face.
    if (surface.translucency > 0.0) {
        color += albedo * surface.translucency * saturate(-dot(N, sun_L)) * (1.0 / kPi) *
                 sun.color * sun.intensity * shadow_factor;
    }

    // spec 0008 T010: this fragment's cluster, from screen-space tile x
    // logarithmic view-space depth slice.
    const uint tile_x = min(uint(frag_coord.x / max(pc.screen_width, 1.0) * float(kClusterGridX)),
                            kClusterGridX - 1);
    const uint tile_y = min(uint(frag_coord.y / max(pc.screen_height, 1.0) * float(kClusterGridY)),
                            kClusterGridY - 1);
    const float log_ratio = log(view_z / pc.near_plane) / log(pc.far_plane / pc.near_plane);
    const uint slice = min(uint(max(log_ratio, 0.0) * float(kClusterGridZ)), kClusterGridZ - 1);
    const uint cluster_index =
        tile_x + tile_y * kClusterGridX + slice * kClusterGridX * kClusterGridY;

    // Beyond the clusters' range (far_plane carries SceneRenderer's cluster_range, ADR-0036
    // section 4) no point light reaches the surface.
    ClusterLightRange range = clusterRanges[cluster_index];
    if (view_z > pc.far_plane) {
        range.count = 0;
    }

#if DEBUG_HEATMAP
    return float4(heatmap_color(range.count), kDisplayReferredAlpha);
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
        color += evaluate_brdf(N, V, point_L, albedo, roughness, metallic,
                               point_light.color * point_light.intensity * attenuation);
    }

#if INSTANCED_TRANSFORM
    // Pre-exposed radiance for the post pass, which applies the aerial perspective and ACES.
    return float4(color * environment_exposure(environment), 1.0);
#else
    color = apply_aerial_perspective(color, frag_coord.xy, worldPosition);

    // The scene's manual exposure, then the tone map (ADR-0033 section 5).
    color = aces_approx(color * environment_exposure(environment));
    return float4(color, 1.0);
#endif
#endif
}
