// ui.frag.slang - the editor's ImGui renderer (editor/ui, ADR-0047 Decision 3, 0047:T012): the
// vertex colour times the draw's image, blended straight-alpha by the pipeline. Like ImGui's own
// renderers, no colour conversion: the image and the colour are written as they are.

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
    return input.color * ui_image.image.Sample(ui_image.linear_clamp, input.uv);
}
