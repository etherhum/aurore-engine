// 0035:T001a, T002, T002a and T002b (ADR-0033 sections 1, 3, 4 and 5): the scene renderer's
// atmosphere on the stricter test device: what a frame binds and uploads, when the transmittance
// and multiple-scattering passes are recorded, the per-frame sky view and aerial-perspective
// volume, the sun's coupling to the sky, the sky background, the sky's environment, and that a
// scene without a sky records none.
#include <aurore/lighting/atmosphere.hpp>
#include <aurore/rhi/command_list.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstring>
#include <glm/geometric.hpp>
#include <vector>

#include "counting_device.hpp"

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

// begin_frame then one recorded frame through the direct path.
const auto& run_frame(test::CountingDevice& device, SceneRenderer& renderer,
                      const FrameInput& input) {
    renderer.begin_frame(input);
    REQUIRE(device.render_frame([&](rhi::CommandList& cmd) { renderer.record_prepasses(cmd); }));
    return device.last_frame();
}

lighting::AtmosphereParams uploaded_record(const test::CountingDevice& device) {
    lighting::AtmosphereParams params{};
    REQUIRE(device.atmosphere_bytes().size() == sizeof(params));
    std::memcpy(&params, device.atmosphere_bytes().data(), sizeof(params));
    return params;
}

} // namespace

TEST_CASE("a frame without a sky binds the placeholders and records no atmosphere pass",
          "[scene_renderer][atmosphere]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, atmosphere_desc());

    const auto& frame = run_frame(device, renderer, sky_frame(nullptr));
    CHECK(frame.compute_binds.empty());
    CHECK(frame.dispatches == 0);
    CHECK(frame.transitions.empty());
    CHECK(device.atmosphere_binds() == 1);
    CHECK_FALSE(device.bound_atmosphere().transmittance.valid());
    CHECK_FALSE(device.bound_atmosphere().multi_scattering.valid());
    CHECK(device.atmosphere_uploads() == 1);
    CHECK(uploaded_record(device).flags == 0);
    CHECK_FALSE(renderer.frame_stats().atmosphere_active);
    CHECK_FALSE(renderer.frame_stats().atmosphere_rebuild);

    // Invalid settings count as no sky.
    const lighting::AtmosphereSettings invalid{.aerosol_density = -1.0F};
    const auto& invalid_frame = run_frame(device, renderer, sky_frame(&invalid));
    CHECK(invalid_frame.dispatches == 0);
    CHECK_FALSE(renderer.frame_stats().atmosphere_active);
    CHECK(uploaded_record(device).flags == 0);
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

    // The record is the Earth defaults, the lookups are bound at bindings 10 to 12 and the
    // aerial-perspective volume, not yet written when the frame began, keeps its placeholder: the
    // record does not ask the lit shader to apply it.
    const lighting::AtmosphereParams record = uploaded_record(device);
    CHECK(lighting::same_atmosphere_medium(record, lighting::make_atmosphere_params(settings)));
    CHECK(record.flags == lighting::kAtmosphereFlagHasAtmosphere);
    const rhi::AtmosphereImages& bound = device.bound_atmosphere();
    REQUIRE(bound.transmittance.valid());
    REQUIRE(bound.multi_scattering.valid());
    REQUIRE(bound.sky_view.valid());
    CHECK_FALSE(bound.aerial_perspective.valid());
    CHECK_FALSE(renderer.frame_stats().aerial_perspective_active);

    // Four in-frame dispatches: the transmittance written through the storage slot, the
    // multiple scattering sampling it, then the sky view and the aerial-perspective volume, which
    // read both lookups at set 0 and write only their own image through the compute set (the
    // volume through the storage-volume slot).
    CHECK(frame.dispatches == 4);
    REQUIRE(frame.compute_binds.size() == 4);
    CHECK(frame.compute_binds[0].resources.storage.image == bound.transmittance);
    CHECK_FALSE(frame.compute_binds[0].resources.sampled_array.image.valid());
    CHECK(frame.compute_binds[1].resources.sampled_array.image == bound.transmittance);
    CHECK(frame.compute_binds[1].resources.storage.image == bound.multi_scattering);
    CHECK_FALSE(frame.compute_binds[0].pipeline == frame.compute_binds[1].pipeline);
    CHECK(frame.compute_binds[2].resources.storage.image == bound.sky_view);
    CHECK_FALSE(frame.compute_binds[2].resources.sampled_array.image.valid());
    CHECK_FALSE(frame.compute_binds[2].pipeline == frame.compute_binds[1].pipeline);
    const rhi::ImageHandle volume = frame.compute_binds[3].resources.storage_volume.image;
    REQUIRE(volume.valid());
    CHECK_FALSE(frame.compute_binds[3].resources.storage.image.valid());
    CHECK_FALSE(frame.compute_binds[3].resources.sampled_array.image.valid());
    CHECK_FALSE(frame.compute_binds[3].pipeline == frame.compute_binds[2].pipeline);

    // Each lookup goes from undefined to written to the read state, the transmittance through the
    // compute read state while the second pass samples it; then both lookups are moved to the
    // compute read state around the sky view, which goes from undefined to written to read, and
    // the same again around the aerial-perspective volume.
    struct Expected {
        rhi::ImageHandle image;
        State before;
        State after;
    };
    const std::vector<Expected> expected = {
        {bound.transmittance, State::Undefined, State::ComputeWrite},
        {bound.transmittance, State::ComputeWrite, State::ComputeShaderReadOnly},
        {bound.multi_scattering, State::Undefined, State::ComputeWrite},
        {bound.multi_scattering, State::ComputeWrite, State::ShaderReadOnly},
        {bound.transmittance, State::ComputeShaderReadOnly, State::ShaderReadOnly},
        {bound.transmittance, State::ShaderReadOnly, State::ComputeShaderReadOnly},
        {bound.multi_scattering, State::ShaderReadOnly, State::ComputeShaderReadOnly},
        {bound.sky_view, State::Undefined, State::ComputeWrite},
        {bound.sky_view, State::ComputeWrite, State::ShaderReadOnly},
        {bound.transmittance, State::ComputeShaderReadOnly, State::ShaderReadOnly},
        {bound.multi_scattering, State::ComputeShaderReadOnly, State::ShaderReadOnly},
        {bound.transmittance, State::ShaderReadOnly, State::ComputeShaderReadOnly},
        {bound.multi_scattering, State::ShaderReadOnly, State::ComputeShaderReadOnly},
        {volume, State::Undefined, State::ComputeWrite},
        {volume, State::ComputeWrite, State::ShaderReadOnly},
        {bound.transmittance, State::ComputeShaderReadOnly, State::ShaderReadOnly},
        {bound.multi_scattering, State::ComputeShaderReadOnly, State::ShaderReadOnly},
    };
    REQUIRE(frame.transitions.size() == expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        CAPTURE(i);
        CHECK(frame.transitions[i].image == expected[i].image);
        CHECK(frame.transitions[i].before == expected[i].before);
        CHECK(frame.transitions[i].after == expected[i].after);
        CHECK(frame.transitions[i].range.mip_count == 1);
        CHECK(frame.transitions[i].range.layer_count == 1);
    }
}

