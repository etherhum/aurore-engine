// 0035:T001a, T002, T002a and T002b (ADR-0033 sections 1, 3, 4 and 5): the scene renderer's
// atmosphere on the stricter test device: what the frame block holds, when the transmittance
// and multiple-scattering passes are recorded, the per-frame sky view and aerial-perspective
// volume, the sun's coupling to the sky, the sky background, the sky's environment, and that a
// scene without a sky records none.
#include <aurore/lighting/atmosphere.hpp>
#include <aurore/rhi/command_list.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <glm/geometric.hpp>
#include <vector>

#include "../engine/scene_renderer/src/features/sky_environment_feature.hpp"
#include "frame_block.hpp"
#include "view_graph.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;

namespace {

using State = rhi::ResourceState;

SceneRendererDesc atmosphere_desc(bool atmosphere = true) {
    SceneRendererDesc desc;
    desc.color_format = rhi::Format::R8G8B8A8_SRGB;
    desc.light_culling = false; // only the atmosphere passes dispatch
    desc.atmosphere = atmosphere;
    return desc;
}

FrameInput sky_frame(const lighting::AtmosphereSettings* settings) {
    FrameInput input;
    input.camera.aspect = 1.0F;
    input.render_width = 64;
    input.render_height = 64;
    input.atmosphere = settings;
    return input;
}

// begin_frame then the frame's passes before the scene.
const auto& run_frame(test::CountingDevice& device, SceneRenderer& renderer,
                      const FrameInput& input) {
    renderer.begin_frame(input);
    REQUIRE(device.render_frame(
        [&](rhi::CommandList& cmd) { test::ViewGraph(device).record_prepasses(renderer, cmd); }));
    return device.last_frame();
}

} // namespace

TEST_CASE("a frame without a sky reads black lookups and records no atmosphere pass",
          "[scene_renderer][atmosphere]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, atmosphere_desc());

    const auto& frame = run_frame(device, renderer, sky_frame(nullptr));
    CHECK(frame.group_binds.empty());
    CHECK(frame.dispatches == 0);
    CHECK(frame.barrier_batches.empty());
    CHECK_FALSE(test::FrameBlock(device, renderer).image("atmosphere_transmittance").valid());
    CHECK_FALSE(test::FrameBlock(device, renderer).image("atmosphere_multi_scattering").valid());
    CHECK(test::FrameBlock(device, renderer).atmosphere().flags == 0);
    CHECK_FALSE(renderer.frame_stats().atmosphere_active);
    CHECK_FALSE(renderer.frame_stats().atmosphere_rebuild);

    // Invalid settings count as no sky.
    const lighting::AtmosphereSettings invalid{.aerosol_density = -1.0F};
    const auto& invalid_frame = run_frame(device, renderer, sky_frame(&invalid));
    CHECK(invalid_frame.dispatches == 0);
    CHECK_FALSE(renderer.frame_stats().atmosphere_active);
    CHECK(test::FrameBlock(device, renderer).atmosphere().flags == 0);
}

