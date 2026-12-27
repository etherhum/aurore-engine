// 0053:T002 (ADR-0056): the particles' movement in its C++ twin, and what a frame with particles
// records on the recording device.
#include <aurore/gpu_layouts/frame.hpp>
#include <aurore/gpu_layouts/particles.hpp>
#include <aurore/scene_renderer/particle_logic.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <glm/gtc/type_ptr.hpp>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "counting_device.hpp"
#include "log_capture.hpp"
#include "view_graph.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;
using Catch::Approx;

namespace {

using Frame = test::CountingDevice::FrameCommandList;

constexpr ParticleInput kWindy{
    .dust = 1.0F, .pollen = 1.0F, .wind_velocity = {3.0F, 0.0F, -1.0F}, .wind_gustiness = 0.5F};

core::Camera camera_at(const core::Vec3& position) {
    core::Camera camera;
    camera.position = position;
    camera.target = position + core::Vec3{0.0F, 0.0F, -1.0F};
    camera.aspect = 2.0F;
    return camera;
}

ParticleParams params_of(const ParticleInput& input, const core::Vec3& camera, double time,
                         double step) {
    return make_particle_params(input, {}, camera_at(camera), 200, 100, 50.0F, time, step);
}

// The parts of the box's 4 x 4 x 4 cells, 1 for an even spread.
std::array<float, 64> spread(const std::vector<core::Vec3>& particles, const core::Vec3& camera,
                             float box_size) {
    std::array<float, 64> cells{};
    for (const core::Vec3& particle : particles) {
        const core::Vec3 place = ((particle - camera) / box_size + 0.5F) * 4.0F;
        const auto cell = [](float value) {
            return static_cast<std::size_t>(std::clamp(value, 0.0F, 3.0F));
        };
        cells.at((((cell(place.x) * 4) + cell(place.y)) * 4) + cell(place.z)) +=
            64.0F / static_cast<float>(particles.size());
    }
    return cells;
}

struct Fixture {
    test::CountingDevice device;
    ParticleInput particles{.dust = 0.5F, .pollen = 0.25F, .wind_velocity = {}};
    FrameInput input;

    Fixture() {
        device.enable_frames(true);
        input.camera.aspect = 2.0F;
        input.render_width = 64;
        input.render_height = 32;
        input.particles = &particles;
    }

    static SceneRendererDesc desc(bool atmosphere = true) {
        SceneRendererDesc desc;
        desc.color_format = rhi::Format::R8G8B8A8_SRGB;
        desc.light_culling = false;
        desc.atmosphere = atmosphere;
        return desc;
    }

    const Frame& run(SceneRenderer& renderer, const ViewDesc& view = {}) {
        test::ViewGraph graph(device, input.render_width, input.render_height);
        renderer.begin_frame(input);
        REQUIRE(
            device.render_frame([&](rhi::CommandList& cmd) { graph.record(renderer, cmd, view); }));
        return device.last_frame();
    }
};

std::vector<std::string> particle_passes(const Frame& frame) {
    std::vector<std::string> names;
    for (const rhi::GpuPassTiming& timing : frame.timings) {
        if (timing.name.starts_with("Particle")) {
            names.push_back(timing.name);
        }
    }
    return names;
}

const std::vector<std::string> kBothPasses{"Particle simulation", "Particles"};

bool post_draws_particles(const Frame& frame) {
    for (auto it = frame.push_constant_log.rbegin(); it != frame.push_constant_log.rend(); ++it) {
        if (it->second.size() == sizeof(gpu_layouts::PostPushConstants)) {
            gpu_layouts::PostPushConstants push{};
            std::memcpy(&push, it->second.data(), sizeof(push));
            return (push.fog_flags & gpu_layouts::kPostParticles) != 0;
        }
    }
    FAIL("no post pass");
    return false;
}

std::vector<std::uint32_t> drawn_particles(const Frame& frame) {
    std::vector<std::uint32_t> counts;
    for (const auto& draw : frame.indexed_draws) {
        if (draw.index_count == 6) {
            counts.push_back(draw.instance_count);
        }
    }
    return counts;
}

} // namespace

