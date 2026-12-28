// particles.comp.slang - moves the particles of one kind around the camera and lights each where it is
// (ADR-0056 Decisions 1, 2 and 4). A particle keeps its slot, so the same clock gives the same
// image. Rain and snow stop at the map from above (Decision 3): what is below the highest surface is
// not drawn, and a drop that has just crossed it leaves a splash there. The colour is the light it scatters
// to the camera, pre-exposed, behind the fog and the haze in front of it: albedo * (the sun, shadowed
// by the scene and the clouds, and the point lights and spots of its cluster, the spots shadowed by
// their maps with SPOT_SHADOWS = 1, each times the Henyey-Greenstein phase, plus the mean radiance around it).
import layouts.frame;
import layouts.lighting;
#include "atmosphere_common.slang"
#include "cloud_shadow.slang"
#include "environment_params.slang"
#include "frame_block.slang"
#include "fog_common.slang"
#include "sun_shadow.slang"
#include "air.slang"
#include "wind.slang"
#include "cover.slang"
#include "particle_motion.slang"

// Permutation (particles.comp.slang.json): 1 in a frame that has the spots' shadow maps.
#ifndef SPOT_SHADOWS
#define SPOT_SHADOWS 0
#endif
#if SPOT_SHADOWS
#include "spot_shadow.slang"
#endif

struct PassResources {
    StructuredBuffer<ParticleParams> params; // one record
    RWStructuredBuffer<Particle> particles;
    StructuredBuffer<CoverParams> cover; // one record
    Texture2D<float> cover_map;            // unread unless the record is readable
};

ParameterBlock<PassResources> pass;

[[vk::push_constant]]
ParticlePushConstants pc;

// A particle is drawn at least this many pixels wide from its centre, and fades instead.
static const float kMinPixels = 1.5;
// The mean of particles.frag.slang's profile over the disk.
static const float kProfileMean = 1.0 / 3.0;
// A particle fades in between these distances (m), so that none fills the view.
static const float kNearFadeStart = 0.25;
static const float kNearFadeEnd = 1.0;
// It fades out over this last part of the way to the sides of the box.
static const float kFarFade = 0.3;
static const float kSplashSeconds = 0.2;
// A splash is drawn at least this many pixels wide from its centre: it has droplets of its own.
static const float kMinSplashPixels = 7.0;
// The mean of particles.frag.slang's profile across a streak.
static const float kStreakProfileMean = 8.0 / 15.0;

float height_over_cover(float3 position) {
    return position.y - cover_height(pass.cover[0], pass.cover_map, position.xz);
}

float3 scattered_light(ParticleParams params, ParticleKind kind, float3 position, float3 direction,
                       float view_depth, float2 uv) {
    const EnvironmentParams environment = frame.environment[0];
    float3 light = (environment.flags & kEnvironmentFlagHasEnvironment) != 0u
                       ? max(frame.environment_diffuse[0].coefficients[0].rgb, 0.0) *
                             environment.intensity
                       : kAmbientColor;
    const LightData sun = frame.lights[0];
    const float travel_length = length(sun.position_or_direction);
    if (sun.intensity > 0.0 && travel_length > 0.0) {
        float visibility = cloud_shadow_visibility(frame.cloud_shadow[0], frame.cloud_shadow_map,
                                                   frame.linear_clamp, position);
        if ((pc.flags & kParticleShadows) != 0u) {
            visibility *= sun_shadow_visibility(position, view_depth);
        }
        light += sun.color * (sun.intensity * visibility *
                              henyey_greenstein_phase(
                                  kind.anisotropy,
                                  dot(direction, -sun.position_or_direction / travel_length)));
    }
    if ((pc.flags & kParticlePointLights) != 0u && view_depth <= params.cluster_range) {
        const ClusterLightRange range = frame.cluster_ranges[fog_cluster_index(
            uv, view_depth, params.near_plane, params.cluster_range)];
        for (uint i = 0; i < range.count; ++i) {
            const LightData lamp = frame.lights[frame.light_indices[range.offset + i]];
            // Not the fog strength: a drop is a small surface.
            float3 arriving =
                punctual_light_scattering(lamp, kind.anisotropy, position, direction);
#if SPOT_SHADOWS
            if (lamp.shadow_index != kNoLightShadow) {
                arriving *= spot_shadow_visibility_in_air(lamp, position);
            }
#endif
            light += arriving;
        }
    }
    return kind.albedo * light;
}

