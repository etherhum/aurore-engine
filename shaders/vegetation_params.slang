// vegetation_params.slang - the vegetation record (ADR-0037 sections 3 and 8, 0038:T003), at set 0
// binding 18 (aurore::rhi::kVegetationParamsDescriptorBinding), and the records of the vegetation
// buffer. Included (never compiled alone) by vegetation_cull.comp.slang.
//
// The layout must match aurore::scene_renderer::VegetationParams byte-for-byte (656 B):
// tests/test_shader_ports.cpp compiles a probe that includes this file and compares every field
// offset with the C++ struct. The matrices are column-major (four float4 columns), as glm stores
// them; view 0 is the main view (standard depth), views 1-4 the sun cascades. The FOLIAGE = 1
// vertex stages also include it for the wind (0038:T003a), and the grass passes for its grass
// block (0038:T003b).

static const uint kVegetationViewCount = 5;
static const uint kVegetationFlagActive = 1;
static const uint kVegetationFlagGrass = 2;  // scene_renderer::kVegetationFlagGrass
static const uint kInstanceFlagFoliage = 4;      // scene_renderer::kInstanceFlagFoliage
static const uint kDrawIndexedIndirectSize = 20; // rhi::kDrawIndexedIndirectCommandSize
static const uint kVegetationTypeSize = 32;      // scene_renderer::VegetationTypeRecord
static const uint kVegetationDrawSize = 80;      // scene_renderer::VegetationDrawRecord
static const uint kVegetationInstanceSize = 24;  // scene_renderer::VegetationInstance
static const uint kInstanceDataSize = 96;        // scene_renderer::InstanceData

struct VegetationView {
    float4 columns[4];
};

struct VegetationParams {
    VegetationView view_projection[5];
    float4 camera_position; // w: the fade fraction
    uint view_count;
    uint instance_count;
    uint draw_count;
    uint type_count;
    uint entity_index;
    uint entity_generation;
    uint slots_per_view;
    uint flags;
    uint types_offset; // byte offsets in the vegetation buffer
    uint draws_offset;
    uint instances_offset;
    uint args_offset;
    uint output_offset;
    uint instance_flags; // OR-ed with kInstanceFlagFoliage
    float wind_time;     // the wind clock (scene_renderer::wind_time_seconds, 0038:T003a)
    float grass_shadow_margin; // m: the grass view culling's shadow margin (0038:T005b)
    float4 wind;         // xyz: velocity (m/s), w: gustiness
    // The procedural grass (scene_renderer/grass_logic.hpp, 0038:T003b).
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
    uint grass_capacity;
    uint grass_pusher_count;
    float grass_max_density;
    float4 grass_pushers[8]; // x, z, radius, strength
};
