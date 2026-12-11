// Terrain fragment stage (ADR-0035 section 2, 0037:T002a): the terrain's layered materials, lit by
// the meshes' shading (lit_common.slang: the sun and its cascaded shadows, the clustered point
// lights, the sky or environment ambient, the HDR output convention and the entity id).
//
// Inputs are terrain.vert.slang's lit VertexOutput (the terrain uv runs over [0, 1] across the
// whole height field). The layer record is the device-global TerrainParams (set 0, binding 17,
// terrain_params.slang), uploaded each frame a terrain is drawn.
//
// Per pixel:
// 1. Weights: the RGBA8 weight map (layers 0-3, one texel per height sample, so its texel centres
//    sit on the samples), normalized; no map or a zero sum gives layer 0 alone.
// 2. Each layer with a weight is sampled in world space at its tiling: a top-down projection, and
//    on layers flagged triplanar a triplanar projection that takes over where the slope is steep
//    (between triplanar_begin and triplanar_full of the geometric normal's y), with whiteout-
//    blended normals (Golus 2017, "Normal Mapping for a Triplanar Shader"), so cliffs do not
//    stretch. Tiling breakup: a second tiling far_tiling_scale times larger blends in with the
//    camera distance (far_blend_start to far_blend_end).
// 3. Height blending (Frostbite/Unreal height-blended layers; Mishkinis 2013, "Advanced Terrain
//    Texture Splatting"): each layer's score is its weight plus its height map times its
//    contrast; layers within height_blend_depth of the best score share the pixel. A layer's
//    contrast mixes this result with its plain weight (0 a linear blend).
// 4. A low-frequency value-noise variation of the albedo (macro_scale, macro_strength).
// Every texture read uses explicit gradients (SampleGrad from the world-position derivatives), so
// skipping layers and projections per pixel is well defined.
//
// Permutations (terrain.frag.slang.json): DEBUG_HEATMAP, ENABLE_SHADOWS and ENTITY_ID_OUTPUT, as
// in textured_mesh.frag.slang; INSTANCED_TRANSFORM is always 1 (the scene renderer's HDR output).

#ifndef DEBUG_HEATMAP
#define DEBUG_HEATMAP 0
#endif

#ifndef ENABLE_SHADOWS
#define ENABLE_SHADOWS 1
#endif

#ifndef ENTITY_ID_OUTPUT
#define ENTITY_ID_OUTPUT 0
#endif

#define INSTANCED_TRANSFORM 1

#include "lit_common.slang"
#include "terrain_params.slang"

[[vk::binding(17, 0)]]
StructuredBuffer<TerrainParams> terrain;

static const uint kTerrainLayers = 4;
// A weight below half a byte step counts as absent.
static const float kMinLayerWeight = 0.5 / 255.0;

// Same order as terrain.vert.slang's lit VertexOutput (varying locations follow declaration order).
struct FragmentInput {
    float2 uv : TEXCOORD0;
    float3 world_position : TEXCOORD1;
    float3 world_normal : NORMAL0;
    float4 instance_color : COLOR0;
    nointerpolation uint2 instance_entity : TEXCOORD2;
    nointerpolation uint instance_flags : TEXCOORD3;
    // Terrain-local, so the layers and the macro variation move with the terrain.
    float3 local_position : TEXCOORD4;
    float4 frag_coord : SV_Position;
};

// A texture-space position with its screen-space derivatives.
struct Projection {
    float2 uv;
    float2 dx;
    float2 dy;
};

Projection make_projection(float2 position, float2 dx, float2 dy, float inverse_tiling) {
    Projection result;
    result.uv = position * inverse_tiling;
    result.dx = dx * inverse_tiling;
    result.dy = dy * inverse_tiling;
    return result;
}

float4 sample_grad(uint texture_index, Projection projection, float4 neutral) {
    if (texture_index == kInvalidBindlessIndex) {
        return neutral;
    }
    return textures[NonUniformResourceIndex(texture_index)].SampleGrad(
        projection.uv, projection.dx, projection.dy);
}

