// tone_mapping.slang - the one tone map of the lit view (ADR-0023 section 7). Included (never
// compiled alone) by every shader that writes lit radiance to the (sRGB) colour target, so the
// scene and the visible environment background cannot drift apart.

// Narkowicz's approximated ACES filmic tone-mapping curve (see research.md) - applied last, after
// all lighting math, before writing to the (sRGB) swapchain or viewport image.
float3 aces_approx(float3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}