TEST_CASE("the turbulence repeats with the box and neither gathers nor thins",
          "[scene_renderer][particles]") {
    constexpr float kBox = 24.0F;
    constexpr float kStep = 0.01F;
    float square = 0.0F;
    for (std::uint32_t i = 0; i < 200; ++i) {
        const core::Vec3 place = particle_start({.box_size = kBox}, i);
        const float time = 0.37F * static_cast<float>(i);
        const core::Vec3 here = particle_turbulence(place, kBox, time);
        square += glm::dot(here, here) / 200.0F;
        float divergence = 0.0F;
        for (int axis = 0; axis < 3; ++axis) {
            core::Vec3 along{0.0F};
            along[axis] = 1.0F;
            CHECK(glm::length(particle_turbulence(place + (along * kBox), kBox, time) - here) <
                  1.0e-3F);
            divergence += (particle_turbulence(place + (along * kStep), kBox, time)[axis] -
                           particle_turbulence(place - (along * kStep), kBox, time)[axis]) /
                          (2.0F * kStep);
        }
        CHECK(std::abs(divergence) < 1.0e-2F);
    }
    CHECK(std::sqrt(square) == Approx(1.2F).margin(0.3F)); // m/s
    // The wind's clock wraps without a jump.
    const core::Vec3 place{1.0F, 2.0F, 3.0F};
    CHECK(glm::length(particle_turbulence(place, kBox, static_cast<float>(kWindPeriodSeconds)) -
                      particle_turbulence(place, kBox, 0.0F)) < 1.0e-3F);
}

TEST_CASE("the particles stay evenly spread around a camera that moves",
          "[scene_renderer][particles]") {
    constexpr std::uint32_t kCount = 16384;
    const ParticleKind kind = params_of(kWindy, {}, 0.0, 0.0).kinds[gpu_layouts::kParticlePollen];
    std::vector<core::Vec3> particles(kCount);
    for (std::uint32_t slot = 0; slot < kCount; ++slot) {
        particles[slot] = particle_start(kind, slot);
    }
    core::Vec3 camera{0.0F};
    double time = 100.0;
    for (int frame = 0; frame < 300; ++frame) {
        // A walk, and one jump to another place.
        camera += frame == 150 ? core::Vec3{500.0F, 40.0F, -900.0F} : core::Vec3{0.1F, 0.0F, 0.05F};
        time += 1.0 / 20.0;
        const ParticleParams params = params_of(kWindy, camera, time, 1.0 / 20.0);
        for (core::Vec3& particle : particles) {
            particle = particle_move(params, kind, particle);
        }
    }
    const float half = (kind.box_size * 0.5F) + 1.0e-3F;
    CHECK(std::ranges::all_of(particles, [&](const core::Vec3& particle) {
        const core::Vec3 offset = glm::abs(particle - camera);
        return std::max({offset.x, offset.y, offset.z}) <= half;
    }));
    // 256 in each cell: a tenth more or less is one and a half deviations of chance.
    const std::array<float, 64> cells = spread(particles, camera, kind.box_size);
    CHECK(*std::ranges::min_element(cells) > 0.75F);
    CHECK(*std::ranges::max_element(cells) < 1.25F);
}

TEST_CASE("the particles drift with the wind and its gusts, a limited step at a time",
          "[scene_renderer][particles]") {
    const auto drift = [](const ParticleInput& input, double time) {
        return glm::make_vec3(params_of(input, {}, time, 0.01).drift);
    };
    ParticleInput steady = kWindy;
    steady.wind_gustiness = 0.0F;
    const core::Vec3 wind = steady.wind_velocity * kParticleWindShare;
    CHECK(glm::length(drift(steady, 5.0) - wind) < 1.0e-5F);
    float weakest = 10.0F;
    float strongest = 0.0F;
    for (int i = 0; i < 64; ++i) { // one gust, 8 s
        const float strength = glm::length(drift(kWindy, 0.125 * i)) / glm::length(wind);
        weakest = std::min(weakest, strength);
        strongest = std::max(strongest, strength);
    }
    CHECK(weakest == Approx(1.0F).margin(0.01F));
    CHECK(strongest == Approx(1.5F).margin(0.01F));

    // A particle goes where the drift takes it, but for its own movement.
    const ParticleParams params = params_of(steady, {}, 5.0, 0.05);
    const ParticleKind& dust = params.kinds[gpu_layouts::kParticleDust];
    const core::Vec3 moved = particle_move(params, dust, {1.0F, 1.0F, 1.0F}) - core::Vec3{1.0F};
    CHECK(glm::length(moved - (wind * 0.05F)) < 0.05F * ((2.5F * dust.turbulence) + 0.05F));

    // A pause, a clock that goes back and one that is not a number.
    CHECK(params_of(kWindy, {}, 5.0, 60.0).time_step == Approx(kMaxParticleStep));
    CHECK(params_of(kWindy, {}, 5.0, -1.0).time_step == 0.0F);
    CHECK(params_of(kWindy, {}, 5.0, std::numeric_limits<double>::quiet_NaN()).time_step == 0.0F);
    ParticleInput broken = kWindy;
    broken.wind_velocity.x = std::numeric_limits<float>::infinity();
    CHECK(drift(broken, 5.0) == core::Vec3{0.0F});
}

