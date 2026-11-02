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
    [[vk::location(6)]] float4 inModelColumn3 : INSTANCE3) : SV_Position {
    const float3 world_position = inModelColumn0.xyz * inPosition.x +
                                  inModelColumn1.xyz * inPosition.y +
                                  inModelColumn2.xyz * inPosition.z + inModelColumn3.xyz;
    return mul(float4(world_position, 1.0), pc.view_projection);
}
#else
[shader("vertex")] float4 main(float3 inPosition : POSITION) : SV_Position {
    return mul(float4(inPosition, 1.0), pc.view_projection);
}
#endif
