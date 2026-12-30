// compose.slang - the light that reaches the camera at one pixel (ADR-0034 section 2), before the
// tone map: the scene with the fog, the haze, the clouds and the particles in front of it. The post
// pass shows it and exposure_histogram.comp.slang measures it. Included, never compiled alone, after
// the frame block, air.slang and the headers they need, the push constants `pc` (PostPushConstants)
// and a block `pass` with the images that it reads (scene_color to particles of
// post_process.frag.slang).

// Over this distance the light of the air takes the place of what lies behind (m).
static const float kHazeDistance = 20000.0;

// The clear sky or the far ground along `direction`, pre-exposed, as it is seen from below the clouds.
float3 cover_background(float3 color, float3 direction, float exposure, CoveredLight under) {
    if (!(under.closed > 0.0)) {
        return color;
    }
    const float radius = frame.atmosphere[0].bottom_radius / kAtmosphereKilometresPerSceneUnit;
    const float height = max(pc.camera_position.xyz.y, 0.0);
    if (direction.y < -sqrt(2.0 * height / radius)) {
        return color * under.ground;
    }
    // How far the ray goes below the clouds: far away the air hides what lies behind it.
    const float room = max(frame.cloud_shadow[0].ceiling - height, 0.0);
    const float path =
        2.0 * room /
        max(direction.y + sqrt(direction.y * direction.y + 2.0 * room / radius), 1e-6);
    const float share = under.closed * (1.0 - exp(-path / kHazeDistance));
    return lerp(color, under.air * exposure, share);
}

// The clouds of the four half-resolution pixels around this one, without those that were marched to
// another surface: a ridge keeps its edge, and the sky beside it its clouds.
void enlarge_clouds(float2 uv, float surface, out float4 color, out float distance) {
    const uint2 scene_size = uint2(pc.screen_size);
    const int2 last = int2(cloud_half_size(scene_size)) - 1;
    const float2 position = uv * pc.screen_size * 0.5 - 0.5;
    const float2 base = floor(position);
    const float2 part = position - base;
    const int2 covering = int2(uv * pc.screen_size) / 2;
    color = float4(0.0, 0.0, 0.0, 0.0);
    distance = 0.0;
    float weights = 0.0;
    for (int i = 0; i < 4; ++i) {
        const int2 corner = int2(i & 1, i >> 1);
        const int2 texel = clamp(int2(base) + corner, int2(0, 0), last);
        const float2 there = pass.cloud_distance.Load(int3(texel, 0)).rg;
        const float2 side = lerp(1.0 - part, part, float2(corner));
        // The pixel that covers this one is there when no other fits: its surface is the farthest.
        const float weight = cloud_same_surface(there.g * 1000.0, surface) ? side.x * side.y
                             : all(texel == covering)                      ? 1e-4
                                                                           : 0.0;
        color += pass.cloud_color.Load(int3(texel, 0)) * weight;
        distance += there.r * weight;
        weights += weight;
    }
    if (weights > 0.0) {
        color /= weights;
        distance /= weights;
    } else {
        color = float4(0.0, 0.0, 0.0, 1.0);
    }
}

// The clouds (ADR-0055) over `color`, which is final but for the tone map: `limit` is how far the
// surface behind them is, or how far the background is fogged. The fog and the haze in front of the
// clouds cover them as they would a surface at the clouds' distance.
float3 apply_clouds(AirView view, float3 color, float2 uv, float3 direction, bool surface,
                    float limit, float exposure, CoveredLight under) {
    float4 clouds;
    float weighted_distance;
    enlarge_clouds(uv, surface ? min(limit, kCloudFadeEnd) : kCloudFadeEnd, clouds,
                   weighted_distance);
    const float hidden = 1.0 - clouds.a;
    if (!(hidden > 1e-3)) {
        return color;
    }
    const float distance = weighted_distance / hidden * 1000.0;
    if (surface && distance > limit) {
        return color; // the surface is in front of them
    }
    float3 cloud =
        apply_fog(view, clouds.rgb / hidden, uv, direction, min(distance, limit), exposure);
    cloud = apply_haze(view, cloud, uv, view.position + direction * distance, exposure, under);
    return color * clouds.a + cloud * hidden;
}

// What floats before everything else at `texel`, black without particles.
float4 floating_light(int3 texel) {
    return (pc.fog_flags & kPostParticles) != 0u ? pass.particles.Load(texel)
                                                 : float4(0.0, 0.0, 0.0, 0.0);
}

// The light, pre-exposed, of the pixel whose centre is `centre`: `scene` is its scene radiance
// (alpha 1) and `floating` its floating_light.
float3 composed_light(float2 centre, float4 scene, float4 floating) {
    const float2 uv = centre / max(pc.screen_size, float2(1.0, 1.0));
    const int3 texel = int3(int2(centre), 0);
    AirView view;
    view.position = pc.camera_position.xyz;
    view.screen_size = pc.screen_size;
    view.flags = pc.fog_flags;
    const float exposure = exposure_multiplier(frame.exposure[0]);
    const CoveredLight under = light_under_clouds(view);
    float3 color = scene.rgb;
    const float depth = pass.scene_depth.Load(texel);
    // Reverse-Z (ADR-0036 section 1, 0037:T003d): the scene renderer clears its depth to 0 (the far
    // plane) and surfaces write greater depths, so 0 is "no surface".
    if (depth > 0.0) {
        const float4 world = mul(float4(uv * 2.0 - 1.0, depth, 1.0), pc.inverse_view_projection);
        const float3 position = world.xyz / world.w;
        const float3 offset = position - pc.camera_position.xyz;
        const float distance = length(offset);
        color = apply_fog(view, color, uv, offset / max(distance, 1e-6), distance, exposure);
        color = apply_haze(view, color, uv, position, exposure, under);
        if ((pc.fog_flags & kPostClouds) != 0u) {
            color = apply_clouds(view, color, uv, offset / max(distance, 1e-6), true, distance,
                                 exposure, under);
        }
        color = apply_near_clouds(view, color, uv, distance);
    } else {
        // The background (no surface): fogged to the background fog distance along the pixel's ray
        // (far_plane carries SceneRenderer's background_fog_distance, ADR-0036 section 4).
        const float4 far_point =
            mul(float4(uv * 2.0 - 1.0, 0.5, 1.0), pc.inverse_view_projection);
        const float3 direction = normalize(far_point.xyz / far_point.w - pc.camera_position.xyz);
        color = cover_background(color, direction, exposure, under);
        color = apply_fog(view, color, uv, direction, pc.far_plane, exposure);
        if ((pc.fog_flags & kPostClouds) != 0u) {
            color = apply_clouds(view, color, uv, direction, false, pc.far_plane, exposure, under);
        }
        color = apply_near_clouds(view, color, uv, frame.fog[0].volumetric_distance);
    }
    return color * (1.0 - floating.a) + floating.rgb;
}