TEST_CASE("the lookups are rebuilt only when the medium changes", "[scene_renderer][atmosphere]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, atmosphere_desc());
    lighting::AtmosphereSettings settings{};

    (void)run_frame(device, renderer, sky_frame(&settings));
    const rhi::ImageHandle transmittance = device.bound_atmosphere().transmittance;

    SECTION("unchanged settings record only the per-frame sky view and aerial perspective") {
        const auto& frame = run_frame(device, renderer, sky_frame(&settings));
        CHECK(frame.dispatches == 2);
        REQUIRE(frame.compute_binds.size() == 2);
        CHECK(frame.compute_binds[0].resources.storage.image == device.bound_atmosphere().sky_view);
        // The volume written by the first frame is now bound and applied.
        const rhi::ImageHandle volume = device.bound_atmosphere().aerial_perspective;
        REQUIRE(volume.valid());
        CHECK(frame.compute_binds[1].resources.storage_volume.image == volume);
        CHECK(renderer.frame_stats().aerial_perspective_active);
        CHECK(uploaded_record(device).flags == (lighting::kAtmosphereFlagHasAtmosphere |
                                                lighting::kAtmosphereFlagAerialPerspective));
        // Both are rewritten from their read state.
        REQUIRE(frame.transitions.size() == 12);
        CHECK(frame.transitions[2].image == device.bound_atmosphere().sky_view);
        CHECK(frame.transitions[2].before == State::ShaderReadOnly);
        CHECK(frame.transitions[8].image == volume);
        CHECK(frame.transitions[8].before == State::ShaderReadOnly);
        CHECK(renderer.frame_stats().atmosphere_active);
        CHECK_FALSE(renderer.frame_stats().atmosphere_rebuild);
        CHECK(device.bound_atmosphere().transmittance == transmittance);
    }
    SECTION("a changed medium rebuilds from the read state into the same images") {
        settings.ground_albedo = {0.3F, 0.3F, 0.3F};
        const auto& frame = run_frame(device, renderer, sky_frame(&settings));
        CHECK(renderer.frame_stats().atmosphere_rebuild);
        CHECK(frame.dispatches == 4);
        REQUIRE_FALSE(frame.transitions.empty());
        CHECK(frame.transitions[0].before == State::ShaderReadOnly);
        CHECK(device.bound_atmosphere().transmittance == transmittance);
        CHECK(uploaded_record(device).ground_albedo[0] == 0.3F);
    }
    SECTION("a frame that is never recorded keeps the rebuild for the next one") {
        settings.aerosol_density = 3.0F;
        renderer.begin_frame(sky_frame(&settings)); // no render_frame (a minimized window)
        const auto& frame = run_frame(device, renderer, sky_frame(&settings));
        CHECK(frame.dispatches == 4);
    }
    SECTION("removing the sky restores the placeholders and keeps the lookups for its return") {
        const auto& off = run_frame(device, renderer, sky_frame(nullptr));
        CHECK(off.dispatches == 0);
        CHECK_FALSE(device.bound_atmosphere().transmittance.valid());
        CHECK(uploaded_record(device).flags == 0);
        CHECK_FALSE(device.bound_atmosphere().aerial_perspective.valid());
        CHECK_FALSE(renderer.frame_stats().aerial_perspective_active);
        const auto& back = run_frame(device, renderer, sky_frame(&settings));
        CHECK(back.dispatches == 2); // the sky view and the aerial perspective only
        CHECK(device.bound_atmosphere().transmittance == transmittance);
        CHECK(renderer.frame_stats().aerial_perspective_active);
    }
}