// One layer's maps at one projection: albedo, tangent-space normal (OpenGL, +Y up, unnormalized),
// perceptual roughness and height.
struct LayerSample {
    float3 albedo;
    float3 normal;
    float roughness;
    float height;
};

LayerSample empty_sample() {
    LayerSample result;
    result.albedo = float3(0.0, 0.0, 0.0);
    result.normal = float3(0.0, 0.0, 1.0);
    result.roughness = 0.0;
    result.height = 0.0;
    return result;
}

LayerSample sample_maps(TerrainParams params, uint layer, Projection projection) {
    LayerSample result;
    const float4 fallback = params.fallback_colors[layer];
    result.albedo =
        sample_grad(params.base_color_textures[layer], projection, float4(fallback.rgb, 1.0)).rgb;
    result.normal =
        sample_grad(params.normal_textures[layer], projection, float4(0.5, 0.5, 1.0, 1.0)).xyz *
            2.0 -
        1.0;
    result.roughness =
        sample_grad(params.roughness_textures[layer], projection, float4(fallback.a, fallback.a,
                                                                         fallback.a, 1.0))
            .g;
    result.height =
        sample_grad(params.height_textures[layer], projection, float4(0.5, 0.5, 0.5, 1.0)).r;
    return result;
}

LayerSample mix_samples(LayerSample a, LayerSample b, float t) {
    LayerSample result;
    result.albedo = lerp(a.albedo, b.albedo, t);
    result.normal = lerp(a.normal, b.normal, t);
    result.roughness = lerp(a.roughness, b.roughness, t);
    result.height = lerp(a.height, b.height, t);
    return result;
}

// The layer's maps at one planar projection, the far tiling blended in by `far` ([0, 1]).
LayerSample sample_tiled(TerrainParams params, uint layer, float2 position, float2 dx, float2 dy,
                         float far) {
    const float inverse_tiling = 1.0 / max(params.tiling[layer], 1e-3);
    LayerSample near_sample = empty_sample();
    if (far < 1.0) {
        near_sample = sample_maps(params, layer, make_projection(position, dx, dy, inverse_tiling));
    }
    if (far <= 0.0) {
        return near_sample;
    }
    const float far_inverse = inverse_tiling / max(params.far_tiling_scale, 1.0);
    const LayerSample far_sample =
        sample_maps(params, layer, make_projection(position, dx, dy, far_inverse));
    if (far >= 1.0) {
        return far_sample;
    }
    return mix_samples(near_sample, far_sample, far);
}

// A layer's albedo, world-space normal, perceptual roughness and height.
struct LayerResult {
    float3 albedo;
    float3 normal;
    float roughness;
    float height;
};

// The layer projected along the axes weighted by `blend` (summing to 1; x and z are 0 for a
// top-down layer) around the geometric normal N, with whiteout-blended normals. Each projection's
// u axis is mirrored on the back faces (Golus 2017) and its v axis runs down the world axis, so an
// OpenGL normal map's +Y (towards the image's top, smaller v) points up the world axis.
LayerResult sample_layer(TerrainParams params, uint layer, float3 position, float3 dpdx,
                         float3 dpdy, float3 N, float3 blend, float far) {
    const float3 axis_sign = float3(N.x < 0.0 ? -1.0 : 1.0, N.y < 0.0 ? -1.0 : 1.0,
                                    N.z < 0.0 ? -1.0 : 1.0);
    LayerResult result;
    result.albedo = float3(0.0, 0.0, 0.0);
    result.roughness = 0.0;
    result.height = 0.0;
    float3 normal = float3(0.0, 0.0, 0.0);
    if (blend.x > 0.0) {
        const float2 flip = float2(axis_sign.x, -1.0);
        LayerSample s = sample_tiled(params, layer, position.zy * flip, dpdx.zy * flip,
                                     dpdy.zy * flip, far);
        s.normal.x *= axis_sign.x;
        const float3 t = float3(s.normal.xy + N.zy, abs(s.normal.z) * N.x);
        normal += t.zyx * blend.x;
        result.albedo += s.albedo * blend.x;
        result.roughness += s.roughness * blend.x;
        result.height += s.height * blend.x;
    }
    if (blend.y > 0.0) {
        const float2 flip = float2(axis_sign.y, -1.0);
        LayerSample s = sample_tiled(params, layer, position.xz * flip, dpdx.xz * flip,
                                     dpdy.xz * flip, far);
        s.normal.x *= axis_sign.y;
        const float3 t = float3(s.normal.xy + N.xz, abs(s.normal.z) * N.y);
        normal += t.xzy * blend.y;
        result.albedo += s.albedo * blend.y;
        result.roughness += s.roughness * blend.y;
        result.height += s.height * blend.y;
    }
    if (blend.z > 0.0) {
        const float2 flip = float2(-axis_sign.z, -1.0);
        LayerSample s = sample_tiled(params, layer, position.xy * flip, dpdx.xy * flip,
                                     dpdy.xy * flip, far);
        s.normal.x *= -axis_sign.z;
        const float3 t = float3(s.normal.xy + N.xy, abs(s.normal.z) * N.z);
        normal += t.xyz * blend.z;
        result.albedo += s.albedo * blend.z;
        result.roughness += s.roughness * blend.z;
        result.height += s.height * blend.z;
    }
    result.normal = normal;
    return result;
}

