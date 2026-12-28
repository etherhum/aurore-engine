// spot_shadow.slang - what of a spot's light its shadow map lets through to a surface or to a place in
// the air (ADR-0058 Decision 6). Included, never compiled alone, after frame_block.slang. Only for a
// light whose shadow_index is not kNoLightShadow, in a frame that has the spots' maps.
import layouts.lighting;
import layouts.shadows;

// scene_renderer::spot_shadow_offset, which says why this is enough.
float spot_shadow_offset(SpotShadowData shadow, float depth, float cosine) {
    const float sine = sqrt(saturate(1.0 - cosine * cosine));
    return depth * (shadow.texel_size * (3.0 * sine + 0.5) + 1e-4);
}

// 1 lit, 0 shadowed: 3 x 3 comparisons, as for the sun. `normal` is the unit geometric normal.
float spot_shadow_visibility(LightData light, float3 position, float3 normal) {
    const SpotShadowData shadow = frame.spot_shadows[light.shadow_index];
    const float depth = dot(position - light.position_or_direction, light.direction);
    const float offset = spot_shadow_offset(shadow, depth, dot(normal, light.direction));
    const float4 clip = mul(float4(position + normal * offset, 1.0), shadow.view_projection);
    if (clip.w <= 0.0) {
        return 1.0;
    }
    const float3 place = clip.xyz / clip.w;
    const float2 uv = place.xy * 0.5 + 0.5;
    float sum = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            const float2 tap = uv + float2(float(x), float(y)) * shadow.texel_uv_size;
            sum += frame.spot_shadow_map.SampleCmpLevelZero(
                frame.shadow_sampler, float3(tap, float(light.shadow_index)), place.z);
        }
    }
    return sum / 9.0;
}

// The same for a place in the air, which casts no shadow on itself: one comparison, as for the sun.
float spot_shadow_visibility_in_air(LightData light, float3 position) {
    const float4 clip =
        mul(float4(position, 1.0), frame.spot_shadows[light.shadow_index].view_projection);
    if (clip.w <= 0.0) {
        return 1.0;
    }
    const float3 place = clip.xyz / clip.w;
    return frame.spot_shadow_map.SampleCmpLevelZero(
        frame.shadow_sampler, float3(place.xy * 0.5 + 0.5, float(light.shadow_index)), place.z);
}