TEST_CASE("a preview renderer never touches the device-global sky",
          "[scene_renderer][atmosphere]") {
    test::CountingDevice device;
    device.enable_frames(true);
    const lighting::AtmosphereSettings settings{};

    SECTION("a frame that does not upload the environment leaves the atmosphere alone") {
        SceneRenderer renderer(device, atmosphere_desc());
        FrameInput input = sky_frame(&settings);
        input.upload_environment = false;
        const auto& frame = run_frame(device, renderer, input);
        CHECK(frame.dispatches == 0);
        CHECK(device.atmosphere_binds() == 0);
        CHECK(device.atmosphere_uploads() == 0);
        CHECK_FALSE(renderer.frame_stats().atmosphere_active);
    }
    SECTION("a renderer created without the atmosphere pipelines treats a sky as none") {
        SceneRenderer renderer(device, atmosphere_desc(false));
        const auto& frame = run_frame(device, renderer, sky_frame(&settings));
        CHECK(frame.dispatches == 0);
        CHECK_FALSE(device.bound_atmosphere().transmittance.valid());
        CHECK(uploaded_record(device).flags == 0);
    }
}

TEST_CASE("destroying the renderer releases the lookups and restores the placeholders",
          "[scene_renderer][atmosphere]") {
    test::CountingDevice device;
    device.enable_frames(true);
    const lighting::AtmosphereSettings settings{};
    {
        SceneRenderer renderer(device, atmosphere_desc());
        (void)run_frame(device, renderer, sky_frame(&settings));
        REQUIRE(device.bound_atmosphere().transmittance.valid());
    }
    CHECK_FALSE(device.bound_atmosphere().transmittance.valid());
    CHECK_FALSE(device.bound_atmosphere().multi_scattering.valid());
    CHECK_FALSE(device.bound_atmosphere().sky_view.valid());
    CHECK_FALSE(device.bound_atmosphere().aerial_perspective.valid());
    CHECK(device.invalid_destroys() == 0);
    // The record it made active is zeroed with them.
    CHECK(uploaded_record(device).flags == 0);
}

