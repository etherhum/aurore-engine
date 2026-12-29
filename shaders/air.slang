// air.slang - what the air does to the light of something on its way to the camera: the fog, the haze
// and the clouds near the camera. The post pass applies it to surfaces and clouds, the particles each
// to itself (ADR-0056 Decision 4). Included, never compiled alone, after the frame block and the
// headers it needs.

// The lit shader's ambient term without an environment (lit_common.slang's kAmbientColor).
static const float3 kAmbientColor = float3(0.03, 0.03, 0.035) * kRelativeIntensityScale;
static const float kInversePi = 0.31830989;
// The camera leaves the shade of the clouds over this height above their base (m).
static const float kCloudLayerDepth = 1000.0;

// Who looks, and what this frame has in its air (kPost*, layouts/frame.slang).
struct AirView {
    float3 position;
    float2 screen_size; // pixels
    uint flags;
};

// The light below a closed layer of clouds, which the air there has in place of a clear sky's.
struct CoveredLight {
    float closed;   // how far it takes the place of the clear sky's, 0 under an open one
    float3 air;     // the radiance of air too deep to see through, the same in every direction
    float3 ground;  // what is left of the light on the ground, as a part of a clear sky's
};

CoveredLight light_under_clouds(AirView view) {
    CoveredLight light;
    light.closed = 0.0;
    light.air = float3(0.0, 0.0, 0.0);
    light.ground = float3(1.0, 1.0, 1.0);
    if ((view.flags & kPostClouds) == 0u) {
        return light;
    }
    const CloudShadowParams clouds = frame.cloud_shadow[0];
    light.closed = clouds.cover * (1.0 - smoothstep(clouds.ceiling, clouds.ceiling + kCloudLayerDepth,
                                                    view.position.y));
    if (!(light.closed > 0.0)) {
        return light;
    }
    const float3 up = float3(0.0, 1.0, 0.0);
    const float intensity = frame.environment[0].intensity;
    const LightData sun = frame.lights[0];
    const float travel_length = max(length(sun.position_or_direction), 1e-6);
    const float3 direct = sun.color * (sun.intensity * kInversePi *
                                       max(-sun.position_or_direction.y / travel_length, 0.0));
    const float3 clear =
        max(evaluate_environment_diffuse_sh(frame.clear_sky_diffuse[0], up), 0.0) * intensity + direct;
    const float3 cloudy =
        max(evaluate_environment_diffuse_sh(frame.environment_diffuse[0], up), 0.0) * intensity +
        direct * clouds.open;
    light.ground = lerp(light.ground, saturate(cloudy / max(clear, 1e-6)), light.closed);
    // The air scatters what comes from every direction: the mean of the environment, and the sun.
    light.air = max(frame.environment_diffuse[0].coefficients[0].rgb, 0.0) * intensity +
                sun.color * (sun.intensity * clouds.open * 0.25 * kInversePi);
    return light;
}

// textured_mesh.frag.slang's former apply_aerial_perspective, from a reconstructed position: the
// radiance is attenuated by the mean transmittance to the camera and the in-scattered sunlight,
// times `exposure`, is added; nearer than the first slice's centre the volume fades to no effect.
float3 apply_aerial_perspective(AirView view, float3 color, float2 uv, float3 world_position,
                                float exposure) {
    const AtmosphereParams params = frame.atmosphere[0];
    if ((params.flags & kAtmosphereFlagAerialPerspective) == 0u) {
        return color;
    }
    const float size = float(kAtmosphereAerialPerspectiveSize);
    const float distance =
        length(world_position - view.position) * kAtmosphereKilometresPerSceneUnit;
    const float w = aerial_perspective_slice_coordinate(distance);
    const float first = 0.5 / size;
    const float weight = saturate(w / first);
    const float4 haze = frame.atmosphere_aerial_perspective.SampleLevel(
        frame.linear_clamp, float3(uv, clamp(w, first, 1.0 - first)), 0.0);
    const float transmittance = lerp(1.0, haze.a, weight);
    const float3 inscattering = haze.rgb * params.haze_illuminance * weight;
    return color * transmittance + inscattering * exposure;
}

// The same below a closed layer of clouds: the air sends their light in place of the clear sky's.
float3 apply_haze(AirView view, float3 color, float2 uv, float3 world_position, float exposure,
                  CoveredLight under) {
    const float3 clear = apply_aerial_perspective(view, color, uv, world_position, exposure);
    if (!(under.closed > 0.0)) {
        return clear;
    }
    // The haze over white less the haze over black is its transmittance.
    const float3 through =
        apply_aerial_perspective(view, float3(1.0, 1.0, 1.0), uv, world_position, exposure) -
        apply_aerial_perspective(view, float3(0.0, 0.0, 0.0), uv, world_position, exposure);
    return lerp(clear, color * through + under.air * exposure * (1.0 - through), under.closed);
}