// Integer lattice hash in [0, 1] (32-bit operations only).
float lattice_hash(int2 cell) {
    uint h = uint(cell.x) * 0x8DA6B343u ^ uint(cell.y) * 0xD8163841u;
    h ^= h >> 13;
    h *= 0x5BD1E995u;
    h ^= h >> 15;
    return float(h & 0xFFFFu) / 65535.0;
}

float value_noise(float2 p) {
    const float2 cell = floor(p);
    const float2 f = p - cell;
    const float2 u = f * f * (3.0 - 2.0 * f);
    const int2 c = int2(cell);
    const float a = lattice_hash(c);
    const float b = lattice_hash(c + int2(1, 0));
    const float c0 = lattice_hash(c + int2(0, 1));
    const float d = lattice_hash(c + int2(1, 1));
    return lerp(lerp(a, b, u.x), lerp(c0, d, u.x), u.y);
}

// The macro variation's albedo factor: three octaves of value noise over [0.7, 1.3], mixed in by
// the strength.
float macro_factor(TerrainParams params, float2 position) {
    const float2 p = position / max(params.macro_scale, 1e-3);
    const float noise =
        0.5 * value_noise(p) + 0.35 * value_noise(p * 2.7 + 17.0) + 0.15 * value_noise(p * 7.3 - 5.0);
    return lerp(1.0, 0.7 + 0.6 * noise, saturate(params.macro_strength));
}

// The normalized layer weights at the terrain uv.
float4 layer_weights(TerrainParams params, float2 uv) {
    if (params.weight_texture == kInvalidBindlessIndex || params.sample_count < 2u) {
        return float4(1.0, 0.0, 0.0, 0.0);
    }
    const float n = float(params.sample_count);
    const float2 texel_uv = (uv * (n - 1.0) + 0.5) / n;
    const float4 weights =
        textures[NonUniformResourceIndex(params.weight_texture)].Sample(texel_uv);
    const float sum = weights.x + weights.y + weights.z + weights.w;
    return sum > kMinLayerWeight ? weights / sum : float4(1.0, 0.0, 0.0, 0.0);
}

