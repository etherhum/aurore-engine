// Shadow-casting depth-only vertex shader (spec 0009 T010). No
// fragment shader needed for a pure depth pass (every researched
// source's standard practice, per plan.md/research.md) - this file
// has no companion .frag.slang.
//
// Push constant layout: offset 0 = mat4 view_projection (column-major,
// matches glm::mat4's default memory layout, same
// -matrix-layout-row-major convention as textured_mesh.vert.slang -
// see that file's header comment for the full explanation of why
// Slang's "row-major" flag name produces SPIR-V's ColMajor
// decoration). This is the cascade's own light-space view-projection
// matrix (aurore::shadows::ShadowCascadeData::view_projection), NOT
// the camera's view-projection matrix used by textured_mesh.vert.slang.
//
// mul() operand order: mul(vector, matrix) compiles to
// matrix * vector (column-vector convention) - see
// textured_mesh.vert.slang's header comment for the full empirical
// verification (T012, M5) this mirrors.

// INSTANCED_TRANSFORM permutation (0021:T001a, ADR-0020 clarification): 0 (default) draws
// world-space positions with no model matrix, as before. 1 reads the model matrix from the
// per-instance stream (binding 2, locations 3-6: four column float4, the same layout as
// textured_mesh.vert.slang's instance stream) so editor meshes with entity transforms can
// cast shadows; the light view-projection stays the 64-byte push constant.

#ifndef INSTANCED_TRANSFORM
#define INSTANCED_TRANSFORM 0
#endif

// FOLIAGE (0038:T003a): 1 (with INSTANCED_TRANSFORM = 1 only; compiled as
// foliage_shadow.vert.slang) bends a culled plant's vertices exactly as textured_mesh.vert.slang's
// FOLIAGE permutation (wind.slang), reading the foliage word of the instance stream (location 9
// y), so the plant's shadow follows it.
#ifndef FOLIAGE
#define FOLIAGE 0
#endif

#if INSTANCED_TRANSFORM && FOLIAGE
#include "vegetation_params.slang"
#include "wind.slang"

[[vk::binding(18, 0)]]
StructuredBuffer<VegetationParams> vegetation_params;
#endif

struct PushConstants {
    float4x4 view_projection;
};

[[vk::push_constant]]
PushConstants pc;

#if INSTANCED_TRANSFORM
[shader("vertex")] float4 main(
    [[vk::location(0)]] float3 inPosition : POSITION,
    [[vk::location(3)]] float4 inModelColumn0 : INSTANCE0,
    [[vk::location(4)]] float4 inModelColumn1 : INSTANCE1,
    [[vk::location(5)]] float4 inModelColumn2 : INSTANCE2,
    [[vk::location(6)]] float4 inModelColumn3 : INSTANCE3
#if FOLIAGE
    , [[vk::location(9)]] uint2 inFlags : INSTANCEFLAGS
#endif
    ) : SV_Position {
    float3 world_position = inModelColumn0.xyz * inPosition.x + inModelColumn1.xyz * inPosition.y +
                            inModelColumn2.xyz * inPosition.z + inModelColumn3.xyz;
#if FOLIAGE
    const VegetationParams vegetation = vegetation_params[0];
    world_position = wind_bend(world_position, inModelColumn3.xyz, foliage_flexibility(inFlags.y),
                               vegetation.wind, vegetation.wind_time);
#endif
    return mul(float4(world_position, 1.0), pc.view_projection);
}
#else
[shader("vertex")] float4 main(float3 inPosition : POSITION) : SV_Position {
    return mul(float4(inPosition, 1.0), pc.view_projection);
}
#endif
