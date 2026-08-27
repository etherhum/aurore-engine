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
// matches the C++ side's PushConstants layout exactly), offset 80 =
// float3 camera_position, offset 96 = float3 camera_forward + offset
// 108 = float screen_width + offset 112 = float screen_height + offset
// 116/120 = near_plane/far_plane (spec 0008 T010 - all unused by the
// vertex stage, same reasoning; not declared in this stage's own
// struct below since Vulkan only requires matching offsets for fields
// actually accessed, not an identical struct per stage - the fragment
// shader is the one that reads these).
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
    float3 camera_position;
    float3 camera_forward;
    float screen_width;
    float screen_height;
};

[[vk::push_constant]]
PushConstants pc;

struct VertexOutput {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    // spec 0007 T002: this mesh has no per-object model matrix (the
    // vertex shader's input position IS the world-space position, and
    // input normals are already world-space) - so these are passed
    // through unchanged, not transformed by anything beyond identity.
    // Not yet consumed by the fragment shader's BRDF (that is T006);
    // declared now alongside the vertex-format change so both compile
    // and validate together.
    float3 world_position : TEXCOORD1;
    float3 world_normal : NORMAL0;
};

[shader("vertex")] VertexOutput main(float3 inPosition : POSITION, float2 inUV : TEXCOORD0,
                                     float3 inNormal : NORMAL0) {
    VertexOutput output;
    output.position = mul(float4(inPosition, 1.0), pc.view_projection);
    output.uv = inUV;
    output.world_position = inPosition;
    output.world_normal = inNormal;
    return output;
}
