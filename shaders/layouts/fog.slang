// layouts/fog.slang - the volumetric height fog's record (ADR-0034 sections 1, 3 and 6) and its
// passes' push constants. Lengths in metres, extinction in 1/m, +y up.
import packed;

static const uint kFogFlagHasFog = 1; // FogParams::flags
static const uint kFogVolumeTileSize = 8; // screen pixels per froxel, x and y
static const uint kFogNoisePeriod = 32;   // the density noise repeats after this many cells

struct FogParams {
    float3 albedo;
    float density; // 1/m at and below base_height
    float base_height;
    float height_falloff;      // 1/m
    float anisotropy;          // Henyey-Greenstein g
    float volumetric_distance; // the far end of the froxel volume
    float last_volumetric_distance; // the end of the volume that is the history
    float _pad0;
    float _pad1;
    float noise_strength;
    float noise_scale;
    float near_distance; // the near end of the slice mapping
    uint slice_count;
    uint flags;
};

// FogInjectPushConstants::flags.
static const uint kFogInjectShadows = 1;     // the frame's cascades are valid (shadows active)
static const uint kFogInjectHistory = 2;     // the history is usable (blend with it)
static const uint kFogInjectPointLights = 4; // the frame's light clusters are valid (0036:T002b)
static const uint kFogInjectClouds = 8;      // the volume also holds the clouds (ADR-0055)

// fog_inject.comp.slang (128 B, the guaranteed range): the current camera's view rays
// (lighting::FogViewRays), the previous camera (its position and the rows of
// lighting::fog_reprojection_matrix) and, in the spare fourth components, the per-frame scalars.
struct FogInjectPushConstants {
    PackedFloat3 camera_position;
    uint size; // width | height << 16
    PackedFloat3 ray_centre;
    float jitter; // lighting::fog_frame_jitter, in [0, 1)
    PackedFloat3 ray_right;
    uint flags;
    PackedFloat3 ray_up;
    float noise_offset_x; // how far the wind has moved the noise (lighting::fog_noise_drift_after)
    PackedFloat3 previous_position;
    float noise_offset_y;
    PackedFloat3 to_previous_row0;
    float noise_offset_z;
    PackedFloat3 to_previous_row1;
    float near_plane; // the cluster lookup's depth range
    PackedFloat3 to_previous_row2;
    float far_plane;
};

// fog_integrate.comp.slang.
struct FogIntegratePushConstants {
    uint width;
    uint height;
    uint _pad0;
    uint _pad1;
};
