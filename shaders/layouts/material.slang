// layouts/material.slang - the material record (ADR-0021 section 4, ADR-0037 section 2).
import attributes;

// A bindless texture index that names no texture: the slot's neutral value applies.
static const uint kInvalidBindlessIndex = 0xFFFFFFFFu;

// The records of a material table (aurore::materials::MaterialTable), which a draw's material_index
// selects from.
static const uint kMaxMaterials = 1024;

// MaterialParams::flags.
static const uint kMaterialFlagAlphaMask = 1;    // alpha-tested (cut-out)
static const uint kMaterialFlagDoubleSided = 2;  // no culling, back faces flip
static const uint kMaterialFlagTranslucency = 4; // sun transmission (leaves)

// One material slot. Each *_texture is a bindless index: without one, the normal map is flat, the
// roughness, metallic and occlusion samples are 1 and the base colour falls back to the draw's
// push-constant texture.
struct MaterialParams {
    [CppDefault("1.0F, 1.0F, 1.0F, 1.0F")] float4 albedo; // base colour factor, rgba
    [CppDefault("0.5F")] float roughness;                 // perceptual, times the map's G
    float metallic;                                       // times the map's B
    [CppDefault("1.0F")] float normal_scale;              // multiplies the normal map's xy
    [CppDefault("1.0F")] float occlusion_strength; // 1 + strength * (sample - 1), ambient light only
    [CppDefault("kInvalidBindlessIndex")] uint base_color_texture; // sRGB; the others are linear
    [CppDefault("kInvalidBindlessIndex")] uint normal_texture;
    [CppDefault("kInvalidBindlessIndex")] uint roughness_texture;
    [CppDefault("kInvalidBindlessIndex")] uint metallic_texture;
    [CppDefault("kInvalidBindlessIndex")] uint occlusion_texture;
    uint flags; // kMaterialFlag*; 0 is an opaque, single-sided material
    [CppDefault("0.5F")] float alpha_cutoff; // a masked material discards below it
    float translucency; // sun light transmitted through the surface, [0, 1]
};
