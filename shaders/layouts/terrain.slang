// layouts/terrain.slang - the terrain layer record (ADR-0035 sections 2 and 6). Per-layer values are
// vectors indexed by the layer (0 dirt, 1 grass, 2 rock, 3 spare); a texture index of
// kInvalidBindlessIndex selects that map's neutral value. Lengths in metres.
import attributes;

// TerrainParams::flags: the record describes a drawn terrain.
static const uint kTerrainFlagHasTerrain = 1;

struct TerrainParams {
    uint4 base_color_textures; // sRGB colour maps
    uint4 normal_textures;     // linear tangent-space normal maps (OpenGL, +Y up)
    uint4 roughness_textures;  // linear, perceptual roughness in G (glTF packing)
    uint4 height_textures;     // linear, height in R ([0, 1], 0.5 neutral)
    float4 tiling;             // metres per texture repeat
    float4 blend_contrast;     // [0, 1]: 0 a linear blend, 1 a full height blend
    uint4 triplanar;           // 1: triplanar projection on steep slopes
    // rgb: the linear albedo without a colour map; a: the perceptual roughness without a roughness
    // map.
    float4 fallback_colors[4];
    // The RGBA8 linear weight map (one texel per height sample).
    [CppDefault("0xFFFFFFFFU")] uint weight_texture;
    uint sample_count; // height samples per side, N
    uint flags;
    float macro_scale;        // feature size of the low-frequency albedo variation
    float macro_strength;     // [0, 1]
    float far_tiling_scale;   // the far tiling's repeat size over the near one
    float far_blend_start;    // camera distance where the far tiling starts to blend in
    float far_blend_end;      // camera distance where only the far tiling remains
    float triplanar_begin;    // normal y below which triplanar projection starts
    float triplanar_full;     // normal y at and below which it is complete
    float height_blend_depth; // weight range over which the height blend crosses fade
    float _pad0;
};