TEST_CASE("the first frame with a sky builds the lookups, the sky view and the aerial perspective",
          "[scene_renderer][atmosphere]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, atmosphere_desc());
    const lighting::AtmosphereSettings settings{};

    const auto& frame = run_frame(device, renderer, sky_frame(&settings));
    CHECK(renderer.frame_stats().atmosphere_active);
    CHECK(renderer.frame_stats().atmosphere_rebuild);

    // The record is the Earth defaults and the block names the lookups. The aerial-perspective
    // volume was not written when the frame began: the block names the black one and the record
    // does not ask the post pass to apply it.
    const lighting::AtmosphereParams record = test::FrameBlock(device, renderer).atmosphere();
    CHECK(lighting::same_atmosphere_medium(record, lighting::make_atmosphere_params(settings)));
    CHECK(record.flags == lighting::kAtmosphereFlagHasAtmosphere);
    const test::FrameBlock block(device, renderer);
    const struct {
        rhi::ImageHandle transmittance;
        rhi::ImageHandle multi_scattering;
        rhi::ImageHandle sky_view;
    } bound{block.image("atmosphere_transmittance"), block.image("atmosphere_multi_scattering"),
            block.image("atmosphere_sky_view")};
    REQUIRE(bound.transmittance.valid());
    REQUIRE(bound.multi_scattering.valid());
    REQUIRE(bound.sky_view.valid());
    CHECK_FALSE(block.image("atmosphere_aerial_perspective").valid());
    CHECK_FALSE(renderer.frame_stats().aerial_perspective_active);

    // Four in-frame dispatches: the transmittance, the multiple scattering sampling it, then the
    // sky view and the aerial-perspective volume, which read both lookups. Each reads the frame's
    // own record.
    CHECK(frame.dispatches == 4);
    REQUIRE(frame.group_binds.size() == 4);
    CHECK(frame.group_binds[0].storage("destination") == bound.transmittance);
    CHECK(frame.group_binds[1].sampled("transmittance") == bound.transmittance);
    CHECK(frame.group_binds[1].storage("destination") == bound.multi_scattering);
    CHECK_FALSE(frame.group_binds[0].pipeline == frame.group_binds[1].pipeline);
    CHECK(frame.group_binds[2].storage("destination") == bound.sky_view);
    CHECK(frame.group_binds[2].sampled("transmittance") == bound.transmittance);
    CHECK(frame.group_binds[2].sampled("multi_scattering") == bound.multi_scattering);
    CHECK_FALSE(frame.group_binds[2].pipeline == frame.group_binds[1].pipeline);
    const rhi::ImageHandle volume = frame.group_binds[3].storage("destination");
    REQUIRE(volume.valid());
    CHECK(frame.group_binds[3].sampled("transmittance") == bound.transmittance);
    CHECK(frame.group_binds[3].sampled("multi_scattering") == bound.multi_scattering);
    for (const test::GroupBind& bind : frame.group_binds) {
        CHECK(bind.range("atmosphere").buffer == block.values().buffer("atmosphere"));
        CHECK(bind.range("atmosphere").offset == block.values().range("atmosphere").offset);
    }
    CHECK_FALSE(frame.group_binds[3].pipeline == frame.group_binds[2].pipeline);

    // The graph takes each lookup from undefined through the write to the compute read state, where
    // the later passes sample it, and leaves all four images in the fragment read state.
    using Changes = test::CountingDevice::FrameCommandList::StateChanges;
    const Changes lookup{{State::Undefined, State::ComputeWrite},
                         {State::ComputeWrite, State::ComputeShaderReadOnly},
                         {State::ComputeShaderReadOnly, State::ShaderReadOnly}};
    CHECK(frame.state_changes(bound.transmittance) == lookup);
    CHECK(frame.state_changes(bound.multi_scattering) == lookup);
    const Changes written{{State::Undefined, State::ComputeWrite},
                          {State::ComputeWrite, State::ShaderReadOnly}};
    CHECK(frame.state_changes(bound.sky_view) == written);
    CHECK(frame.state_changes(volume) == written);
    CHECK(frame.transitions.empty()); // no pass places its own
}

TEST_CASE("the lookups are rebuilt only when the medium changes", "[scene_renderer][atmosphere]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, atmosphere_desc());
    lighting::AtmosphereSettings settings{};

    (void)run_frame(device, renderer, sky_frame(&settings));
    (void)run_frame(device, renderer, sky_frame(&settings)); // builds the sky's environment
    const rhi::ImageHandle transmittance =
        test::FrameBlock(device, renderer).image("atmosphere_transmittance");

    SECTION("unchanged settings record only the per-frame sky view and aerial perspective") {
        const auto& frame = run_frame(device, renderer, sky_frame(&settings));
        CHECK(frame.dispatches == 2);
        REQUIRE(frame.group_binds.size() == 2);
        CHECK(frame.group_binds[0].storage("destination") ==
              test::FrameBlock(device, renderer).image("atmosphere_sky_view"));
        // The volume written by the first frame is now bound and applied.
        const rhi::ImageHandle volume =
            test::FrameBlock(device, renderer).image("atmosphere_aerial_perspective");
        REQUIRE(volume.valid());
        CHECK(frame.group_binds[1].storage("destination") == volume);
        CHECK(renderer.frame_stats().aerial_perspective_active);
        CHECK(
            test::FrameBlock(device, renderer).atmosphere().flags ==
            (lighting::kAtmosphereFlagHasAtmosphere | lighting::kAtmosphereFlagAerialPerspective));
        // Both are rewritten from their read state.
        const rhi::ImageHandle sky_view =
            test::FrameBlock(device, renderer).image("atmosphere_sky_view");
        for (const rhi::ImageHandle image : {sky_view, volume}) {
            CHECK(frame.state_changes(image).front() ==
                  std::pair{State::ShaderReadOnly, State::ComputeWrite});
        }
        CHECK(renderer.frame_stats().atmosphere_active);
        CHECK_FALSE(renderer.frame_stats().atmosphere_rebuild);
        CHECK(test::FrameBlock(device, renderer).image("atmosphere_transmittance") ==
              transmittance);
    }
    SECTION("a changed medium rebuilds from the read state into the same images") {
        settings.ground_albedo = {0.3F, 0.3F, 0.3F};
        const auto& frame = run_frame(device, renderer, sky_frame(&settings));
        CHECK(renderer.frame_stats().atmosphere_rebuild);
        CHECK(frame.dispatches == 4);
        CHECK(frame.state_changes(transmittance).front() ==
              std::pair{State::ShaderReadOnly, State::ComputeWrite});
        CHECK(test::FrameBlock(device, renderer).image("atmosphere_transmittance") ==
              transmittance);
        CHECK(test::FrameBlock(device, renderer).atmosphere().ground_albedo[0] == 0.3F);
    }
    SECTION("a frame that is never recorded keeps the rebuild for the next one") {
        settings.aerosol_density = 3.0F;
        renderer.begin_frame(sky_frame(&settings)); // no render_frame (a minimized window)
        const auto& frame = run_frame(device, renderer, sky_frame(&settings));
        CHECK(frame.dispatches == 4);
    }
    SECTION("removing the sky blackens the lookups and keeps the lookups for its return") {
        const auto& off = run_frame(device, renderer, sky_frame(nullptr));
        CHECK(off.dispatches == 0);
        CHECK_FALSE(test::FrameBlock(device, renderer).image("atmosphere_transmittance").valid());
        CHECK(test::FrameBlock(device, renderer).atmosphere().flags == 0);
        CHECK_FALSE(
            test::FrameBlock(device, renderer).image("atmosphere_aerial_perspective").valid());
        CHECK_FALSE(renderer.frame_stats().aerial_perspective_active);
        const auto& back = run_frame(device, renderer, sky_frame(&settings));
        CHECK(back.dispatches == 2); // the sky view and the aerial perspective only
        CHECK(test::FrameBlock(device, renderer).image("atmosphere_transmittance") ==
              transmittance);
        CHECK(renderer.frame_stats().aerial_perspective_active);
    }
}