// The in-scattered radiance (rgb, pre-exposed) and transmittance (a) of the integrated fog volume
// from the camera to `distance` (<= the volumetric distance) along the pixel's ray. Texel z holds
// the integral to fog_slice_end(z), so the continuous slice index s = w * slice_count reaches texel
// z at s = z + 1; below s = 1 it fades from nothing (the camera) to texel 0.
float4 sample_fog_volume(FogParams params, float2 uv, float distance) {
    const float count = float(max(params.slice_count, 1u));
    const float s = fog_slice_coordinate(params, distance) * count;
    const float4 nearest =
        frame.fog_volume.SampleLevel(frame.linear_clamp, float3(uv, 0.5 / count), 0.0);
    if (s <= 1.0) {
        return lerp(float4(0.0, 0.0, 0.0, 1.0), nearest, s);
    }
    return frame.fog_volume.SampleLevel(frame.linear_clamp, float3(uv, (s - 0.5) / count), 0.0);
}

// The part of the sun that the clouds leave to the fog on a ray between two distances, by what each
// stretch sends to the camera: the shafts between clouds. The stretches grow with the distance, and
// their places change from pixel to pixel, so that their ends do not show.
float fog_cloud_visibility(AirView view, FogParams params, CloudShadowParams clouds, float2 uv,
                           float3 direction, float start, float end) {
    static const uint kStretches = 16;
    const float2 pixel = floor(uv * view.screen_size);
    const float place = frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715))));
    const float3 origin = view.position + direction * start;
    const float length = min(end - start, 1.0 / clouds.inverse_extent);
    float seen = 1.0; // the transmittance up to the stretch
    float before = 0.0;
    float lit = 0.0;
    float all = 0.0;
    for (uint i = 0; i < kStretches; ++i) {
        const float part = float(i + 1) / float(kStretches);
        const float after = length * part * part;
        const float beyond = exp(-height_fog_optical_depth(params, origin, direction, after));
        const float weight = max(seen - beyond, 1e-6);
        lit += weight * cloud_shadow_visibility(clouds, frame.cloud_shadow_map, frame.linear_clamp,
                                                origin + direction * lerp(before, after, place));
        all += weight;
        seen = beyond;
        before = after;
    }
    return lit / all;
}

// The volumetric height fog (ADR-0034 sections 1 to 4) over [0, distance] of the ray from the
// camera along `direction`: the volume up to the volumetric distance (when this frame wrote it;
// before that the analytic fog covers the whole ray), the analytic fog lit by the sun, which only
// clouds shade, and the sky beyond it, composed front to back. Radiance is pre-exposed by
// `exposure`.
float3 apply_fog(AirView view, float3 color, float2 uv, float3 direction, float distance,
                 float exposure) {
    const FogParams params = frame.fog[0];
    if ((params.flags & kFogFlagHasFog) == 0u || !(distance > 0.0)) {
        return color;
    }
    float3 inscattering = float3(0.0, 0.0, 0.0);
    float transmittance = 1.0;
    float analytic_start = 0.0;
    if ((view.flags & kPostFogVolume) != 0u) {
        // With clouds in it the volume is drawn last, in front of the haze and the far clouds.
        if ((view.flags & kPostNearClouds) == 0u) {
            const float4 volume =
                sample_fog_volume(params, uv, min(distance, params.volumetric_distance));
            inscattering = volume.rgb;
            transmittance = volume.a;
        }
        analytic_start = params.volumetric_distance;
    }
    if (distance > analytic_start) {
        const EnvironmentParams environment = frame.environment[0];
        float3 incident = (environment.flags & kEnvironmentFlagHasEnvironment) != 0u
                              ? max(frame.environment_diffuse[0].coefficients[0].rgb, float3(0.0, 0.0, 0.0)) *
                                    environment.intensity
                              : kAmbientColor;
        const LightData sun = frame.lights[0];
        const float travel_length = length(sun.position_or_direction);
        if (sun.intensity > 0.0 && travel_length > 0.0) {
            const CloudShadowParams clouds = frame.cloud_shadow[0];
            const float visibility =
                (clouds.flags & kCloudShadowReadable) != 0u
                    ? fog_cloud_visibility(view, params, clouds, uv, direction, analytic_start,
                                           distance)
                    : 1.0;
            incident += sun.color * (sun.intensity * visibility) *
                        henyey_greenstein_phase(params.anisotropy,
                                                dot(direction, -sun.position_or_direction /
                                                                   travel_length));
        }
        // lighting::analytic_height_fog: albedo * incident * (1 - T) seen from analytic_start.
        const float depth = height_fog_optical_depth(
            params, view.position + direction * analytic_start, direction,
            distance - analytic_start);
        const float beyond = exp(-depth);
        const float scattered = depth < 1e-3 ? depth * (1.0 - 0.5 * depth) : 1.0 - beyond;
        inscattering += transmittance * params.albedo * incident * (scattered * exposure);
        transmittance *= beyond;
    }
    return color * transmittance + inscattering;
}

// The volume with the fog and the clouds near the camera, in front of `color`.
float3 apply_near_clouds(AirView view, float3 color, float2 uv, float distance) {
    if ((view.flags & kPostNearClouds) == 0u) {
        return color;
    }
    const FogParams params = frame.fog[0];
    const float4 volume =
        sample_fog_volume(params, uv, min(distance, params.volumetric_distance));
    return color * volume.a + volume.rgb;
}
