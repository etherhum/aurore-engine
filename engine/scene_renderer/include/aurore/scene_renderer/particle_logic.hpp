#pragma once

// The particles around the camera (ADR-0056, 0053:T002): what the caller asks for, the record the
// shaders read, and the C++ twin of their movement (shaders/particle_motion.slang), tested
// window-free.

#include <aurore/core/camera.hpp>
#include <aurore/core/math.hpp>
#include <aurore/gpu_layouts/particles.hpp>
#include <aurore/scene_renderer/grass_logic.hpp>
#include <aurore/scene_renderer/quality.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace aurore::scene_renderer {

using gpu_layouts::kParticleKindCount;
using gpu_layouts::Particle;
using gpu_layouts::ParticleKind;
using gpu_layouts::ParticleParams;
static_assert(sizeof(Particle) == 48);

// What floats in the scene's air. Amounts are in [0, 1]: 0 is none, 1 every slot of the quality
// level. Non-finite numbers count as 0.
struct ParticleInput {
    float dust = 0.0F;
    float pollen = 0.0F;
    // Any of these has the map from above drawn (cover_logic.hpp).
    float leaves = 0.0F; // leaf_logic.hpp
    float rain = 0.0F;
    float snow = 0.0F;
    core::Vec3 wind_velocity{0.0F}; // m/s
    float wind_gustiness = 0.0F;    // [0, 1]
    // Each leaf has a linear albedo between these.
    core::Vec3 leaf_color_first{0.10F, 0.12F, 0.03F};
    core::Vec3 leaf_color_second{0.30F, 0.14F, 0.03F};
    // The character's trail (GrassTrail) and the height of its feet now, which lift leaves as it
    // walks. Empty outside Play.
    std::span<const GrassPusher> pushers{};
    float feet_height = 0.0F;
    // The scene under the camera is another than in the last frame (a load, Play or Stop): the
    // leaves start anew, spread as if they had fallen for long.
    bool restart = false;
};

// The clock moves the particles by at most this much in a frame (s), so a pause makes no jump.
inline constexpr double kMaxParticleStep = 1.0 / 15.0;
// A drop is a streak as long as its way in this time (s), a film camera's at 24 images a second.
inline constexpr float kParticleShutterSeconds = 1.0F / 48.0F;
// The particles float near the ground, where the wind has this part of its speed.
inline constexpr float kParticleWindShare = 0.4F;

[[nodiscard]] std::array<std::uint32_t, kParticleKindCount>
particle_slots(const ParticleQuality& quality) noexcept;

// The slots a kind draws, the last one in part.
[[nodiscard]] float particles_in_use(float amount, std::uint32_t slots) noexcept;

// A step of the clock limited to [0, kMaxParticleStep]; none for one that is no number.
[[nodiscard]] float particle_time_step(double time_step) noexcept;

// The frame's record: the camera's, the wind's and the kinds'. `time_step` is limited to
// [0, kMaxParticleStep]; the light clusters end at `cluster_range`.
[[nodiscard]] ParticleParams make_particle_params(const ParticleInput& input,
                                                  const ParticleQuality& quality,
                                                  const core::Camera& camera, std::uint32_t width,
                                                  std::uint32_t height, float cluster_range,
                                                  double time_seconds, double time_step) noexcept;

// Where a slot of `kind` starts, anywhere in a box around the origin. The first step brings it to
// the camera's box, so the particles never come in as a front.
[[nodiscard]] core::Vec3 particle_start(const ParticleKind& kind, std::uint32_t slot) noexcept;

// The twin of shaders/particle_motion.slang. The turbulence repeats with the box and has no
// divergence, so the particles stay evenly spread.
[[nodiscard]] core::Vec3 particle_turbulence(const core::Vec3& position, float box_size,
                                             float time) noexcept;
[[nodiscard]] core::Vec3 particle_wrap(const core::Vec3& position, const core::Vec3& camera,
                                       float box_size) noexcept;
// Where a step takes a particle, before it wraps.
[[nodiscard]] core::Vec3 particle_step(const ParticleParams& params, const ParticleKind& kind,
                                       const core::Vec3& position) noexcept;
// The part of a step after which a drop meets the surface, by its heights over it at both ends;
// none for one that stays over it, was below it, or is blown in under a roof.
[[nodiscard]] std::optional<float> particle_landing(const core::Vec3& from, const core::Vec3& to,
                                                    float from_height, float to_height) noexcept;
// One step of `kind` with the record's wind, clock and camera.
[[nodiscard]] core::Vec3 particle_move(const ParticleParams& params, const ParticleKind& kind,
                                       const core::Vec3& position) noexcept;

} // namespace aurore::scene_renderer