float4 shade(FragmentInput input) {
    const TerrainParams params = terrain[0];
    const float3 world_position = input.world_position;
    const float3 position = input.local_position;
    // Derivatives before any per-pixel branch (uniform control flow).
    const float3 dpdx = ddx(position);
    const float3 dpdy = ddy(position);
    const float4 weights = layer_weights(params, input.uv);
    const float3 N = normalize(input.world_normal);

    const float view_distance = length(world_position - pc.camera_position);
    const float far = saturate((view_distance - params.far_blend_start) /
                               max(params.far_blend_end - params.far_blend_start, 1e-3));
    // The steep-slope share of a triplanar layer, and the projection blend it uses: the top-down
    // projection on gentle slopes, the three axes weighted by the normal's fourth power on cliffs.
    const float steep = saturate((params.triplanar_begin - N.y) /
                                 max(params.triplanar_begin - params.triplanar_full, 1e-3));
    float3 axes = pow(abs(N), float3(4.0, 4.0, 4.0));
    axes /= max(axes.x + axes.y + axes.z, 1e-6);
    const float3 triplanar_blend = lerp(float3(0.0, 1.0, 0.0), axes, steep);

    LayerResult layers[kTerrainLayers];
    float scores[kTerrainLayers];
    float best = -1.0;
    for (uint i = 0; i < kTerrainLayers; ++i) {
        scores[i] = -1.0;
        layers[i].albedo = float3(0.0, 0.0, 0.0);
        layers[i].normal = float3(0.0, 0.0, 0.0);
        layers[i].roughness = 0.0;
        layers[i].height = 0.0;
        if (weights[i] < kMinLayerWeight) {
            continue;
        }
        const float3 blend = params.triplanar[i] != 0u ? triplanar_blend : float3(0.0, 1.0, 0.0);
        layers[i] = sample_layer(params, i, position, dpdx, dpdy, N, blend, far);
        scores[i] = weights[i] + saturate(params.blend_contrast[i]) * layers[i].height;
        best = max(best, scores[i]);
    }

    // Height blend: the layers within the depth of the best score, normalized, then mixed with
    // the plain weights by each layer's contrast.
    const float depth = max(params.height_blend_depth, 1e-3);
    float height_sum = 0.0;
    float4 height_weights = float4(0.0, 0.0, 0.0, 0.0);
    for (uint i = 0; i < kTerrainLayers; ++i) {
        if (scores[i] >= 0.0) {
            height_weights[i] = max(scores[i] - best + depth, 0.0);
            height_sum += height_weights[i];
        }
    }
    height_weights /= max(height_sum, 1e-6);

    float3 albedo = float3(0.0, 0.0, 0.0);
    float3 normal = float3(0.0, 0.0, 0.0);
    float roughness = 0.0;
    float total = 0.0;
    for (uint i = 0; i < kTerrainLayers; ++i) {
        if (scores[i] < 0.0) {
            continue;
        }
        const float b = lerp(weights[i], height_weights[i], saturate(params.blend_contrast[i]));
        albedo += layers[i].albedo * b;
        // Each layer's normal unit length first, so a strong map does not outweigh its share.
        const float3 n = layers[i].normal;
        normal += (dot(n, n) > 1e-12 ? normalize(n) : N) * b;
        roughness += layers[i].roughness * b;
        total += b;
    }
    total = max(total, 1e-6);
    albedo /= total;
    roughness /= total;
    albedo *= macro_factor(params, position.xz) * input.instance_color.rgb;

    // Unlit instance flag (bit 0): the blended albedo, no lighting. Bit 1 (the preview rig) is never
    // set on a terrain.
    if ((input.instance_flags & 1u) != 0u) {
        return float4(albedo, kDisplayReferredAlpha);
    }

    LitSurface surface;
    surface.world_position = world_position;
    surface.geometric_normal = N;
    surface.normal = dot(normal, normal) > 1e-12 ? normalize(normal) : N;
    surface.albedo = albedo;
    surface.perceptual_roughness = saturate(roughness);
    surface.metallic = 0.0;
    surface.occlusion = 1.0;
    surface.translucency = 0.0;
    return shade_surface(surface, input.frag_coord);
}

#if ENTITY_ID_OUTPUT
struct FragmentOutput {
    float4 color : SV_Target0;
    uint2 entity : SV_Target1;
};

[shader("fragment")] FragmentOutput main(FragmentInput input) {
    FragmentOutput output;
    output.color = shade(input);
    output.entity = input.instance_entity;
    return output;
}
#else
[shader("fragment")] float4 main(FragmentInput input) : SV_Target {
    return shade(input);
}
#endif
