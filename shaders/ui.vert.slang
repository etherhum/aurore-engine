// ui.vert.slang - the editor's ImGui renderer (editor/ui, ADR-0047 Decision 3, 0047:T012): one
// ImDrawVert (position in display coordinates, texture coordinate, RGBA8 colour) to clip space.

import layouts.ui;

[[vk::push_constant]]
UiPushConstants pc;

struct VertexInput {
    float2 position : POSITION;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
};

struct VertexOutput {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
};

[shader("vertex")] VertexOutput main(VertexInput input) {
    VertexOutput output;
    output.position = float4(input.position * pc.scale + pc.translate, 0.0, 1.0);
    output.uv = input.uv;
    output.color = input.color;
    return output;
}