TEST_CASE("a preview frame and a renderer without the atmosphere have no sky",
          "[scene_renderer][atmosphere]") {
    test::CountingDevice device;
    device.enable_frames(true);
    const lighting::AtmosphereSettings settings{};

    SECTION("a frame without an environment ignores the sky") {
        SceneRenderer renderer(device, atmosphere_desc());
        FrameInput input = sky_frame(&settings);
        input.upload_environment = false;
        const auto& frame = run_frame(device, renderer, input);
        CHECK(frame.dispatches == 0);
        CHECK(test::FrameBlock(device, renderer).atmosphere().flags == 0);
        CHECK_FALSE(renderer.frame_stats().atmosphere_active);
    }
    SECTION("a renderer created without the atmosphere pipelines treats a sky as none") {
        SceneRenderer renderer(device, atmosphere_desc(false));
        const auto& frame = run_frame(device, renderer, sky_frame(&settings));
        CHECK(frame.dispatches == 0);
        CHECK_FALSE(test::FrameBlock(device, renderer).image("atmosphere_transmittance").valid());
        CHECK(test::FrameBlock(device, renderer).atmosphere().flags == 0);
    }
}

TEST_CASE("destroying the renderer releases everything it created",
          "[scene_renderer][atmosphere]") {
    test::CountingDevice device;
    device.enable_frames(true);
    const lighting::AtmosphereSettings settings{};
    {
        SceneRenderer renderer(device, atmosphere_desc());
        (void)run_frame(device, renderer, sky_frame(&settings));
        REQUIRE(test::FrameBlock(device, renderer).image("atmosphere_transmittance").valid());
    }
    CHECK(device.live_sampled_images() == 0);
    CHECK(device.live_images() == 0);
    CHECK(device.live_buffers() == 0);
    CHECK(device.invalid_destroys() == 0);
}

TEST_CASE("a refused multiple-scattering bind leaves the lookups to be rebuilt by the next frame",
          "[scene_renderer][atmosphere]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, atmosphere_desc());
    lighting::AtmosphereSettings settings{};
    (void)run_frame(device, renderer, sky_frame(&settings));
    (void)run_frame(device, renderer, sky_frame(&settings)); // builds the sky's environment

    // The transmittance bind passes and the multiple-scattering one is refused.
    settings.ground_albedo = {0.5F, 0.5F, 0.5F};
    renderer.begin_frame(sky_frame(&settings));
    device.fail_group_bind_at(2);
    REQUIRE(device.render_frame(
        [&](rhi::CommandList& cmd) { test::ViewGraph(device).record_prepasses(renderer, cmd); }));
    // The transmittance only: without both lookups the sky view and the aerial perspective are
    // skipped and keep the previous images.
    CHECK(device.last_frame().dispatches == 1);
    // Both lookups end in the read state.
    const test::FrameBlock block(device, renderer);
    for (const char* lookup : {"atmosphere_transmittance", "atmosphere_multi_scattering"}) {
        CHECK(device.last_frame().state_changes(block.image(lookup)).back().second ==
              State::ShaderReadOnly);
    }

    // The same settings again: the stale multiple-scattering lookup is rebuilt.
    const auto& retry = run_frame(device, renderer, sky_frame(&settings));
    CHECK(retry.dispatches == 4);
    CHECK(retry.group_binds.size() == 4);
    CHECK(retry.state_changes(block.image("atmosphere_multi_scattering")).front().first ==
          State::ShaderReadOnly);
}

