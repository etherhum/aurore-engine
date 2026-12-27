// particle_motion.slang - how the particles around the camera move (ADR-0056 Decisions 1 and 2).
// Included, never compiled alone. Its C++ twin is scene_renderer/particle_logic.cpp, which also
// gives each slot its first place: a change here needs the same change there.
import layouts.particles;

static const float kParticleTwoPi = 6.28318530718;

// One octave of the turbulence: `waves` whole waves fit in the box, so the air on one side of the box
// goes on at the other, and what leaves on one side and comes back on the other never gathers. The
// field has no divergence (an Arnold-Beltrami-Childress flow).
float3 particle_swirl(float3 position, float box_size, float waves, float3 phase) {
    const float3 p = position * (kParticleTwoPi * waves / box_size);
    return float3(sin(p.z + phase.x) + cos(p.y + phase.y), sin(p.x + phase.y) + cos(p.z + phase.z),
                  sin(p.y + phase.z) + cos(p.x + phase.x));
}

// The turbulence, about 1 m/s. Its clock may wrap: every frequency is a multiple of 1/16 Hz.
float3 particle_turbulence(float3 position, float box_size, float time) {
    const float3 slow = kParticleTwoPi * frac(time * float3(0.0625, 0.125, 0.1875));
    const float3 fast = kParticleTwoPi * frac(time * float3(0.3125, 0.25, 0.4375));
    return 0.6 * particle_swirl(position, box_size, 5.0, slow) +
           0.35 * particle_swirl(position.yzx, box_size, 13.0, fast).zxy;
}

// `position` in the box around the camera: what leaves it on one side comes back on the other.
float3 particle_wrap(float3 position, float3 camera, float box_size) {
    const float3 offset = position - camera;
    return position - box_size * floor(offset / box_size + 0.5);
}

// Where a step takes it, in the box or out of it.
float3 particle_step(ParticleKind kind, float3 position, float3 drift, float time, float time_step) {
    float3 velocity = drift * kind.drift_share +
                      kind.turbulence * particle_turbulence(position, kind.box_size, time);
    velocity.y -= kind.fall_speed;
    return position + velocity * time_step;
}

float3 particle_move(ParticleKind kind, float3 position, float3 drift, float3 camera, float time,
                     float time_step) {
    return particle_wrap(particle_step(kind, position, drift, time, time_step), camera,
                         kind.box_size);
}

// The part of the step from `from` to `to` after which a drop meets the surface, by its heights over
// the surface at both ends, or -1. A drop that the wind blows in under a roof ends far below it and
// does not land there.
float particle_landing(float3 from, float3 to, float from_height, float to_height) {
    const bool lands =
        from_height >= 0.0 && to_height < 0.0 && -to_height <= 2.0 * (from.y - to.y);
    return lands ? from_height / (from_height - to_height) : -1.0;
}
