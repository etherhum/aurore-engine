// ui_shape.frag.slang - a rectangle with round corners, a border and a soft shadow (0051:T002),
// from its distance function: edges are one pixel soft at any density. The shadow shows only
// outside the shape, so a translucent fill stays clean.

import ui_color;

struct ShapeInput {
    float4 position : SV_Position;
    float2 local : TEXCOORD0;
    nointerpolation float2 half_size : HALF_SIZE;
    nointerpolation float4 radii : RADII;
    nointerpolation float4 params : PARAMS;
    nointerpolation float4 fill_top : COLOR0;
    nointerpolation float4 fill_bottom : COLOR1;
    nointerpolation float4 border : COLOR2;
    nointerpolation float4 shadow : COLOR3;
};

float rectangle_distance(float2 p, float2 half_size, float4 radii) {
    const float2 side = p.x < 0.0 ? radii.xw : radii.yz;
    const float radius = min(p.y < 0.0 ? side.x : side.y, min(half_size.x, half_size.y));
    const float2 q = abs(p) - half_size + radius;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - radius;
}

// `top` over `below`, both premultiplied.
float4 over(float4 top, float4 below) {
    return top + below * (1.0 - top.a);
}

float4 premultiplied(float4 srgb, float coverage) {
    const float alpha = srgb.a * coverage;
    return float4(ui_linear(srgb.rgb) * alpha, alpha);
}

[shader("fragment")] float4 main(ShapeInput input) : SV_Target {
    const float pixel = max(abs(ddx(input.local.x)), 1.0e-4); // display units in a pixel
    const float distance = rectangle_distance(input.local, input.half_size, input.radii);
    const float shape = saturate(0.5 - distance / pixel);
    const float inside = saturate(0.5 - (distance + input.params.x) / pixel);

    float4 color = float4(0.0);
    const float blur = input.params.y;
    if (blur > 0.0) {
        const float reach = rectangle_distance(input.local - float2(0.0, input.params.z),
                                               input.half_size, input.radii);
        const float fade = 1.0 - smoothstep(-blur, blur, reach);
        color = premultiplied(input.shadow, fade * fade * (1.0 - shape));
    }
    const float down = saturate(0.5 + 0.5 * input.local.y / max(input.half_size.y, 1.0e-4));
    color += premultiplied(lerp(input.fill_top, input.fill_bottom, down), shape);
    color = over(premultiplied(input.border, shape - inside), color);
    return color.a > 0.0 ? float4(color.rgb / color.a, color.a) : float4(0.0);
}
