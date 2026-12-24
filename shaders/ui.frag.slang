// ui.frag.slang - the editor's ImGui renderer (editor/ui, ADR-0047 Decision 3, 0047:T012): the
// vertex colour, which is sRGB, times the draw's image, blended straight-alpha by the pipeline.
// Converted here and not per vertex, so gradients between vertices stay the ones ImGui means.

import ui_color;

struct UiImage {
    Texture2D<float4> image;
    SamplerState linear_clamp;
};

ParameterBlock<UiImage> ui_image;

struct FragmentInput {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
};

[shader("fragment")] float4 main(FragmentInput input) : SV_Target {
    return float4(ui_linear(input.color.rgb), input.color.a) *
           ui_image.image.Sample(ui_image.linear_clamp, input.uv);
}
