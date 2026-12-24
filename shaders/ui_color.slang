// ui_color.slang - colours of the interface (0051:T002): written as sRGB like in any design tool,
// blended in linear space, and encoded again by the sRGB attachment.

float3 ui_linear(float3 srgb) {
    return select(srgb <= 0.04045, srgb / 12.92, pow((srgb + 0.055) / 1.055, 2.4));
}
