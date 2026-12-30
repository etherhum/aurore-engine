// layouts/clouds.slang - the volumetric clouds' record (ADR-0055) and its passes' push constants.
// Lengths in metres, extinction in 1/m, +y up.
import packed;

static const uint kCloudFlagHasClouds = 1; // CloudParams::flags

// The images the GPU computes (lighting/clouds.hpp): texels per side.
static const uint kCloudMapSize = 512;
static const uint kCloudShapeSize = 128;
static const uint kCloudDetailSize = 32;
static const uint kCloudThinMapSize = 1024;

struct CloudParams {
    // Per layer, x the low one and y the high one.
    float2 base_height;
    float2 inverse_thickness; // 1/m
    float2 kind;              // 0 flat, 0.5 heaped, 1 towering
    float2 coverage;
    float3 drift;  // how far the wind has moved the clouds, in [0, kCloudMapExtent) per axis
    float density; // 1/m in the heart of a cloud
    uint flags;
    uint light_steps; // lookups towards the sun for each point of a cloud
    float thin_coverage; // the thin clouds'
    uint _pad0;
};

// The clouds' shadows: a square map seen from the sun, around the camera (cloud_shadow.slang).
static const uint kCloudShadowReadable = 1; // CloudShadowParams::flags: the frame may read the map
struct CloudShadowParams {
    float3 origin; // the camera
    float inverse_extent; // 1 / the width of the map (1/m)
    float3 right;
    float open; // the visibility beyond the map
    float3 up;
    uint flags;
    float3 toward_sun; // unit, as `right` and `up`
    float cover; // how far the clouds close the sky, 0 for less than half of it and 1 for nearly all
    // From the centre of the map, which lies on a whole texel, to the camera, in widths of the map.
    float2 centre_offset;
    float ceiling; // the base of the lowest clouds (m)
    uint _pad0;
};

// cloud_shadow.comp.slang and cloud_shadow_blur.comp.slang.
struct CloudShadowPushConstants {
    uint size;        // texels per side
    float radius;     // of the planet (m)
    float most_steps; // of a ray through a layer; the blur reads none
    uint _pad0;
};

// cloud_sky_cube.comp.slang.
struct CloudSkyCubePushConstants {
    PackedFloat3 camera_position; // m
    uint face_size;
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

// cloud_thin_map.comp.slang.
struct CloudThinMapPushConstants {
    uint size;
    uint _pad0;
    uint _pad1;
    uint _pad2;
};

// cloud_march.comp.slang: the camera's rays (lighting::FogViewRays), the size in pixels of its images
// and of the scene.
struct CloudMarchPushConstants {
    PackedFloat3 camera_position;
    uint width;
    PackedFloat3 ray_centre;
    uint height;
    PackedFloat3 ray_right;
    uint scene_width;
    PackedFloat3 ray_up;
    uint scene_height;
    // Of the reverse-Z projection: view depth = scale / (the depth buffer's value + offset).
    float depth_scale;
    float depth_offset;
    float jitter;     // in [0, 1): moves the start of every ray, another each frame
    float step_scale; // of the steps' length
    uint quad;        // 1, or 2 to march one pixel of each 2 x 2
    uint pattern;     // which one, in [0, 4)
    uint max_steps;
    float start; // metres: the fog's volume holds the clouds before it
};

// cloud_history.comp.slang. Two cameras: this frame's rays, and the matrix that takes an offset from
// the last one to its screen (lighting::fog_reprojection_matrix), by rows.
static const uint kCloudHistoryUsable = 1; // CloudHistoryPushConstants::flags
static const uint kCloudHistoryQuads = 2;  // the march took one pixel of each 2 x 2
struct CloudHistoryPushConstants {
    PackedFloat3 ray_centre;
    uint width; // of the history, half the scene's
    PackedFloat3 ray_right;
    uint height;
    PackedFloat3 ray_up;
    uint scene_width;
    // What to add to a cloud's offset from this camera to get where the last one saw it.
    PackedFloat3 to_previous_origin;
    uint scene_height;
    PackedFloat3 to_previous_row0;
    float depth_scale;
    PackedFloat3 to_previous_row1;
    float depth_offset;
    PackedFloat3 to_previous_row2;
    uint flags;
};
