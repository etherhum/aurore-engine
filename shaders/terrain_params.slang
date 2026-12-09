// terrain_params.slang - the terrain layer record (ADR-0035 sections 2 and 6, 0037:T002a), at set 0
// binding 17 (aurore::rhi::kTerrainParamsDescriptorBinding). Included (never compiled alone) by
// terrain.frag.slang.
//
// The layout must match aurore::scene_renderer::TerrainParams byte-for-byte (224 B):
// tests/test_shader_ports.cpp compiles a probe that includes this file and compares every field
// offset with the C++ struct. Per-layer values are vectors indexed by the layer (0 dirt, 1 grass,
// 2 rock, 3 spare); a texture index of 0xFFFFFFFF selects that map's neutral value. Lengths in
// metres.

// The record describes a drawn terrain (the device's initial all-zero record has no flag).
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
    uint weight_texture; // the RGBA8 linear weight map (one texel per height sample)
    uint sample_count;   // height samples per side, N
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
