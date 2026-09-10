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

struct PushConstants {
    float4x4 view_projection;
};

[[vk::push_constant]]
PushConstants pc;

[shader("vertex")] float4 main(float3 inPosition : POSITION) : SV_Position {
    return mul(float4(inPosition, 1.0), pc.view_projection);
}
