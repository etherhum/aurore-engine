// Ported from triangle.vert (GLSL) to Slang per M5 (ADR-0007).
// Unlit vertex-colored triangle - no push constants, no descriptors.

struct VertexOutput {
    float4 position : SV_Position;
    float3 color : COLOR0;
};

[shader("vertex")] VertexOutput main(float3 inPosition : POSITION, float3 inColor : COLOR0) {
    VertexOutput output;
    output.position = float4(inPosition, 1.0);
    output.color = inColor;
    return output;
}
