#include <aurore/scene_renderer/particle_logic.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
#include <aurore/scene_renderer/vegetation_logic.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <glm/gtc/type_ptr.hpp>

namespace aurore::scene_renderer {

namespace {

constexpr float kTwoPi = 6.28318530718F;

[[nodiscard]] float fraction(float value) noexcept {
    return value - std::floor(value);
}

// One round of the PCG hash (Jarzynski and Olano 2020).
[[nodiscard]] std::uint32_t pcg_hash(std::uint32_t value) noexcept {
    const std::uint32_t state = (value * 747796405U) + 2891336453U;
    const std::uint32_t word = ((state >> ((state >> 28U) + 4U)) ^ state) * 277803737U;
    return (word >> 22U) ^ word;
}

void put_vec3(float (&destination)[3], const core::Vec3& value) noexcept {
    std::memcpy(destination, glm::value_ptr(value), sizeof(destination));
}

[[nodiscard]] core::Vec3 swirl(const core::Vec3& position, float box_size, float waves,
                               const core::Vec3& phase) noexcept {
    const core::Vec3 p = position * (kTwoPi * waves / box_size);
    return {std::sin(p.z + phase.x) + std::cos(p.y + phase.y),
            std::sin(p.x + phase.y) + std::cos(p.z + phase.z),
            std::sin(p.y + phase.z) + std::cos(p.x + phase.x)};
}

[[nodiscard]] core::Vec3 phases(float time, const core::Vec3& frequencies) noexcept {
    const core::Vec3 turns = time * frequencies;
    return kTwoPi * core::Vec3{fraction(turns.x), fraction(turns.y), fraction(turns.z)};
}

// How the kinds look and move, by the constants of layouts/particles.slang.
constexpr std::array<ParticleKind, kParticleKindCount> kKinds = {{
    // Dust: fine and pale, bright only against the sun.
    {.albedo = {0.95F, 0.90F, 0.82F},
     .anisotropy = 0.7F,
     .box_size = 12.0F,
     .radius = 0.0025F,
     .fall_speed = 0.01F,
     .turbulence = 0.08F,
     .drift_share = 1.0F,
     .opacity = 1.0F},
    // Pollen: rarer and larger, soft yellow, with a mind of its own.
    {.albedo = {0.98F, 0.90F, 0.62F},
     .anisotropy = 0.45F,
     .box_size = 16.0F,
     .radius = 0.0045F,
     .fall_speed = 0.04F,
     .turbulence = 0.2F,
     .drift_share = 1.0F,
     .opacity = 1.0F},
    // Rain: clear drops, which show the mean of what is around them. Wider than real ones, whose
    // streaks would hardly show.
    {.albedo = {0.95F, 0.97F, 1.0F},
     .anisotropy = 0.5F,
     .box_size = 22.0F,
     .radius = 0.003F,
     .fall_speed = 8.0F,
     .turbulence = 0.4F,
     .drift_share = 1.5F,
     .opacity = 0.6F,
     .splash_radius = 0.04F,
     .falls = 1},
    // Snow: loose white flakes, which the air carries more than they fall. They shine against the
    // sun, but less than dust.
    {.albedo = {0.95F, 0.97F, 1.0F},
     .anisotropy = 0.3F,
     .box_size = 20.0F,
     .radius = 0.012F,
     .fall_speed = 1.0F,
     .turbulence = 0.7F,
     .drift_share = 1.0F,
     .opacity = 1.0F,
     .falls = 1},
}};

} // namespace

std::array<std::uint32_t, kParticleKindCount>
particle_slots(const ParticleQuality& quality) noexcept {
    return {quality.dust_slots, quality.pollen_slots, quality.rain_slots, quality.snow_slots};
}

float particles_in_use(float amount, std::uint32_t slots) noexcept {
    return std::isfinite(amount) ? std::clamp(amount, 0.0F, 1.0F) * static_cast<float>(slots)
                                 : 0.0F;
}

float particle_time_step(double time_step) noexcept {
    return std::isfinite(time_step)
               ? static_cast<float>(std::clamp(time_step, 0.0, kMaxParticleStep))
               : 0.0F;
}

ParticleParams make_particle_params(const ParticleInput& input, const ParticleQuality& quality,
                                    const core::Camera& camera, std::uint32_t width,
                                    std::uint32_t height, float cluster_range, double time_seconds,
                                    double time_step) noexcept {
    ParticleParams params{};
    const core::Mat4 view_projection = reverse_z_view_projection(camera);
    std::memcpy(params.view_projection, glm::value_ptr(view_projection),
                sizeof(params.view_projection));
    const BackgroundBasis basis = background_basis(camera);
    put_vec3(params.camera_position, camera.position);
    put_vec3(params.camera_forward, basis.forward);
    put_vec3(params.camera_right, glm::normalize(basis.right_scaled));
    put_vec3(params.camera_up, glm::normalize(basis.up_scaled));
    params.pixel_size =
        2.0F * glm::length(basis.up_scaled) / static_cast<float>(std::max(height, 1U));
    params.near_plane = camera.near_plane;
    params.cluster_range = cluster_range;
    params.screen_size[0] = static_cast<float>(width);
    params.screen_size[1] = static_cast<float>(height);
    const glm::vec2 depth = reverse_z_depth_terms(camera);
    params.depth_scale = depth.x;
    params.depth_offset = depth.y;
    params.time = wind_time_seconds(time_seconds);
    params.time_step = particle_time_step(time_step);
    const core::Vec3& wind = input.wind_velocity;
    if (std::isfinite(wind.x) && std::isfinite(wind.y) && std::isfinite(wind.z)) {
        // One gust for the whole box: one that travelled through it would gather the particles.
        const float gust = wind_gust(
            camera.position,
            {.velocity = wind,
             .gustiness = std::isfinite(input.wind_gustiness) ? input.wind_gustiness : 0.0F,
             .time = params.time});
        put_vec3(params.drift, wind * (gust * kParticleWindShare));
    }
    const std::array<float, kParticleKindCount> amounts = {input.dust, input.pollen, input.rain,
                                                           input.snow};
    const std::array<std::uint32_t, kParticleKindCount> slots = particle_slots(quality);
    for (std::size_t kind = 0; kind < kKinds.size(); ++kind) {
        params.kinds[kind] = kKinds[kind];
        params.kinds[kind].in_use = particles_in_use(amounts[kind], slots[kind]);
    }
    ParticleKind& rain = params.kinds[gpu_layouts::kParticleRain];
    core::Vec3 velocity = glm::make_vec3(params.drift) * rain.drift_share;
    velocity.y -= rain.fall_speed;
    put_vec3(rain.streak, velocity * kParticleShutterSeconds);
    return params;
}

core::Vec3 particle_start(const ParticleKind& kind, std::uint32_t slot) noexcept {
    std::uint32_t hash = pcg_hash(slot ^ 0x2545F491U);
    const auto next = [&hash] {
        hash = pcg_hash(hash);
        return (static_cast<float>(hash >> 8U) * (1.0F / 16777216.0F)) - 0.5F;
    };
    const float x = next();
    const float y = next();
    const float z = next();
    return core::Vec3{x, y, z} * kind.box_size;
}

core::Vec3 particle_turbulence(const core::Vec3& position, float box_size, float time) noexcept {
    const core::Vec3 slow = phases(time, {0.0625F, 0.125F, 0.1875F});
    const core::Vec3 fast = phases(time, {0.3125F, 0.25F, 0.4375F});
    const core::Vec3 large = swirl(position, box_size, 5.0F, slow);
    const core::Vec3 small = swirl({position.y, position.z, position.x}, box_size, 13.0F, fast);
    return (0.6F * large) + (0.35F * core::Vec3{small.z, small.x, small.y});
}

core::Vec3 particle_wrap(const core::Vec3& position, const core::Vec3& camera,
                         float box_size) noexcept {
    const core::Vec3 offset = position - camera;
    return position - (box_size * glm::floor((offset / box_size) + 0.5F));
}

core::Vec3 particle_step(const ParticleParams& params, const ParticleKind& kind,
                         const core::Vec3& position) noexcept {
    core::Vec3 velocity =
        (glm::make_vec3(params.drift) * kind.drift_share) +
        (kind.turbulence * particle_turbulence(position, kind.box_size, params.time));
    velocity.y -= kind.fall_speed;
    return position + (velocity * params.time_step);
}

std::optional<float> particle_landing(const core::Vec3& from, const core::Vec3& to,
                                      float from_height, float to_height) noexcept {
    const bool lands =
        from_height >= 0.0F && to_height < 0.0F && -to_height <= 2.0F * (from.y - to.y);
    return lands ? std::optional(from_height / (from_height - to_height)) : std::nullopt;
}

core::Vec3 particle_move(const ParticleParams& params, const ParticleKind& kind,
                         const core::Vec3& position) noexcept {
    return particle_wrap(particle_step(params, kind, position),
                         glm::make_vec3(params.camera_position), kind.box_size);
}

} // namespace aurore::scene_renderer
