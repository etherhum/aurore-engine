// cloud_shadow.slang - how much of the sun the clouds leave (ADR-0055 Decision 5), read from the map
// that cloud_shadow.comp.slang makes. Included, never compiled alone. Mirrors
// lighting::cloud_shadow_visibility, the reference of its tests.
import layouts.clouds;

// Over this part of the map, at its border, the shadows give way to CloudShadowParams::open.
static const float kCloudShadowFade = 0.1;

// The part of the sun, in [0, 1], that reaches `position`. 1 in a frame without clouds.
float cloud_shadow_visibility(CloudShadowParams params, Texture2D<float4> map,
                              SamplerState linear_clamp, float3 position) {
    if ((params.flags & kCloudShadowReadable) == 0u) {
        return 1.0;
    }
    const float3 offset = position - params.origin;
    const float2 from_centre =
        float2(dot(offset, params.right), dot(offset, params.up)) * params.inverse_extent +
        params.centre_offset;
    const float border = max(abs(from_centre.x), abs(from_centre.y)) * 2.0;
    const float inside = saturate((1.0 - border) / kCloudShadowFade);
    if (inside <= 0.0) {
        return params.open;
    }
    const float3 texel = map.SampleLevel(linear_clamp, from_centre + 0.5, 0.0).rgb;
    const float hidden = texel.r;
    if (!(hidden > 0.0)) {
        return lerp(params.open, 1.0, inside);
    }
    // Between the clouds' two ends the light goes evenly.
    const float depth = -dot(offset, params.toward_sun) * 0.001;
    const float half_length = max(texel.b / hidden, 0.001);
    const float passed = saturate(0.5 + (depth - texel.g / hidden) / (2.0 * half_length));
    return lerp(params.open, 1.0 - hidden * passed, inside);
}