TEST_CASE("a drop streaks along its way and leans with the wind", "[scene_renderer][particles]") {
    ParticleInput input{.rain = 1.0F, .wind_velocity = {10.0F, 0.0F, 0.0F}};
    const ParticleParams windy = params_of(input, {}, 5.0, 0.01);
    const ParticleKind& rain = windy.kinds[gpu_layouts::kParticleRain];
    CHECK(rain.streak[0] == Approx(6.0F * kParticleShutterSeconds));
    CHECK(rain.streak[1] == Approx(-8.0F * kParticleShutterSeconds));
    // It goes where its streak points, but for the turbulence.
    const core::Vec3 way = particle_step(windy, rain, core::Vec3{1.0F}) - core::Vec3{1.0F};
    CHECK(glm::length(way - (glm::make_vec3(rain.streak) * (0.01F / kParticleShutterSeconds))) <
          0.01F * 2.5F * rain.turbulence);
    input.wind_velocity = {};
    const ParticleParams still = params_of(input, {}, 5.0, 0.01);
    CHECK(still.kinds[gpu_layouts::kParticleRain].streak[0] == 0.0F);
    // Specks have none.
    CHECK(glm::make_vec3(windy.kinds[gpu_layouts::kParticleDust].streak) == core::Vec3{0.0F});
}

TEST_CASE("a drop lands where it meets the surface", "[scene_renderer][particles]") {
    const core::Vec3 from{0.0F, 1.1F, 0.0F};
    const core::Vec3 to{0.1F, 0.9F, 0.0F};
    CHECK(particle_landing(from, to, 0.05F, -0.15F) == Approx(0.25F));
    CHECK_FALSE(particle_landing(from, to, 0.5F, 0.3F).has_value());   // still falls
    CHECK_FALSE(particle_landing(from, to, -0.1F, -0.3F).has_value()); // landed before
    CHECK_FALSE(particle_landing(from, to, 1.1F, -3.0F).has_value());  // blown in under a roof
    CHECK_FALSE(particle_landing(from, from, 0.0F, 0.0F).has_value()); // a pause
}

TEST_CASE("an amount fills its part of the slots", "[scene_renderer][particles]") {
    CHECK(particles_in_use(0.0F, 1000) == 0.0F);
    CHECK(particles_in_use(0.25F, 1000) == 250.0F);
    CHECK(particles_in_use(2.0F, 1000) == 1000.0F);
    CHECK(particles_in_use(-1.0F, 1000) == 0.0F);
    CHECK(particles_in_use(std::numeric_limits<float>::quiet_NaN(), 1000) == 0.0F);
}

TEST_CASE("the particles' record holds the camera's view", "[scene_renderer][particles]") {
    const core::Camera camera = camera_at({4.0F, 2.0F, 1.0F});
    const ParticleParams params =
        make_particle_params(kWindy, {}, camera, 200, 100, 50.0F, 5.0, 0.01);
    core::Mat4 view_projection;
    std::memcpy(glm::value_ptr(view_projection), params.view_projection, sizeof(view_projection));
    // One pixel up and right of the centre, 3 m ahead.
    const core::Vec3 place =
        camera.position + (3.0F * glm::make_vec3(params.camera_forward)) +
        (3.0F * params.pixel_size *
         (glm::make_vec3(params.camera_right) + glm::make_vec3(params.camera_up)));
    const glm::vec4 clip = view_projection * glm::vec4(place, 1.0F);
    CHECK(clip.x / clip.w * 100.0F == Approx(1.0F).margin(1.0e-3F));
    CHECK(clip.y / clip.w * 50.0F == Approx(-1.0F).margin(1.0e-3F)); // y points down
    CHECK(params.depth_scale / ((clip.z / clip.w) + params.depth_offset) ==
          Approx(3.0F).epsilon(1.0e-3F));
}

TEST_CASE("a frame with particles moves them, draws them and hands them to the post pass",
          "[scene_renderer][particles]") {
    Fixture f;
    SceneRenderer renderer(f.device, Fixture::desc());
    const Frame& frame = f.run(renderer);
    CHECK(particle_passes(frame) == kBothPasses);
    CHECK(post_draws_particles(frame));
    CHECK(renderer.frame_stats().particles == 8192 + 512);
    CHECK(drawn_particles(frame) == std::vector<std::uint32_t>{8192, 512});

    // They are kept: the next frame creates and uploads no slots.
    const std::size_t buffers = f.device.buffers_created();
    f.run(renderer);
    CHECK(f.device.buffers_created() == buffers);

    // Another quality has its own slots.
    REQUIRE_FALSE(renderer.set_quality(quality_profile(QualityLevel::Low)).has_value());
    CHECK(drawn_particles(f.run(renderer)) == std::vector<std::uint32_t>{2048, 128});
}

