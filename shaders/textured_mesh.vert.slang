// Ported from textured_mesh.vert (GLSL) to Slang per M5 (ADR-0007).
//
// Push constant layout (see engine/rhi/vulkan/src/vulkan_pipeline.cpp
// and samples/textured_mesh_demo/main.cpp for the authoritative C++
// side): offset 0 = mat4 view_projection (column-major, matching
// glm::mat4's default memory layout - hence -matrix-layout-row-major
// on the slangc command line: Slang's "row-major" flag name produces
// SPIR-V's ColMajor decoration, the two use opposite terminology, see
// research.md/ADR-0007), offset 64 = uint32 bindless_texture_index,
// offset 68 = uint32 material_index (spec 0006 T007 - unused by the
// vertex stage but must still be declared so the struct's total size
// matches the C++ side's PushConstants layout exactly).
//
// mul() operand order: Slang's `mul(matrix, vector)` compiles to
// `vector * matrix` (row-vector convention) regardless of which order
// the arguments are written in source - verified empirically (T012)
// by inspecting `slangc -target glsl` output. To reproduce the
// original GLSL shader's `view_projection * vec4(position, 1.0)`
// (column-vector convention), this file therefore calls
// `mul(vector, matrix)`, which Slang compiles to `matrix * vector`.

struct PushConstants {
    float4x4 view_projection;
    uint bindless_texture_index;
    uint material_index;
};

[[vk::push_constant]]
PushConstants pc;

struct VertexOutput {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

[shader("vertex")] VertexOutput main(float3 inPosition : POSITION, float2 inUV : TEXCOORD0) {
    VertexOutput output;
    output.position = mul(float4(inPosition, 1.0), pc.view_projection);
    output.uv = inUV;
    return output;
}