namespace {

lighting::LightData directional(glm::vec3 direction, glm::vec3 color, float intensity) {
    lighting::LightData light;
    light.type = static_cast<std::uint32_t>(lighting::LightType::Directional);
    const glm::vec3 unit = glm::normalize(direction);
    light.position_or_direction[0] = unit.x;
    light.position_or_direction[1] = unit.y;
    light.position_or_direction[2] = unit.z;
    light.color[0] = color.x;
    light.color[1] = color.y;
    light.color[2] = color.z;
    light.intensity = intensity;
    return light;
}

glm::vec3 vec(const float (&v)[3]) {
    return {v[0], v[1], v[2]};
}

} // namespace

TEST_CASE("the sun light reaching the scene is attenuated by the sky toward the sun",
          "[scene_renderer][atmosphere][sky_view]") {
    lighting::AtmosphereParams params = lighting::make_atmosphere_params({});
    const core::Vec3 camera{4.0F, 1500.0F, -3.0F}; // 1.5 km up

    SECTION("a sun above the horizon is dimmed and reddened, the record holds it unattenuated") {
        const glm::vec3 travel{0.3F, -0.5F, 0.2F};
        const glm::vec3 color{1.0F, 0.9F, 0.8F};
        const lighting::LightData sun = directional(travel, color, 50000.0F);
        LightSet set = prepare_lights(std::span(&sun, 1));
        const glm::vec3 transmittance = couple_sun_to_atmosphere(set, params, camera);

        const glm::vec3 to_sun = -glm::normalize(travel);
        const glm::vec3 expected_camera = lighting::atmosphere_camera_position(params, camera);
        CHECK(vec(params.camera_position) == expected_camera);
        CHECK(glm::length(vec(params.sun_direction) - to_sun) < 1e-6F);
        CHECK(vec(params.sun_illuminance) == color * 50000.0F);
        CHECK(transmittance == lighting::sun_transmittance_at(params, expected_camera, to_sun));
        CHECK(transmittance.x > transmittance.z);
        CHECK(transmittance.z > 0.0F);
        CHECK(transmittance.x < 1.0F);
        // Only the colour changes: the shader multiplies colour by intensity.
        CHECK(vec(set.lights[0].color) == color * transmittance);
        CHECK(set.lights[0].intensity == 50000.0F);
        CHECK(glm::length(vec(set.lights[0].position_or_direction) - glm::normalize(travel)) <
              1e-6F);
    }
    SECTION("a sun below the horizon casts no direct light") {
        const lighting::LightData sun = directional({1.0F, 0.3F, 0.0F}, glm::vec3(1.0F), 1000.0F);
        LightSet set = prepare_lights(std::span(&sun, 1));
        CHECK(couple_sun_to_atmosphere(set, params, camera) == glm::vec3(0.0F));
        CHECK(vec(set.lights[0].color) == glm::vec3(0.0F));
        CHECK(vec(params.sun_illuminance) == glm::vec3(1000.0F));
    }
    SECTION("without a sun the record's sun points up with no illuminance") {
        LightSet set = prepare_lights({});
        const lighting::LightData before = set.lights[0];
        CHECK(couple_sun_to_atmosphere(set, params, camera) == glm::vec3(0.0F));
        CHECK(vec(params.sun_direction) == glm::vec3(0.0F, 1.0F, 0.0F));
        CHECK(vec(params.sun_illuminance) == glm::vec3(0.0F));
        CHECK(vec(set.lights[0].color) == vec(before.color));
    }
    SECTION("a zero-length sun direction is treated as no sun") {
        lighting::LightData sun = directional({0.0F, -1.0F, 0.0F}, glm::vec3(1.0F), 1000.0F);
        sun.position_or_direction[1] = 0.0F;
        LightSet set = prepare_lights(std::span(&sun, 1));
        CHECK(couple_sun_to_atmosphere(set, params, camera) == glm::vec3(0.0F));
        CHECK(vec(set.lights[0].color) == glm::vec3(1.0F));
        CHECK(vec(params.sun_illuminance) == glm::vec3(0.0F));
    }
}