TEST_CASE("a refused multiple-scattering bind leaves the lookups to be rebuilt by the next frame",
          "[scene_renderer][atmosphere]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, atmosphere_desc());
    lighting::AtmosphereSettings settings{};
    (void)run_frame(device, renderer, sky_frame(&settings));

    // Another pass filled the frame's compute binds up to one below the limit: the transmittance
    // bind takes the last one and the multiple-scattering bind is refused.
    rhi::ComputePipelineDesc filler_desc{};
    const rhi::PipelineHandle filler = device.create_compute_pipeline(filler_desc);
    const rhi::ImageHandle scratch = device.create_sampled_image(
        {.width = 4, .height = 4, .usage = rhi::ImageUsage::Sampled | rhi::ImageUsage::Storage},
        {});
    REQUIRE(scratch.valid());
    settings.ground_albedo = {0.5F, 0.5F, 0.5F};
    renderer.begin_frame(sky_frame(&settings));
    REQUIRE(device.render_frame([&](rhi::CommandList& cmd) {
        for (std::uint32_t i = 0; i + 1 < rhi::kMaxComputeBindsPerFrame; ++i) {
            cmd.bind_compute_resources(filler, {.storage = {.image = scratch}});
        }
        renderer.record_prepasses(cmd);
    }));
    // The transmittance only: the sky-view and aerial-perspective binds are refused too and keep
    // the previous images.
    CHECK(device.last_frame().dispatches == 1);
    // Both lookups end in the read state.
    CHECK(device.last_frame().transitions.back().after == State::ShaderReadOnly);

    // The same settings again: the stale multiple-scattering lookup is rebuilt.
    const auto& retry = run_frame(device, renderer, sky_frame(&settings));
    CHECK(retry.dispatches == 4);
    CHECK(retry.compute_binds.size() == 4);
    CHECK(retry.transitions.front().before == State::ShaderReadOnly);
    device.destroy_image(scratch);
    device.destroy_pipeline(filler);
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

    const lighting::AtmosphereParams record = uploaded_record(device);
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
    CHECK(vec(uploaded_record(device).sun_illuminance) == glm::vec3(0.0F));
}

namespace {

lighting::EnvironmentParams uploaded_environment(const test::CountingDevice& device) {
    lighting::EnvironmentParams params{};
    REQUIRE(device.environment_bytes().size() == sizeof(params));
    std::memcpy(&params, device.environment_bytes().data(), sizeof(params));
    return params;
}

} // namespace

