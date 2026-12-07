// fog_params.slang - the volumetric height fog's record (ADR-0034 sections 1, 3 and 6,
// 0036:T001a). Included (never compiled alone) by every shader that reads the fog; the set 0
// binding that carries it is added by 0036:T002.
//
// The layout must match aurore::lighting::FogParams byte-for-byte (64 B):
// tests/test_shader_ports.cpp compiles a probe that includes this file and compares every field
// offset with the C++ struct. Each float3 is followed by the scalar that shares its 16-byte row.
// Lengths in metres, extinction in 1/m, +y up.

// The scene has a fog (a scene without one binds a record with no flag).
static const uint kFogFlagHasFog = 1;

struct FogParams {
    float3 albedo;
    float density; // 1/m at and below base_height
    float base_height;
    float height_falloff; // 1/m
    float anisotropy;     // Henyey-Greenstein g
    float volumetric_distance; // m, the far end of the froxel volume
    float3 wind;               // m/s
    float noise_strength;
    float noise_scale;   // m
    float near_distance; // m, the near end of the slice mapping
    uint slice_count;
    uint flags;
};
