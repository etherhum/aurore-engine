// ui_shape.vert.slang - one shape of the interface (editor/ui/shape.hpp, 0051:T002) per instance:
// the rectangle, grown by what its shadow and its smooth edge need, as six indices of four corners.

import layouts.ui;

[[vk::push_constant]]
UiPushConstants pc;

struct ShapeInput {
    float4 rect : RECT;     // min.xy, max.xy in display coordinates
    float4 radii : RADII;   // top left, top right, bottom right, bottom left
    float4 params : PARAMS; // border width, shadow size, shadow offset down, unused
    float4 fill_top : COLOR0;
    float4 fill_bottom : COLOR1;
    float4 border : COLOR2;
    float4 shadow : COLOR3;
};

struct ShapeOutput {
    float4 position : SV_Position;
    float2 local : TEXCOORD0; // from the centre of the rectangle
    nointerpolation float2 half_size : HALF_SIZE;
    nointerpolation float4 radii : RADII;
    nointerpolation float4 params : PARAMS;
    nointerpolation float4 fill_top : COLOR0;
    nointerpolation float4 fill_bottom : COLOR1;
    nointerpolation float4 border : COLOR2;
    nointerpolation float4 shadow : COLOR3;
};

// SV_VulkanVertexID: see environment_background.vert.slang.
[shader("vertex")] ShapeOutput main(ShapeInput input, uint vertex_id : SV_VulkanVertexID) {
    ShapeOutput output;
    const float2 centre = 0.5 * (input.rect.xy + input.rect.zw);
    output.half_size = 0.5 * (input.rect.zw - input.rect.xy);
    const float reach = input.params.y + abs(input.params.z) + 1.0;
    const float2 corner = float2((vertex_id & 1) != 0 ? 1.0 : -1.0, (vertex_id & 2) != 0 ? 1.0 : -1.0);
    output.local = corner * (output.half_size + reach);
    output.position = float4((centre + output.local) * pc.scale + pc.translate, 0.0, 1.0);
    output.radii = input.radii;
    output.params = input.params;
    output.fill_top = input.fill_top;
    output.fill_bottom = input.fill_bottom;
    output.border = input.border;
    output.shadow = input.shadow;
    return output;
}