TEST_CASE("a frame with a sky uploads the frame's sun and camera and attenuates the uploaded sun",
          "[scene_renderer][atmosphere][sky_view]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, atmosphere_desc());
    const lighting::AtmosphereSettings settings{};
    const glm::vec3 travel{0.0F, -0.6F, -0.8F};
    const lighting::LightData sun = directional(travel, glm::vec3(1.0F), 100000.0F);

    FrameInput input = sky_frame(&settings);
    input.camera.position = {0.0F, 2.0F, 5.0F};
    input.lights = std::span(&sun, 1);
    (void)run_frame(device, renderer, input);

    const lighting::AtmosphereParams record = test::FrameBlock(device, renderer).atmosphere();
    const glm::vec3 camera = lighting::atmosphere_camera_position(record, {0.0F, 2.0F, 5.0F});
    CHECK(vec(record.camera_position) == camera);
    CHECK(glm::length(vec(record.sun_direction) - glm::normalize(-travel)) < 1e-6F);
    CHECK(vec(record.sun_illuminance) == glm::vec3(100000.0F));
    const glm::vec3 transmittance = renderer.frame_stats().sun_transmittance;
    CHECK(transmittance == lighting::sun_transmittance_at(record, camera, glm::normalize(-travel)));
    CHECK(transmittance.x > 0.0F);
    CHECK(transmittance.x < 1.0F);

    // Without a sky nothing is attenuated and the record is zeroed.
    input.atmosphere = nullptr;
    (void)run_frame(device, renderer, input);
    CHECK(renderer.frame_stats().sun_transmittance == glm::vec3(0.0F));
    CHECK(vec(test::FrameBlock(device, renderer).atmosphere().sun_illuminance) == glm::vec3(0.0F));
}

namespace {

// The sky environment's build passes of a frame, in order.
std::vector<std::string> sky_build_passes(const test::CountingDevice::FrameCommandList& frame) {
    std::vector<std::string> names;
    for (const rhi::GpuPassTiming& timing : frame.timings) {
        if (timing.name == "Environment BRDF" || timing.name == "Sky diffuse" ||
            timing.name.starts_with("Sky cube") || timing.name.starts_with("Sky specular")) {
            names.push_back(timing.name);
        }
    }
    return names;
}

} // namespace