TEST_CASE("rain has the map from above, dust does without", "[scene_renderer][particles]") {
    Fixture f;
    f.particles = {.rain = 0.25F};
    SceneRenderer renderer(f.device, Fixture::desc());
    CHECK(drawn_particles(f.run(renderer)) == std::vector<std::uint32_t>{8192});
    CHECK(renderer.frame_stats().cover_active);
    // Another amount changes the drops in use and creates none.
    const std::size_t buffers = f.device.buffers_created();
    f.particles.rain = 0.5F;
    CHECK(drawn_particles(f.run(renderer)) == std::vector<std::uint32_t>{16384});
    CHECK(f.device.buffers_created() == buffers);
}

TEST_CASE("snow swirls down with the wind and has the map from above",
          "[scene_renderer][particles]") {
    const ParticleInput input{.snow = 1.0F, .wind_velocity = {5.0F, 0.0F, 0.0F}};
    const ParticleParams params = params_of(input, {}, 5.0, 0.01);
    const ParticleKind& snow = params.kinds[gpu_layouts::kParticleSnow];
    const ParticleKind& rain = params.kinds[gpu_layouts::kParticleRain];
    CHECK(glm::make_vec3(snow.streak) == core::Vec3{0.0F});
    CHECK(snow.splash_radius == 0.0F);
    CHECK(snow.falls == rain.falls);
    CHECK(params.kinds[gpu_layouts::kParticleDust].falls == 0);
    core::Vec3 mean{0.0F};
    float rising = 0.0F;
    constexpr std::uint32_t kFlakes = 4096;
    for (std::uint32_t slot = 0; slot < kFlakes; ++slot) {
        const core::Vec3 start = particle_start(snow, slot);
        const core::Vec3 velocity = (particle_step(params, snow, start) - start) / 0.01F;
        mean += velocity / static_cast<float>(kFlakes);
        rising += velocity.y > 0.0F ? 1.0F / static_cast<float>(kFlakes) : 0.0F;
    }
    // On the whole they go with the wind and down, far slower than rain; a few are carried up.
    CHECK(mean.x == Approx(params.drift[0]).margin(0.05F));
    CHECK(mean.y == Approx(-snow.fall_speed).margin(0.05F));
    CHECK(snow.fall_speed < 0.25F * rain.fall_speed);
    CHECK(rising > 0.0F);
    CHECK(rising < 0.25F);

    Fixture f;
    f.particles = {.snow = 0.5F};
    SceneRenderer renderer(f.device, Fixture::desc());
    CHECK(drawn_particles(f.run(renderer)) == std::vector<std::uint32_t>{32768});
    CHECK(renderer.frame_stats().cover_active);
    // Weather on its way from rain to snow has both.
    f.particles = {.rain = 0.25F, .snow = 0.25F};
    CHECK(drawn_particles(f.run(renderer)) == std::vector<std::uint32_t>{8192, 16384});
}

TEST_CASE("a frame without particles records and creates nothing for them",
          "[scene_renderer][particles]") {
    Fixture f;
    bool atmosphere = true;
    ViewDesc view;
    SECTION("no amount") {
        f.particles.dust = 0.0F;
        f.particles.pollen = 0.0F;
    }
    SECTION("no input") {
        f.input.particles = nullptr;
    }
    SECTION("a preview renderer") {
        atmosphere = false;
    }
    SECTION("a view without prepasses") {
        view.prepasses = false;
    }
    SECTION("the heatmap") {
        f.input.debug_heatmap = true;
    }
    SceneRenderer renderer(f.device, Fixture::desc(atmosphere));
    const Frame& frame = f.run(renderer, view);
    CHECK(particle_passes(frame).empty());
    CHECK_FALSE(post_draws_particles(frame));
    CHECK(drawn_particles(frame).empty());
}

TEST_CASE("slots that the device refuses leave their kind out and are reported once",
          "[scene_renderer][particles]") {
    Fixture f;
    SceneRenderer renderer(f.device, Fixture::desc());
    const ParticleInput* const wanted = std::exchange(f.input.particles, nullptr);
    f.run(renderer);
    f.input.particles = wanted;
    const test::LogCapture log("SceneRenderer");
    f.device.fail_creation_at(f.device.buffers_created() + 1);
    CHECK(drawn_particles(f.run(renderer)) == std::vector<std::uint32_t>{512});
    CHECK(drawn_particles(f.run(renderer)) == std::vector<std::uint32_t>{512});
    CHECK(renderer.frame_stats().particles == 512);
    CHECK(log.count("particles could not be created") == 1);
}