TEST_CASE("the sky lights the scene from the frame after its first sky view and rebuilds on change",
          "[scene_renderer][atmosphere][sky_environment]") {
    // 0035:T002b (ADR-0033 section 4): BRDF lookup, sky cube, 7 downsamples, 6 prefilters and the
    // diffuse projection on the first build; one job fewer afterwards (the lookup is kept).
    constexpr std::size_t kFirstBuildJobs = 16;
    test::CountingDevice device;
    device.enable_frames(true);
    {
        SceneRenderer renderer(device, atmosphere_desc());
        const lighting::AtmosphereSettings settings{};
        lighting::LightData sun = directional({0.0F, -0.6F, -0.8F}, glm::vec3(1.0F), 100000.0F);
        FrameInput input = sky_frame(&settings);
        input.lights = std::span(&sun, 1);

        // Frame 1 writes the first sky view: nothing to build from yet, the constant ambient term.
        (void)run_frame(device, renderer, input);
        CHECK_FALSE(renderer.frame_stats().sky_environment_rebuilt);
        CHECK_FALSE(renderer.frame_stats().sky_environment_active);
        CHECK(device.compute_jobs_run() == 0);
        CHECK(device.environment_diffuse_binds() == 0);
        CHECK((uploaded_environment(device).flags & lighting::kEnvironmentFlagHasEnvironment) == 0);

        // Frame 2 builds the environment from it and lights with it; the diffuse comes from the
        // GPU.
        (void)run_frame(device, renderer, input);
        CHECK(renderer.frame_stats().sky_environment_rebuilt);
        CHECK(renderer.frame_stats().sky_environment_active);
        CHECK(renderer.frame_stats().environment_active);
        CHECK(device.compute_jobs_run() == kFirstBuildJobs);
        CHECK(device.rejected_compute_jobs() == 0);
        CHECK(device.bound_environment_cube().valid());
        CHECK(device.bound_environment_brdf_lookup().valid());
        const rhi::BufferHandle diffuse = device.bound_environment_diffuse();
        REQUIRE(diffuse.valid());
        CHECK(device.bound_environment_diffuse_offset() == 0);
        CHECK(device.environment_diffuse_binds() == 1);
        const lighting::EnvironmentParams lit = uploaded_environment(device);
        CHECK((lit.flags & lighting::kEnvironmentFlagHasEnvironment) != 0);
        CHECK(lit.intensity == 1.0F); // the cube holds absolute radiance
        CHECK(lit.yaw_cos == 1.0F);

        // Unchanged sun and settings, or a moved camera: no rebuild, the binding is not repeated.
        (void)run_frame(device, renderer, input);
        input.camera.position = {3.0F, 40.0F, -7.0F};
        (void)run_frame(device, renderer, input);
        (void)run_frame(device, renderer, input);
        CHECK_FALSE(renderer.frame_stats().sky_environment_rebuilt);
        CHECK(device.compute_jobs_run() == kFirstBuildJobs);
        CHECK(device.environment_diffuse_binds() == 1);

        // A new sun direction: the frame that sees it writes the sky view, the next one rebuilds,
        // once.
        sun = directional({0.6F, -0.2F, 0.0F}, glm::vec3(1.0F), 100000.0F);
        (void)run_frame(device, renderer, input);
        CHECK_FALSE(renderer.frame_stats().sky_environment_rebuilt);
        (void)run_frame(device, renderer, input);
        CHECK(renderer.frame_stats().sky_environment_rebuilt);
        CHECK(device.compute_jobs_run() == 2 * kFirstBuildJobs - 1);
        (void)run_frame(device, renderer, input);
        CHECK_FALSE(renderer.frame_stats().sky_environment_rebuilt);
        // The same buffer stays bound across rebuilds.
        CHECK(device.bound_environment_diffuse() == diffuse);
        CHECK(device.environment_diffuse_binds() == 1);

        // So does a change of the sun's illuminance or of the settings.
        sun.color[0] = 0.5F;
        (void)run_frame(device, renderer, input);
        (void)run_frame(device, renderer, input);
        CHECK(renderer.frame_stats().sky_environment_rebuilt);
        const lighting::AtmosphereSettings hazy{.aerosol_density = 3.0F};
        input.atmosphere = &hazy;
        (void)run_frame(device, renderer, input);
        (void)run_frame(device, renderer, input);
        CHECK(renderer.frame_stats().sky_environment_rebuilt);
        CHECK(device.compute_jobs_run() == 4 * kFirstBuildJobs - 3);

        // Without a sky the image environment (none here) applies again and the GPU diffuse is
        // unbound.
        input.atmosphere = nullptr;
        (void)run_frame(device, renderer, input);
        CHECK_FALSE(renderer.frame_stats().sky_environment_active);
        CHECK_FALSE(renderer.frame_stats().environment_active);
        CHECK_FALSE(device.bound_environment_diffuse().valid());
        CHECK(device.environment_diffuse_binds() == 2);

        // The sky back with the same settings: lit at once by the kept environment.
        input.atmosphere = &hazy;
        (void)run_frame(device, renderer, input);
        CHECK(renderer.frame_stats().sky_environment_active);
        CHECK_FALSE(renderer.frame_stats().sky_environment_rebuilt);
        CHECK(device.bound_environment_diffuse() == diffuse);
    }
    // Destruction unbinds the diffuse source and releases the buffer and every image.
    CHECK_FALSE(device.bound_environment_diffuse().valid());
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
    CHECK(device.bound_environment_cube() != cube);
    (void)run_frame(device, renderer, input);
    CHECK(renderer.frame_stats().sky_environment_active);
    CHECK(device.bound_environment_cube().valid());
    CHECK(device.bound_environment_cube() != cube);

    // Without the sky the image environment lights the frame again.
    input.atmosphere = nullptr;
    (void)run_frame(device, renderer, input);
    CHECK(renderer.frame_stats().environment_active);
    CHECK(device.bound_environment_cube() == cube);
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
    REQUIRE(device.sampled_images_created() == 4);
    // The first build creates the BRDF lookup (5th image) then the source cube (6th): refuse it.
    device.fail_sampled_image_at(1); // the build's first image (the BRDF lookup)
    (void)run_frame(device, renderer, input);
    CHECK_FALSE(renderer.frame_stats().sky_environment_rebuilt);
    CHECK_FALSE(renderer.frame_stats().sky_environment_active);
    const std::size_t jobs = device.compute_jobs_run();
    (void)run_frame(device, renderer, input);
    (void)run_frame(device, renderer, input);
    CHECK(device.compute_jobs_run() == jobs); // not retried with the same sun
    CHECK_FALSE(renderer.frame_stats().sky_environment_active);
    sun = directional({0.3F, -0.5F, -0.8F}, glm::vec3(1.0F), 100000.0F);
    (void)run_frame(device, renderer, input);
    (void)run_frame(device, renderer, input);
    CHECK(renderer.frame_stats().sky_environment_rebuilt);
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
    CHECK_FALSE(renderer.frame_stats().sky_environment_active); // constant ambient, not stale
    CHECK_FALSE(renderer.frame_stats().sky_environment_rebuilt);
    CHECK_FALSE(device.bound_environment_diffuse().valid());
    (void)run_frame(device, renderer, input);
    CHECK(renderer.frame_stats().sky_environment_rebuilt);
    CHECK(renderer.frame_stats().sky_environment_active);
    CHECK(device.invalid_destroys() == 0);
}