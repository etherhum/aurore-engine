// samples/scene_demo's minimal unlit shader (spec 0011-scene-system T007).
// Deliberately new/separate from shaders/textured_mesh.vert.slang -
// that shader's push constants are already at Vulkan's 128-byte
// guaranteed-minimum ceiling (see PROJECT_STATUS.md's technical-debt
// note) and has no per-object model matrix at all (spec 0007's finding
// that pbr_demo/textured_mesh_demo bake world position into vertex
// data directly). This sample needs a real per-object model matrix
// (WorldTransform, spec 0011 R2) - simplest to give it its own small
// shader rather than extend a shared, already-full one.

struct PushConstants {
    float4x4 model_view_projection;
    float4 color;
};

[[vk::push_constant]]
PushConstants pc;

struct VertexOutput {
    float4 position : SV_Position;
};

[shader("vertex")] VertexOutput main(float3 inPosition : POSITION) {
    VertexOutput output;
    output.position = mul(float4(inPosition, 1.0), pc.model_view_projection);
    return output;
}