[shader("compute")][numthreads(kParticleGroupSize, 1, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    const ParticleParams params = pass.params[0];
    const ParticleKind kind = params.kinds[pc.kind];
    const uint slot = id.x;
    if (float(slot) >= kind.in_use) {
        return;
    }
    const Particle before = pass.particles[slot];
    const float3 moved =
        particle_step(kind, before.position, params.drift, params.time, params.time_step);
    Particle particle;
    particle.position = particle_wrap(moved, params.camera_position, kind.box_size);
    particle.landing = before.landing;
    particle.splash = max(before.splash - params.time_step / kSplashSeconds, 0.0);
    bool covered = false;
    if (kind.splash_radius > 0.0) {
        const float part = particle_landing(before.position, moved,
                                            height_over_cover(before.position),
                                            height_over_cover(moved));
        if (part >= 0.0) {
            particle.landing = lerp(before.position, moved, part);
            particle.landing.y -= height_over_cover(particle.landing);
            particle.splash = 1.0;
        }
    }
    if (kind.falls != 0u) {
        covered = height_over_cover(particle.position) < 0.0;
    }
    particle.radius = 0.0;
    particle.color = float4(0.0, 0.0, 0.0, 0.0);

    const bool splash = particle.splash > 0.0;
    const float3 position = splash ? particle.landing : particle.position;
    const float3 offset = position - params.camera_position;
    const float distance = length(offset);
    const float view_depth = dot(offset, params.camera_forward);
    const float4 clip = mul(float4(position, 1.0), params.view_projection);
    const float streak = length(kind.streak);
    float fade =
        smoothstep(kNearFadeStart, kNearFadeEnd, distance) *
        (1.0 - smoothstep(1.0 - kFarFade, 1.0, distance / (0.5 * kind.box_size))) *
        saturate(kind.in_use - float(slot));
    if (splash) {
        fade *= smoothstep(0.0, 0.5, particle.splash);
    } else if (covered) {
        fade = 0.0;
    }
    // A speck is at most a few pixels wide, or near enough to the centre of the view to be drawn.
    if (fade > 0.0 && view_depth > params.near_plane &&
        max(abs(clip.x), abs(clip.y)) < clip.w * 1.1 + 2.0 * streak) {
        const float size = 0.5 + float(wind_pcg_hash(slot) >> 8u) * (1.0 / 16777216.0);
        const float radius = (splash ? kind.splash_radius : kind.radius) * size;
        const float pixels = splash ? kMinSplashPixels : kMinPixels;
        particle.radius = max(radius, params.pixel_size * view_depth * pixels);
        const float share = radius / particle.radius;
        // What it loses in width it keeps in coverage: a speck both ways, a streak across.
        const float covering = splash          ? share * share
                               : streak > 0.0 ? share / kStreakProfileMean
                                               : share * share / kProfileMean;
        const float2 uv = clip.xy / clip.w * 0.5 + 0.5;
        const float3 direction = offset / distance;
        const float exposure = environment_exposure(frame.environment[0]);
        AirView view;
        view.position = params.camera_position;
        view.screen_size = params.screen_size;
        view.flags = pc.air_flags;
        float3 light = scattered_light(params, kind, position, direction, view_depth, uv) * exposure;
        light = apply_fog(view, light, uv, direction, distance, exposure);
        light = apply_haze(view, light, uv, position, exposure, light_under_clouds(view));
        light = apply_near_clouds(view, light, uv, distance);
        particle.color = float4(light, min(covering, 1.0) * kind.opacity * fade);
    }
    pass.particles[slot] = particle;
}
