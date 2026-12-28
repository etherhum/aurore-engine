// layouts/vegetation.slang - the vegetation and grass record (ADR-0037 sections 3 and 8), the sizes
// of the byte-addressed records of the vegetation and grass buffers, and the passes' push constants.
import shadows;

static const uint kVegetationViewCount = 1 + kCascadeCount; // the main view, then the cascades
// Then, in the frames that draw them, the map from above and the maps of the spots.
static const uint kVegetationExtraViewCount = 1 + kSpotShadowCount;
static const uint kVegetationMaxViewCount = kVegetationViewCount + kVegetationExtraViewCount;
static const uint kVegetationVersionCount = 4; // of a plant part: the original, then the simplified
static const uint kMaxGrassPushers = 8;
static const uint kGrassBladeIndexCount = 15; // the blade strip's five triangles

// VegetationParams::flags.
static const uint kVegetationFlagActive = 1; // there is vegetation to cull
static const uint kVegetationFlagGrass = 2;  // there is grass to generate and draw

// InstanceData::flags bit 2: a culled plant.
static const uint kInstanceFlagFoliage = 4;

// Records the shaders read and write by byte offset. C++ checks each against its struct.
static const uint kDrawIndexedIndirectSize = 20; // rhi::kDrawIndexedIndirectCommandSize
static const uint kVegetationTypeSize = 32;      // scene_renderer::VegetationTypeRecord
static const uint kVegetationDrawSize = 160;     // scene_renderer::VegetationDrawRecord
static const uint kVegetationInstanceSize = 24;  // scene_renderer::VegetationInstance
static const uint kInstanceDataSize = 96;        // scene_renderer::InstanceData
static const uint kGrassBladeSize = 32;          // scene_renderer::GrassBlade

// A column-major view-projection, as glm stores it.
struct VegetationView {
    float4 columns[4];
};

struct VegetationParams {
    // 0: the main view's standard-depth view-projection (culled with its depth planes); then the
    // cascades' and the map from above's (x and y planes only, so casters in front of the near plane
    // count); then the spots' (all planes).
    VegetationView view_projection[kVegetationMaxViewCount];
    float4 camera_position; // w: the fade fraction
    uint view_count;
    uint instance_count;
    uint draw_count;
    uint type_count;
    uint entity_index;
    uint entity_generation;
    uint slots_per_view;
    uint flags;        // kVegetationFlag*
    uint types_offset; // byte offsets in the vegetation buffer
    uint draws_offset;
    uint instances_offset;
    uint args_offset;
    uint output_offset;
    uint instance_flags;       // OR-ed with kInstanceFlagFoliage
    float wind_time;           // the wind clock (scene_renderer::wind_time_seconds, 0038:T003a)
    float grass_shadow_margin; // m: the grass view culling's shadow margin (0038:T005b)
    float4 wind;               // xyz: velocity (m/s), w: gustiness
    // The procedural grass (scene_renderer/grass_logic.hpp, 0038:T003b), read with
    // kVegetationFlagGrass.
    float4 grass_density; // blades per m² per terrain layer
    float4 grass_blade;   // height min, height max, width min, width max (m)
    float4 grass_terrain; // the terrain's centre xyz, its sample spacing
    float4 grass_view;    // draw distance, cell size, colour variation, height scale
    int4 grass_grid;      // origin cell x, z; cell counts x, z
    uint grass_sample_count;
    uint grass_heights_offset; // byte offsets in the grass buffer
    uint grass_weights_offset;
    uint grass_output_offset;
    uint grass_args_offset;
    uint grass_capacity; // blades the output holds
    uint grass_pusher_count;
    float grass_max_density;
    float4 grass_pushers[kMaxGrassPushers]; // x, z, radius, strength
    float plant_distance_scale; // of the plant types' draw distances (the quality profile's)
    // The choice of a part's version (0050:T003): the error it may have, for the main view in
    // metres per metre of distance and for each cascade in metres.
    float version_limit;
    float version_fade; // the main view's cross-fade, as a share of the version's error
    float version_above_limit; // the map from above's, in metres
    float4 version_shadow_limits;
    // Of each spot's map, in metres per metre of distance along the light's axis.
    float4 version_spot_limits;
    uint above_view;      // the map from above's view, 0 when this frame does not draw it
    uint first_spot_view; // the first of the spots' views, the last ones; 0 without one
    uint _pad0;
    uint _pad1;
};

// The passes of vegetation_cull.comp.slang, in order.
static const uint kVegetationModeReset = 0;  // the arguments, without instances
static const uint kVegetationModeCount = 1;  // the visible plants of each version
static const uint kVegetationModeRanges = 2; // where each version's instances begin
static const uint kVegetationModeWrite = 3;  // the instances

// vegetation_cull.comp.slang.
struct VegetationCullPushConstants {
    uint mode; // kVegetationMode*
    uint _pad0;
    uint _pad1;
    uint _pad2;
};

// grass_generate.comp.slang.
struct GrassPushConstants {
    uint mode; // 0: reset the arguments, 1: generate, 2: clamp the count
    uint _pad0;
    uint _pad1;
    uint _pad2;
};