TEST_CASE("the sky lights the scene from the frame after its first sky view and rebuilds on change",
          "[scene_renderer][atmosphere][sky_environment]") {
    test::CountingDevice device;
    device.enable_frames(true);
    {
        SceneRenderer renderer(device, atmosphere_desc());
        const lighting::AtmosphereSettings settings{};
        lighting::LightData sun = directional({0.0F, -0.6F, -0.8F}, glm::vec3(1.0F), 100000.0F);
        FrameInput input = sky_frame(&settings);
        input.lights = std::span(&sun, 1);

        using Passes = std::vector<std::string>;
        const auto build_passes = [&] {
            return sky_build_passes(run_frame(device, renderer, input));
        };

        // Frame 1 writes the first sky view: nothing to build from yet, and no light of the sky,
        // which is an environment that is black.
        CHECK(build_passes().empty());
        CHECK_FALSE(renderer.frame_stats().sky_environment_rebuilt);
        CHECK_FALSE(renderer.frame_stats().sky_environment_active);
        CHECK((test::FrameBlock(device, renderer).environment().flags &
               lighting::kEnvironmentFlagHasEnvironment) != 0);
        CHECK_FALSE(test::FrameBlock(device, renderer).sky_diffuse().valid());

        // Frame 2 builds the whole environment from it, before it lights with it; the diffuse comes
        // from the GPU.
        CHECK(build_passes() ==
              Passes{"Environment BRDF", "Sky cube", "Sky cube mip 1", "Sky cube mip 2",
                     "Sky cube mip 3", "Sky cube mip 4", "Sky cube mip 5", "Sky cube mip 6",
                     "Sky cube mip 7", "Sky diffuse", "Sky specular 0", "Sky specular 1",
                     "Sky specular 2", "Sky specular 3", "Sky specular 4", "Sky specular 5"});
        CHECK(renderer.frame_stats().sky_environment_rebuilt);
        CHECK(renderer.frame_stats().sky_environment_active);
        CHECK(renderer.frame_stats().environment_active);
        const rhi::ImageHandle specular =
            test::FrameBlock(device, renderer).image("environment_specular");
        CHECK(specular.valid());
        CHECK(test::FrameBlock(device, renderer).image("environment_brdf").valid());
        const rhi::BufferHandle diffuse = test::FrameBlock(device, renderer).sky_diffuse();
        REQUIRE(diffuse.valid());
        const lighting::EnvironmentParams lit = test::FrameBlock(device, renderer).environment();
        CHECK((lit.flags & lighting::kEnvironmentFlagHasEnvironment) != 0);
        CHECK(lit.intensity == 1.0F); // the cube holds absolute radiance
        CHECK(lit.yaw_cos == 1.0F);
        CHECK(lit.mip_count == 6.0F);
        CHECK(lit.diffuse_sh[0][0] == 0.0F);
        // Every level ends where the scene samples it.
        const auto cube = device.last_frame().state_changes(specular);
        REQUIRE_FALSE(cube.empty());
        CHECK(cube.back().second == rhi::ResourceState::ShaderReadOnly);

        // Unchanged sun and settings, or a moved camera: no rebuild.
        CHECK(build_passes().empty());
        CHECK_FALSE(renderer.frame_stats().sky_environment_rebuilt);
        input.camera.position = {3.0F, 40.0F, -7.0F};
        CHECK(build_passes().empty());
        CHECK(build_passes().empty());

        // A new sun direction: the frame that sees it writes the sky view, the next ones rebuild a
        // step each while the old environment lights them.
        sun = directional({0.6F, -0.2F, 0.0F}, glm::vec3(1.0F), 100000.0F);
        CHECK(build_passes().empty());
        const std::vector<Passes> steps = {
            {"Sky cube", "Sky cube mip 1", "Sky cube mip 2", "Sky cube mip 3", "Sky cube mip 4",
             "Sky cube mip 5", "Sky cube mip 6", "Sky cube mip 7", "Sky diffuse", "Sky specular 0"},
            {"Sky specular 1 faces 0"},
            {"Sky specular 1 faces 2"},
            {"Sky specular 1 faces 4"},
            {"Sky specular 2", "Sky specular 3", "Sky specular 4", "Sky specular 5"}};
        REQUIRE(steps.size() == kSkyEnvironmentSteps);
        for (const Passes& step : steps) {
            CHECK(build_passes() == step);
            CHECK_FALSE(renderer.frame_stats().sky_environment_rebuilt);
            CHECK(renderer.frame_stats().sky_environment_active);
            CHECK(test::FrameBlock(device, renderer).image("environment_specular") == specular);
            CHECK(test::FrameBlock(device, renderer).sky_diffuse() == diffuse);
        }
        // Then the new one lights, once complete.
        CHECK(build_passes().empty());
        CHECK(renderer.frame_stats().sky_environment_rebuilt);
        const rhi::ImageHandle second =
            test::FrameBlock(device, renderer).image("environment_specular");
        CHECK(second != specular);
        CHECK(test::FrameBlock(device, renderer).sky_diffuse() != diffuse);
        CHECK(build_passes().empty());
        CHECK_FALSE(renderer.frame_stats().sky_environment_rebuilt);

        // Nothing is created any more: the two environments take turns. A sun that moves in every
        // frame starts a rebuild as soon as the last one ends.
        const std::size_t images = device.sampled_images_created();
        std::size_t rebuilt = 0;
        for (int frame = 0; frame < 13; ++frame) {
            sun = directional({0.6F, -0.2F - 0.01F * static_cast<float>(frame), 0.0F},
                              glm::vec3(1.0F), 100000.0F);
            (void)run_frame(device, renderer, input);
            rebuilt += renderer.frame_stats().sky_environment_rebuilt ? 1U : 0U;
        }
        CHECK(rebuilt == 2);
        CHECK(device.sampled_images_created() == images);
        const auto settle = [&] {
            for (std::uint32_t frame = 0; frame < 2 * (kSkyEnvironmentSteps + 1); ++frame) {
                (void)run_frame(device, renderer, input);
            }
        };
        settle();
        CHECK(build_passes().empty());

        // So does a change of the sun's illuminance or of the settings.
        sun.color[0] = 0.5F;
        CHECK(build_passes().empty());
        CHECK(build_passes() == steps[0]);
        settle();
        const lighting::AtmosphereSettings hazy{.aerosol_density = 3.0F};
        input.atmosphere = &hazy;
        CHECK(build_passes().empty());
        CHECK(build_passes() == steps[0]);
        settle();
        CHECK(device.compute_jobs_run() == 0); // the CPU never waits for the GPU

        // Without a sky the image environment (none here) applies again, with the coefficients of
        // its own record.
        input.atmosphere = nullptr;
        (void)run_frame(device, renderer, input);
        CHECK_FALSE(renderer.frame_stats().sky_environment_active);
        CHECK_FALSE(renderer.frame_stats().environment_active);
        CHECK_FALSE(test::FrameBlock(device, renderer).sky_diffuse().valid());

        // The sky back with the same settings: lit at once by the kept environment.
        input.atmosphere = &hazy;
        (void)run_frame(device, renderer, input);
        CHECK(renderer.frame_stats().sky_environment_active);
        CHECK_FALSE(renderer.frame_stats().sky_environment_rebuilt);
        CHECK(test::FrameBlock(device, renderer).sky_diffuse().valid());
    }
    // Destruction releases the buffer and every image.
    CHECK(device.live_buffers() == 0);
    CHECK(device.live_sampled_images() == 0);
    CHECK(device.invalid_destroys() == 0);
}

