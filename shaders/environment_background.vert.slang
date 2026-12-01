// environment_background.vert.slang - ADR-0023 section 7 (0024:T005): a full-screen triangle for the
// optional visible environment. No vertex input: the three positions come from the vertex index.
// The depth test is off in the pipeline (the pass is drawn first and the meshes overwrite it), so
// the depth value only has to be valid. SV_VulkanVertexID is the raw gl_VertexIndex (SV_VertexID
// subtracts the base vertex and needs the DrawParameters capability, which the device does not enable).

struct VertexOutput {
    float4 position : SV_Position;
    float2 ndc : TEXCOORD0;
};

[shader("vertex")] VertexOutput main(uint vertex_id : SV_VulkanVertexID) {
    const float2 corner = float2(float((vertex_id << 1) & 2u), float(vertex_id & 2u));
    VertexOutput output;
    output.ndc = corner * 2.0 - 1.0;
    output.position = float4(output.ndc, 1.0, 1.0);
    return output;
}
