// sun_shadow.slang - one comparison sample of the sun's cascades for a point in the air. Included,
// never compiled alone, after frame_block.slang. Only for a frame whose cascades are valid.
import layouts.shadows;

// lit_common.slang's constants.
static const float kShadowBiasMin = 0.0015;
static const float kShadowFadeFraction = 0.1; // ADR-0036 section 3

// 1 lit, 0 shadowed. The cascade is selected like lit_common.slang's compute_shadow_factor, without
// its normal offset and slope bias.
float sun_shadow_visibility(float3 position, float view_z) {
    // Beyond the shadow distance (the last cascade's end, ADR-0036 section 3) the sun is unshadowed,
    // faded out like lit_common.slang's compute_shadow_factor.
    const float shadow_end = frame.shadow_cascades[kCascadeCount - 1].far_split_depth;
    if (view_z >= shadow_end) {
        return 1.0;
    }
    const float fade =
        saturate((view_z - shadow_end * (1.0 - kShadowFadeFraction)) /
                 max(shadow_end * kShadowFadeFraction, 1e-4));
    uint cascade_index = kCascadeCount - 1;
    for (uint i = 0; i < kCascadeCount; ++i) {
        if (view_z <= frame.shadow_cascades[i].far_split_depth) {
            cascade_index = i;
            break;
        }
    }
    const float4 light_clip =
        mul(float4(position, 1.0), frame.shadow_cascades[cascade_index].view_projection);
    const float3 light_ndc = light_clip.xyz / light_clip.w;
    const float2 shadow_uv = light_ndc.xy * 0.5 + 0.5;
    return lerp(frame.shadow_map.SampleCmpLevelZero(frame.shadow_sampler,
                                                    float3(shadow_uv, float(cascade_index)),
                                                    light_ndc.z - kShadowBiasMin),
                1.0, fade);
}
