// layouts/clouds.slang - the volumetric clouds' record (ADR-0055) and its passes' push constants.
// Lengths in metres, extinction in 1/m, +y up.
import packed;

static const uint kCloudFlagHasClouds = 1; // CloudParams::flags

// The images the GPU computes (lighting/clouds.hpp): texels per side.
static const uint kCloudMapSize = 512;
static const uint kCloudShapeSize = 128;
static const uint kCloudDetailSize = 32;

struct CloudParams {
    // Per layer, x the low one and y the high one.
    float2 base_height;
    float2 inverse_thickness; // 1/m
    float2 kind;              // 0 flat, 0.5 heaped, 1 towering
    float2 coverage;
    float3 drift;  // how far the wind has moved the clouds, in [0, kCloudMapExtent) per axis
    float density; // 1/m in the heart of a cloud
    uint flags;
    uint _pad0;
    uint _pad1;
    uint _pad2;
};

// cloud_noise.comp.slang: which image to write.
static const uint kCloudNoiseShape = 0;
static const uint kCloudNoiseDetail = 1;
struct CloudNoisePushConstants {
    uint kind;
    uint size;
    uint _pad0;
    uint _pad1;
};

// cloud_map.comp.slang.
struct CloudMapPushConstants {
    float2 coverage;
    uint size;
    uint _pad0;
};

// cloud_march.comp.slang: the camera's rays (lighting::FogViewRays) and the sizes in pixels, the
// clouds' and the scene's.
struct CloudMarchPushConstants {
    PackedFloat3 camera_position;
    uint width;
    PackedFloat3 ray_centre;
    uint height;
    PackedFloat3 ray_right;
    uint scene_width;
    PackedFloat3 ray_up;
    uint scene_height;
    // Of the reverse-Z projection: view depth = this / the depth buffer's value.
    float depth_scale;
    float depth_offset;
    float _pad0;
    float _pad1;
};