TEST_CASE("a frame with a sky is never lit by the image environment",
          "[scene_renderer][atmosphere][sky_environment]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, atmosphere_desc());
    // An image environment as the editor supplies it.
    const rhi::ImageHandle cube =
        device.create_sampled_image({.width = 4, .height = 4, .array_layers = 6, .cube = true}, {});
    const rhi::ImageHandle lookup = device.create_sampled_image({.width = 4, .height = 4}, {});
    lighting::EnvironmentMap map(device, cube, lighting::make_environment_params({}, 1));
    const lighting::AtmosphereSettings settings{};
    FrameInput input = sky_frame(&settings);
    input.environment = {.map = &map, .brdf_lookup = lookup, .background = true};

    (void)run_frame(device, renderer, input);
    CHECK_FALSE(renderer.frame_stats().environment_active);
    CHECK(test::FrameBlock(device, renderer).image("environment_specular") != cube);
    (void)run_frame(device, renderer, input);
    CHECK(renderer.frame_stats().sky_environment_active);
    CHECK(test::FrameBlock(device, renderer).image("environment_specular").valid());
    CHECK(test::FrameBlock(device, renderer).image("environment_specular") != cube);

    // Without the sky the image environment lights the frame again.
    input.atmosphere = nullptr;
    (void)run_frame(device, renderer, input);
    CHECK(renderer.frame_stats().environment_active);
    CHECK(test::FrameBlock(device, renderer).image("environment_specular") == cube);
    CHECK_FALSE(renderer.frame_stats().sky_environment_active);
}

TEST_CASE("the sky environment follows the medium and the sun, not the camera",
          "[scene_renderer][atmosphere][sky_environment]") {
    const lighting::AtmosphereParams base =
        lighting::make_atmosphere_params(lighting::AtmosphereSettings{});
    lighting::AtmosphereParams other = base;
    other.camera_position[1] = 6361.0F;
    other.flags |= lighting::kAtmosphereFlagAerialPerspective;
    CHECK(same_sky_lighting(base, other));
    other.sun_direction[0] = 0.5F;
    CHECK_FALSE(same_sky_lighting(base, other));
    other = base;
    other.sun_illuminance[2] = 2.0F;
    CHECK_FALSE(same_sky_lighting(base, other));
    other = lighting::make_atmosphere_params(lighting::AtmosphereSettings{.aerosol_density = 2.0F});
    CHECK_FALSE(same_sky_lighting(base, other));
}

TEST_CASE("a failed sky build is retried only when the sun or the settings change",
          "[scene_renderer][atmosphere][sky_environment]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, atmosphere_desc());
    const lighting::AtmosphereSettings settings{};
    lighting::LightData sun = directional({0.0F, -0.6F, -0.8F}, glm::vec3(1.0F), 100000.0F);
    FrameInput input = sky_frame(&settings);
    input.lights = std::span(&sun, 1);
    (void)run_frame(device, renderer, input); // creates the four atmosphere images
    // The first build creates the BRDF lookup, then the source cube: refuse the first.
    const std::size_t attempts = device.sampled_image_attempts();
    device.fail_sampled_image_at(1); // the build's first image (the BRDF lookup)
    (void)run_frame(device, renderer, input);
    CHECK_FALSE(renderer.frame_stats().sky_environment_rebuilt);
    CHECK_FALSE(renderer.frame_stats().sky_environment_active);
    (void)run_frame(device, renderer, input);
    (void)run_frame(device, renderer, input);
    CHECK(device.sampled_image_attempts() == attempts + 1); // not retried with the same sun
    CHECK_FALSE(renderer.frame_stats().sky_environment_active);
    sun = directional({0.3F, -0.5F, -0.8F}, glm::vec3(1.0F), 100000.0F);
    (void)run_frame(device, renderer, input);
    (void)run_frame(device, renderer, input);
    CHECK(renderer.frame_stats().sky_environment_rebuilt);
    CHECK(renderer.frame_stats().sky_environment_active);
}

