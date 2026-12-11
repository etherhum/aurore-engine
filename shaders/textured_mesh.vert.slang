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

// INSTANCED_TRANSFORM permutation (0021:T001a, ADR-0020 section 3): 0 (default, every
// pre-existing user) keeps the world-space vertex contract above. 1 reads a per-instance
// stream (binding 2, locations 3-9: model matrix as four column float4, colour, entity id,
// flags) and transforms the object-space position/normal/tangent itself; the normal matrix is
// the cofactor of the upper 3x3 (correct for non-uniform scale), multiplied by sign(det) so
// that a mirrored (negative-scale) model still yields an outward normal. Position, uv, normal
// and the tangent (location 10, 0022:T003, ADR-0021 section 5: float4 xyz + handedness w, the
// last 16 bytes of the 36 B attribute stream) stay in streams 0 and 1; the tangent exists only
// in this permutation (the world-space permutation 0 keeps locations 0-2 and no tangent).

#ifndef INSTANCED_TRANSFORM
#define INSTANCED_TRANSFORM 0
#endif

// FOLIAGE (0038:T003a, ADR-0037 section 5): 1 (with INSTANCED_TRANSFORM = 1 only; compiled as
// foliage_mesh.vert.slang) bends every vertex of a culled plant in the scene's wind through
// wind.slang, reading the wind from the VegetationParams record (set 0 binding 18) and the plant's
// flexibility from its foliage word (InstanceData::reserved). The plant's origin is its model's
// translation. Normals are not bent (Sousa 2007). The shadow stages share the same function.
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
    // INSTANCED_TRANSFORM = 0: this mesh has no per-object model matrix (the
    // vertex shader's input position IS the world-space position, and
    // input normals are already world-space) - passed through unchanged.
    float3 world_position : TEXCOORD1;
    float3 world_normal : NORMAL0;
#if INSTANCED_TRANSFORM
    float4 instance_color : COLOR0;
    nointerpolation uint2 instance_entity : TEXCOORD2;
    // x: InstanceData::flags, y: InstanceData::reserved (a plant's foliage word, 0038:T003a).
    nointerpolation uint2 instance_flags : TEXCOORD3;
    // xyz = world-space tangent, w = handedness (+-1, sign(det) corrected); 0 without a basis.
    float4 world_tangent : TANGENT0;
#endif
};

#if INSTANCED_TRANSFORM
[shader("vertex")] VertexOutput main(
    [[vk::location(0)]] float3 inPosition : POSITION, [[vk::location(1)]] float2 inUV : TEXCOORD0,
    [[vk::location(2)]] float3 inNormal : NORMAL0, [[vk::location(3)]] float4 inModelColumn0 : INSTANCE0,
    [[vk::location(4)]] float4 inModelColumn1 : INSTANCE1,
    [[vk::location(5)]] float4 inModelColumn2 : INSTANCE2,
    [[vk::location(6)]] float4 inModelColumn3 : INSTANCE3,
    [[vk::location(7)]] float4 inColor : INSTANCECOLOR,
    [[vk::location(8)]] uint2 inEntity : INSTANCEENTITY,
    [[vk::location(9)]] uint2 inFlags : INSTANCEFLAGS,
    [[vk::location(10)]] float4 inTangent : TANGENT0) {
    VertexOutput output;
    float3 world_position = inModelColumn0.xyz * inPosition.x + inModelColumn1.xyz * inPosition.y +
                            inModelColumn2.xyz * inPosition.z + inModelColumn3.xyz;
#if FOLIAGE
    const VegetationParams vegetation = vegetation_params[0];
    world_position = wind_bend(world_position, inModelColumn3.xyz, foliage_flexibility(inFlags.y),
                               vegetation.wind, vegetation.wind_time);
#endif

    const float3 c0 = cross(inModelColumn1.xyz, inModelColumn2.xyz);
    const float3 c1 = cross(inModelColumn2.xyz, inModelColumn0.xyz);
    const float3 c2 = cross(inModelColumn0.xyz, inModelColumn1.xyz);
    const float determinant_sign = dot(inModelColumn0.xyz, c0) < 0.0 ? -1.0 : 1.0;
    const float3 world_normal = (c0 * inNormal.x + c1 * inNormal.y + c2 * inNormal.z) * determinant_sign;
    // The tangent is a direction on the surface: it transforms with the model's upper 3x3 itself,
    // not with the normal matrix. A mirrored model flips the handedness (the bitangent
    // cross(N, T) * w of the transformed basis is the mirror image of the transformed bitangent),
    // so w is multiplied by sign(det) like the normal; a zero tangent (no basis) stays zero.
    const float3 world_tangent = inModelColumn0.xyz * inTangent.x + inModelColumn1.xyz * inTangent.y +
                                 inModelColumn2.xyz * inTangent.z;

    output.position = mul(float4(world_position, 1.0), pc.view_projection);
    output.uv = inUV;
    output.world_position = world_position;
    output.world_normal = world_normal;
    output.instance_color = inColor;
    output.instance_entity = inEntity;
    output.instance_flags = inFlags;
    output.world_tangent = float4(world_tangent, inTangent.w * determinant_sign);
    return output;
}
#else
[shader("vertex")] VertexOutput main(float3 inPosition : POSITION, float2 inUV : TEXCOORD0,
                                     float3 inNormal : NORMAL0) {
    VertexOutput output;
    output.position = mul(float4(inPosition, 1.0), pc.view_projection);
    output.uv = inUV;
    output.world_position = inPosition;
    output.world_normal = inNormal;
    return output;
}
#endif
