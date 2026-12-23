// layouts/shadows.slang - the sun cascades and the shadow passes' push constants (spec 0009).
import attributes;
import packed;

static const uint kCascadeCount = 4;

// One cascade (an array of kCascadeCount), uploaded every frame. Scalar pads, not a float2 or a
// float3, so the stride stays 80 (the defect of 0021:T005).
struct ShadowCascadeData {
    // The light-space view-projection (column-major, as glm stores it).
    [CppDefault("1.0F, 0.0F, 0.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 0.0F, 0.0F, 1.0F")]
    float4x4 view_projection;
    float far_split_depth;  // the cascade's far view-space depth, read by the cascade selection
    float texel_world_size; // m: one shadow-map texel of this cascade (0038:T005b)
    float texel_uv_size;    // one shadow-map texel in the map's [0, 1] coordinates
    float _pad0;
};

// shadow_depth.vert.slang and grass_shadow.vert.slang: the cascade's view-projection.
struct ShadowPushConstants {
    float4x4 view_projection;
};

// shadow_alpha.{vert,frag}.slang (0038:T001): also the draw's material slot and fallback texture for
// the alpha test.
struct ShadowAlphaPushConstants {
    float4x4 view_projection;
    uint material_index;
    uint bindless_texture_index;
};

// terrain.vert.slang with SHADOW_DEPTH = 1: also the camera position the morph uses.
struct TerrainShadowPushConstants {
    float4x4 view_projection;
    PackedFloat3 camera_position;
    float _pad0;
};