TEST_CASE("a failed or interrupted rebuild keeps the environment that lights the scene",
          "[scene_renderer][atmosphere][sky_environment]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, atmosphere_desc());
    const lighting::AtmosphereSettings settings{};
    lighting::LightData sun = directional({0.0F, -0.6F, -0.8F}, glm::vec3(1.0F), 100000.0F);
    FrameInput input = sky_frame(&settings);
    input.lights = std::span(&sun, 1);
    const auto run = [&](std::uint32_t frames) {
        for (std::uint32_t frame = 0; frame < frames; ++frame) {
            (void)run_frame(device, renderer, input);
        }
    };
    run(2);
    const rhi::ImageHandle first = test::FrameBlock(device, renderer).image("environment_specular");
    const auto lit_by_first = [&] {
        return renderer.frame_stats().sky_environment_active &&
               test::FrameBlock(device, renderer).image("environment_specular") == first;
    };

    sun = directional({0.6F, -0.2F, 0.0F}, glm::vec3(1.0F), 100000.0F);
    SECTION("the second environment is refused") {
        run(1);
        device.fail_sampled_image_at(1);
        run(kSkyEnvironmentSteps + 3);
        CHECK(lit_by_first());
        sun = directional({0.0F, -1.0F, 0.1F}, glm::vec3(1.0F), 100000.0F);
        run(kSkyEnvironmentSteps + 2);
        CHECK(renderer.frame_stats().sky_environment_rebuilt);
    }
    SECTION("a quality switch during the rebuild starts it again") {
        run(3);
        QualityProfile low = quality_profile(QualityLevel::Low);
        CHECK_FALSE(renderer.set_quality(low).has_value());
        run(kSkyEnvironmentSteps + 1);
        CHECK(lit_by_first());
        run(1);
        CHECK(renderer.frame_stats().sky_environment_rebuilt);
        CHECK_FALSE(lit_by_first());
    }
    SECTION("a frame whose graph never runs skips no step") {
        run(2);
        renderer.begin_frame(input);
        renderer.begin_frame(input);
        CHECK(sky_build_passes(run_frame(device, renderer, input)) ==
              std::vector<std::string>{"Sky specular 1 faces 0"});
    }
    SECTION("a view without prepasses goes on") {
        test::ViewGraph view(device);
        run(1);
        for (std::uint32_t frame = 0; frame < kSkyEnvironmentSteps; ++frame) {
            renderer.begin_frame(input);
            REQUIRE(device.render_frame(
                [&](rhi::CommandList& cmd) { view.record(renderer, cmd, {.prepasses = false}); }));
            CHECK(sky_build_passes(device.last_frame()).size() > 0);
        }
        CHECK(lit_by_first());
        run(1);
        CHECK(renderer.frame_stats().sky_environment_rebuilt);
    }
}

TEST_CASE("a first build whose frame never ran is made by the next one",
          "[scene_renderer][atmosphere][sky_environment]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, atmosphere_desc());
    const lighting::AtmosphereSettings settings{};
    const FrameInput input = sky_frame(&settings);
    (void)run_frame(device, renderer, input);
    renderer.begin_frame(input);
    CHECK(sky_build_passes(run_frame(device, renderer, input)).size() == 16);
    CHECK(renderer.frame_stats().sky_environment_active);
    CHECK(sky_build_passes(run_frame(device, renderer, input)).empty());
    CHECK(renderer.frame_stats().sky_environment_active);
}

TEST_CASE("a sky that returns with another sun is not lit by the old sky's environment",
          "[scene_renderer][atmosphere][sky_environment]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, atmosphere_desc());
    const lighting::AtmosphereSettings settings{};
    lighting::LightData sun = directional({0.0F, -0.6F, -0.8F}, glm::vec3(1.0F), 100000.0F);
    FrameInput input = sky_frame(&settings);
    input.lights = std::span(&sun, 1);
    (void)run_frame(device, renderer, input);
    (void)run_frame(device, renderer, input);
    REQUIRE(renderer.frame_stats().sky_environment_active);

    input.atmosphere = nullptr;
    (void)run_frame(device, renderer, input);
    sun = directional({0.6F, -0.2F, 0.0F}, glm::vec3(1.0F), 100000.0F);
    input.atmosphere = &settings;
    (void)run_frame(device, renderer, input);
    CHECK_FALSE(renderer.frame_stats().sky_environment_active); // dark, not stale
    CHECK_FALSE(renderer.frame_stats().sky_environment_rebuilt);
    CHECK_FALSE(test::FrameBlock(device, renderer).sky_diffuse().valid());
    (void)run_frame(device, renderer, input);
    CHECK(renderer.frame_stats().sky_environment_rebuilt);
    CHECK(renderer.frame_stats().sky_environment_active);
    CHECK(device.invalid_destroys() == 0);
}