// Same opaque position calculation as scene_demo; editor-only full-handle IDs.
struct PushConstants {
    float4x4 model_view_projection;
    float4 color;
    uint entity_index;
    uint entity_generation;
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
