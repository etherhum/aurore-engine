#include <aurore/lighting/environment.hpp>
#include <aurore/lighting/light_data.hpp>
#include <aurore/rhi/command_list.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "counting_device.hpp"
#include "fake_rhi.hpp"
#include "frame_block.hpp"
#include "view_graph.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;
using Catch::Approx;

namespace {

// Counts what a renderer records; every call is otherwise a no-op.
class RecordingCommandList final : public aurore::test::FakeCommandListBase {
public:
    std::uint32_t dispatches = 0;
    std::uint32_t pipelines_bound = 0;
    std::uint32_t barriers = 0;
    // The order of the draw calls: 'b' the environment background, 'm' a mesh, 'p' the post pass.
    std::string order;
    std::vector<std::uint32_t> push_sizes;

    std::vector<std::string> labels;
    bool label_open = false;
    bool unbalanced = false;
    void begin_label(std::string_view name) override {
        unbalanced |= label_open;
        label_open = true;
        labels.emplace_back(name);
    }
    void end_label() noexcept override {
        unbalanced |= !label_open;
        label_open = false;
    }

    void bind_pipeline(rhi::PipelineHandle) override {
        ++pipelines_bound;
    }
    void draw(std::uint32_t) override {
        order.push_back(!labels.empty() && labels.back() == "Post" ? 'p' : 'b');
    }
    void draw_indexed(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) override {
        order.push_back('m');
    }
    void draw_indexed_indirect(rhi::BufferHandle, std::uint64_t, std::uint32_t,
                               std::uint32_t) override {
        order.push_back('v');
    }
    void push_constants(rhi::PipelineHandle, const void*, std::uint32_t size) override {
        push_sizes.push_back(size);
    }
    void dispatch(std::uint32_t, std::uint32_t, std::uint32_t) override {
        ++dispatches;
    }
    void memory_barrier(rhi::ResourceState, rhi::ResourceState) override {
        ++barriers;
    }
};

SceneRendererDesc renderer_desc(bool light_culling) {
    SceneRendererDesc desc;
    desc.color_format = rhi::Format::R8G8B8A8_SRGB;
    desc.light_culling = light_culling;
    return desc;
}

lighting::LightData sun() {
    lighting::LightData light;
    light.type = static_cast<std::uint32_t>(lighting::LightType::Directional);
    light.position_or_direction[1] = -1.0F;
    light.intensity = 3.0F;
    return light;
}

FrameInput frame_with(std::span<const lighting::LightData> lights) {
    FrameInput input;
    input.render_width = 128;
    input.render_height = 128;
    input.camera.aspect = 1.0F;
    input.lights = lights;
    return input;
}

} // namespace

TEST_CASE("GPU labels follow recorded scene passes and distinguish the asset preview",
          "[scene_renderer][gpu_timings]") {
    test::CountingDevice device;
    SceneRenderer scene(device, renderer_desc(true));
    const lighting::LightData lights[] = {sun()};
    const lighting::AtmosphereSettings atmosphere{};
    const lighting::FogSettings fog{};
    FrameInput input = frame_with(lights);
    input.atmosphere = &atmosphere;
    input.fog = &fog;
    scene.begin_frame(input);
    RecordingCommandList cmd;
    test::ViewGraph view(device);
    view.record(scene, cmd);
    CHECK(cmd.labels ==
          std::vector<std::string>{"Transmittance", "Multiple scattering", "Sky view",
                                   "Aerial perspective", "Shadow cascade 0", "Shadow cascade 1",
                                   "Shadow cascade 2", "Shadow cascade 3", "Light culling",
                                   "Fog injection", "Fog integration", "Scene HDR", "Post"});
    CHECK_FALSE(cmd.label_open);
    CHECK_FALSE(cmd.unbalanced);

    SceneRenderer preview(device, renderer_desc(false));
    auto thumbnail = frame_with({});
    thumbnail.upload_lights = false;
    thumbnail.upload_environment = false;
    preview.begin_frame(thumbnail);
    RecordingCommandList preview_cmd;
    view.record(preview, preview_cmd);
    CHECK(preview_cmd.labels == std::vector<std::string>{"Preview scene HDR", "Preview post"});
    CHECK_FALSE(preview_cmd.label_open);
    CHECK_FALSE(preview_cmd.unbalanced);
}

TEST_CASE("the frame block holds the frame's own lights, cascades and shadow map",
          "[scene_renderer][shadows][lighting]") {
    test::CountingDevice device;
    device.limits.storage_buffer_offset_alignment = 256;
    SceneRenderer scene(device, renderer_desc(true));
    std::vector<lighting::LightData> lights{sun(), {}};
    lights[1].type = static_cast<std::uint32_t>(lighting::LightType::Point);
    lights[1].intensity = 7.0F;

    scene.begin_frame(frame_with(lights));
    CHECK(scene.frame_stats().shadows_active);
    const test::FrameBlock first(device, scene);
    const rhi::BufferRange records = first.values().range("lights");
    CHECK(device.read_record<lighting::LightData>(records).intensity == 3.0F);
    CHECK(
        device
            .read_record<lighting::LightData>(
                {.buffer = records.buffer, .offset = records.offset + sizeof(lighting::LightData)})
            .intensity == 7.0F);
    CHECK(device.read_record<shadows::ShadowCascadeData>(first.values().range("shadow_cascades"))
              .far_split_depth > 0.0F);
    const rhi::ImageDesc* shadow_map = device.image_desc(first.values().sampled("shadow_map"));
    REQUIRE(shadow_map != nullptr);
    CHECK(shadow_map->width == shadows::kShadowMapResolution);
    CHECK(shadow_map->array_layers == shadows::kCascadeCount);
    for (const char* field :
         {"lights", "shadow_cascades", "environment", "environment_diffuse", "atmosphere"}) {
        CAPTURE(field);
        CHECK(first.values().range(field).offset % 256 == 0);
    }

    // The next frame writes another slice: the first may still be read by the GPU. Without a sun
    // the first light is black.
    scene.begin_frame(frame_with({}));
    const test::FrameBlock second(device, scene);
    CHECK_FALSE(scene.frame_stats().shadows_active);
    CHECK(second.values().range("lights").offset != records.offset);
    CHECK(device.read_record<lighting::LightData>(second.values().range("lights")).intensity ==
          0.0F);
    CHECK(device.read_record<lighting::LightData>(records).intensity == 3.0F);

    // The slices come round once every frame in flight has had one.
    for (std::uint32_t i = 1; i < device.frames_in_flight(); ++i) {
        scene.begin_frame(frame_with(lights));
        (void)scene.frame_block();
    }
    CHECK(test::FrameBlock(device, scene).values().range("lights").offset == records.offset);
}

TEST_CASE("up to four spots that ask for a shadow have a map, and only a frame with one draws any",
          "[scene_renderer][shadows][lighting]") {
    test::CountingDevice device;
    SceneRenderer scene(device, renderer_desc(true));
    std::vector<lighting::LightData> lights;
    std::vector<SpotShadowRequest> requests;
    for (std::uint32_t i = 0; i < 6; ++i) {
        lighting::LightData light;
        light.type = static_cast<std::uint32_t>(lighting::LightType::Spot);
        light.position_or_direction[2] = -2.0F * static_cast<float>(i);
        light.direction[1] = -1.0F;
        light.range = 10.0F;
        const lighting::SpotCone cone = lighting::spot_cone(20.0F, 40.0F);
        light.cone_scale = cone.scale;
        light.cone_offset = cone.offset;
        lights.push_back(light);
        if (i != 1) { // the second does not ask for one
            requests.push_back({.light = i, .key = 100 + i});
        }
    }
    const auto labels_of = [&device](SceneRenderer& renderer) {
        RecordingCommandList cmd;
        test::ViewGraph(device).record(renderer, cmd);
        std::vector<std::string> labels;
        std::ranges::copy_if(cmd.labels, std::back_inserter(labels), [](const std::string& label) {
            return label.starts_with("Spot shadow");
        });
        return labels;
    };
    const auto map_of = [&device](SceneRenderer& renderer) {
        const test::FrameBlock block(device, renderer);
        return *device.image_desc(block.values().sampled("spot_shadow_map"));
    };
    const auto index_of = [&](std::uint32_t light) {
        const test::FrameBlock block(device, scene);
        rhi::BufferRange record = block.values().range("lights");
        record.offset += (light + 1) * sizeof(lighting::LightData); // after the sun
        return device.read_record<lighting::LightData>(record).shadow_index;
    };

    FrameInput input = frame_with(lights);
    scene.begin_frame(input);
    CHECK(scene.frame_stats().spot_shadows == 0);
    CHECK(map_of(scene).width == 1);
    CHECK(index_of(0) == gpu_layouts::kNoLightShadow);
    CHECK(labels_of(scene).empty());

    input.spot_shadows = requests;
    scene.begin_frame(input);
    CHECK(scene.frame_stats().spot_shadows == 4);
    CHECK_FALSE(scene.frame_stats().shadows_active); // there is no sun
    CHECK(std::ranges::equal(scene.spots_without_shadow(), std::vector<std::uint64_t>{105}));
    CHECK(map_of(scene).width == ShadowQuality{}.spot_map_size);
    CHECK(map_of(scene).array_layers == kSpotShadowCount);
    std::vector<std::uint32_t> slots{index_of(0), index_of(2), index_of(3), index_of(4)};
    std::ranges::sort(slots);
    CHECK(slots == std::vector<std::uint32_t>{0, 1, 2, 3});
    CHECK(index_of(1) == gpu_layouts::kNoLightShadow);
    CHECK(index_of(5) == gpu_layouts::kNoLightShadow);
    CHECK(labels_of(scene) == std::vector<std::string>{"Spot shadow 0", "Spot shadow 1",
                                                       "Spot shadow 2", "Spot shadow 3"});

    // Out of view the lights need no map.
    input.camera.target = {0.0F, 0.0F, 100.0F};
    scene.begin_frame(input);
    CHECK(scene.frame_stats().spot_shadows == 0);
    CHECK(scene.spots_without_shadow().empty());
    CHECK(labels_of(scene).empty());
    input.camera.target = {};

    // Once no spot asks for a shadow the maps are gone.
    input.spot_shadows = {};
    scene.begin_frame(input);
    CHECK(map_of(scene).width == 1);

    // One spot: its first frame clears the other layers of the new map, the next draws nothing.
    input.spot_shadows = std::span(requests).first(1);
    scene.begin_frame(input);
    CHECK(scene.frame_stats().spot_shadows == 1);
    CHECK(labels_of(scene).size() == kSpotShadowCount);
    scene.begin_frame(input);
    CHECK(scene.frame_stats().spot_shadows == 1);
    CHECK(labels_of(scene).empty());

    // A preview has none.
    SceneRendererDesc preview_desc = renderer_desc(false);
    preview_desc.shadows = false;
    SceneRenderer preview(device, preview_desc);
    input.spot_shadows = requests;
    preview.begin_frame(input);
    CHECK(preview.frame_stats().spot_shadows == 0);
    CHECK(preview.spots_without_shadow().empty());
    CHECK(labels_of(preview).empty());
}

TEST_CASE("the clusters start empty, and two renderers share no frame state",
          "[scene_renderer][preview]") {
    test::CountingDevice device;
    SceneRenderer scene(device, renderer_desc(true));
    SceneRendererDesc preview_desc = renderer_desc(false);
    preview_desc.shadows = false;
    SceneRenderer preview(device, preview_desc);
    const lighting::LightData lights[] = {sun()};
    scene.begin_frame(frame_with(lights));

    // The preview frame asks for shadows and carries a sun, yet has no shadow map to draw.
    FrameInput input = frame_with(lights);
    preview.begin_frame(input);
    CHECK_FALSE(preview.frame_stats().shadows_active);
    const test::FrameBlock scene_block(device, scene);
    const test::FrameBlock preview_block(device, preview);
    const rhi::ImageDesc* stand_in =
        device.image_desc(preview_block.values().sampled("shadow_map"));
    REQUIRE(stand_in != nullptr);
    CHECK(stand_in->width == 1);

    for (const char* field : {"lights", "cluster_ranges", "light_indices"}) {
        CAPTURE(field);
        CHECK_FALSE(scene_block.values().buffer(field) == preview_block.values().buffer(field));
    }
    for (const std::uint8_t byte : device.bytes(preview_block.values().buffer("cluster_ranges"))) {
        REQUIRE(byte == 0);
    }
    RecordingCommandList cmd;
    test::ViewGraph(device).record(preview, cmd);
    CHECK(std::ranges::none_of(
        cmd.labels, [](const std::string& label) { return label.starts_with("Shadow cascade"); }));
}

TEST_CASE("a renderer created without light culling never dispatches",
          "[scene_renderer][preview]") {
    test::CountingDevice device;
    SceneRenderer scene(device, renderer_desc(true));
    const std::size_t compute_with_culling = device.compute_pipelines_created();
    // A preview as the editor makes it: no light culling and no atmosphere (0035:T001a).
    SceneRendererDesc preview_desc = renderer_desc(false);
    preview_desc.atmosphere = false;
    SceneRenderer preview(device, preview_desc);
    // Light culling plus the transmittance, multiple-scattering, sky-view and aerial-perspective
    // pipelines, the fog injection and integration pipelines (0036:T002), the vegetation
    // culling (0038:T003), the grass generation (0038:T003b), the sky environment's five
    // (0045:T008), the clouds' seven (ADR-0055), the simulations of the particles and of the
    // leaves (ADR-0056) and the exposure's two (0055:T004). The fog injection and the particles
    // have a second one for the spots' shadows (0025:T005). Every renderer, also a preview's, can
    // move skinned meshes (ADR-0057).
    CHECK(compute_with_culling == 30);
    CHECK(device.compute_pipelines_created() == compute_with_culling + 1);

    FrameInput input = frame_with({});
    input.upload_lights = false;
    preview.begin_frame(input);
    RecordingCommandList preview_cmd;
    test::ViewGraph view(device);
    view.record_prepasses(preview, preview_cmd);
    CHECK(preview_cmd.dispatches == 0);
    CHECK(preview_cmd.pipelines_bound == 0);
    CHECK(preview_cmd.barriers == 0);

    scene.begin_frame(frame_with({}));
    RecordingCommandList scene_cmd;
    view.record_prepasses(scene, scene_cmd);
    CHECK(scene_cmd.dispatches == 1);
}

namespace {

rhi::ImageHandle make_cube(test::CountingDevice& device) {
    return device.create_sampled_image(
        {.width = 32, .height = 32, .mip_levels = 6, .array_layers = 6, .cube = true}, {});
}

rhi::ImageHandle make_lookup(test::CountingDevice& device) {
    return device.create_sampled_image({.width = 4, .height = 4}, {});
}

lighting::EnvironmentParams params_with_marker() {
    lighting::DiffuseSh sh;
    sh.coefficients[0] = {0.5F, 0.25F, 0.125F};
    sh.coefficients[8] = {-1.0F, 2.0F, 3.0F};
    return lighting::make_environment_params(sh, 6);
}

} // namespace

TEST_CASE("prepare_environment applies the authored intensity and yaw to the map's record",
          "[scene_renderer][environment]") {
    test::CountingDevice device;
    const lighting::EnvironmentMap map(device, make_cube(device), params_with_marker());
    const rhi::ImageHandle lookup = make_lookup(device);

    EnvironmentRecord record = prepare_environment(
        {.map = &map, .brdf_lookup = lookup, .intensity = 2.5F, .yaw_degrees = 90.0F});
    REQUIRE(record.active);
    CHECK(record.cube == map.specular_cube());
    CHECK(record.mip_count == 6);
    CHECK(record.brdf_lookup == lookup);
    CHECK(record.params.intensity == 2.5F);
    CHECK(record.params.yaw_cos == Approx(0.0F).margin(1e-6));
    CHECK(record.params.yaw_sin == Approx(1.0F));
    CHECK(record.params.mip_count == 6.0F);
    CHECK((record.params.flags & lighting::kEnvironmentFlagHasEnvironment) != 0);
    CHECK(record.params.diffuse_sh[0][1] == 0.25F);
    CHECK(record.params.diffuse_sh[8][2] == 3.0F);

    // Out-of-range authoring never produces a NaN, a negative or an infinite factor.
    const float nan = std::numeric_limits<float>::quiet_NaN();
    record = prepare_environment({.map = &map, .brdf_lookup = lookup, .intensity = -4.0F});
    CHECK(record.params.intensity == 0.0F);
    record = prepare_environment({.map = &map,
                                  .brdf_lookup = lookup,
                                  .intensity = std::numeric_limits<float>::infinity(),
                                  .yaw_degrees = nan});
    CHECK(record.params.intensity == 0.0F);
    CHECK(record.params.yaw_cos == 1.0F);
    CHECK(record.params.yaw_sin == 0.0F);
    // A full turn is the identity rotation.
    record = prepare_environment({.map = &map, .brdf_lookup = lookup, .yaw_degrees = 360.0F});
    CHECK(record.params.yaw_cos == Approx(1.0F));
    CHECK(record.params.yaw_sin == Approx(0.0F).margin(1e-6));
    device.destroy_image(lookup);
}

TEST_CASE("prepare_environment gives no environment without a usable map and lookup",
          "[scene_renderer][environment]") {
    test::CountingDevice device;
    const rhi::ImageHandle lookup = make_lookup(device);
    const lighting::EnvironmentMap map(device, make_cube(device), params_with_marker());
    const lighting::EnvironmentMap empty;

    for (const EnvironmentFrame& frame : {EnvironmentFrame{}, EnvironmentFrame{.map = &map},
                                          EnvironmentFrame{.brdf_lookup = lookup},
                                          EnvironmentFrame{.map = &empty, .brdf_lookup = lookup}}) {
        const EnvironmentRecord record = prepare_environment(frame);
        CHECK_FALSE(record.active);
        CHECK_FALSE(record.cube.valid());
        CHECK_FALSE(record.brdf_lookup.valid());
        CHECK(record.params.flags == 0);
        CHECK(record.params.mip_count == 0.0F);
        CHECK(record.params.diffuse_sh[0][0] == 0.0F);
    }
    device.destroy_image(lookup);
}

TEST_CASE("a scene frame's block holds its environment, a frame without one black images and a "
          "zeroed record",
          "[scene_renderer][environment]") {
    test::CountingDevice device;
    SceneRenderer scene(device, renderer_desc(true));
    const lighting::EnvironmentMap map(device, make_cube(device), params_with_marker());
    const rhi::ImageHandle lookup = make_lookup(device);

    FrameInput input = frame_with({});
    input.environment = {
        .map = &map, .brdf_lookup = lookup, .intensity = 3.0F, .yaw_degrees = 180.0F};
    scene.begin_frame(input);
    CHECK(scene.frame_stats().environment_active);
    const test::FrameBlock lit(device, scene);
    CHECK(lit.image("environment_specular") == map.specular_cube());
    CHECK(lit.values().value<rhi::SampledTextureView>("environment_specular").mip_count == 6);
    CHECK(lit.image("environment_brdf") == lookup);
    CHECK_FALSE(lit.sky_diffuse().valid()); // the record's own coefficients
    lighting::EnvironmentParams uploaded = test::FrameBlock(device, scene).environment();
    CHECK(uploaded.intensity == 3.0F);
    CHECK(uploaded.yaw_cos == Approx(-1.0F));
    CHECK(uploaded.yaw_sin == Approx(0.0F).margin(1e-6));
    CHECK(uploaded.diffuse_sh[8][1] == 2.0F);
    CHECK((uploaded.flags & lighting::kEnvironmentFlagHasEnvironment) != 0);

    // The environment is gone with the next frame.
    scene.begin_frame(frame_with({}));
    CHECK_FALSE(scene.frame_stats().environment_active);
    const test::FrameBlock unlit(device, scene);
    CHECK_FALSE(unlit.image("environment_specular").valid());
    CHECK_FALSE(unlit.image("environment_brdf").valid());
    uploaded = test::FrameBlock(device, scene).environment();
    CHECK(uploaded.flags == 0);
    CHECK(uploaded.intensity == 1.0F);
    CHECK(uploaded.diffuse_sh[0][0] == 0.0F);
    device.destroy_image(lookup);
}

TEST_CASE("a scene frame uploads its exposure on the environment record with or without an "
          "environment",
          "[scene_renderer][environment][exposure]") {
    // ADR-0033 section 5 (0035:T001b): the shaders read EV100 - 15, so the default is a zero.
    test::CountingDevice device;
    SceneRenderer scene(device, renderer_desc(true));
    const lighting::EnvironmentMap map(device, make_cube(device), params_with_marker());
    const rhi::ImageHandle lookup = make_lookup(device);

    scene.begin_frame(frame_with({}));
    CHECK(test::FrameBlock(device, scene).exposure().ev100_offset == 0.0F);

    FrameInput input = frame_with({});
    input.ev100 = 12.0F;
    scene.begin_frame(input);
    CHECK(test::FrameBlock(device, scene).exposure().ev100_offset == -3.0F);
    CHECK(test::FrameBlock(device, scene).environment().flags == 0); // still no environment

    input.environment = {.map = &map, .brdf_lookup = lookup};
    input.ev100 = 16.5F;
    scene.begin_frame(input);
    CHECK(test::FrameBlock(device, scene).exposure().ev100_offset == 1.5F);
    CHECK((test::FrameBlock(device, scene).environment().flags &
           lighting::kEnvironmentFlagHasEnvironment) != 0);

    // A non-finite exposure is the default.
    input.ev100 = std::numeric_limits<float>::quiet_NaN();
    scene.begin_frame(input);
    CHECK(test::FrameBlock(device, scene).exposure().ev100_offset == 0.0F);
    input.ev100 = std::numeric_limits<float>::infinity();
    scene.begin_frame(input);
    CHECK(test::FrameBlock(device, scene).exposure().ev100_offset == 0.0F);

    // A finite EV100 outside the authorable range is clamped.
    input.ev100 = 1000.0F;
    scene.begin_frame(input);
    CHECK(test::FrameBlock(device, scene).exposure().ev100_offset ==
          core::kMaxEv100 - core::kDefaultEv100);

    // The record's exposure is core::exposure_from_ev100 of the frame's EV100.
    CHECK(core::exposure_from_ev100(core::kDefaultEv100 - 3.0F) ==
          Approx(core::exposure_from_ev100(12.0F)));
    device.destroy_image(lookup);
}

TEST_CASE("a preview frame has no environment", "[scene_renderer][preview]") {
    test::CountingDevice device;
    SceneRenderer preview(device, renderer_desc(false));
    const lighting::EnvironmentMap map(device, make_cube(device), params_with_marker());
    const rhi::ImageHandle lookup = make_lookup(device);

    // Even when it carries one, as a caller that shares the input might.
    FrameInput input = frame_with({});
    input.upload_lights = false;
    input.upload_environment = false;
    input.environment = {.map = &map, .brdf_lookup = lookup, .intensity = 9.0F};
    preview.begin_frame(input);
    CHECK_FALSE(preview.frame_stats().environment_active);
    const test::FrameBlock block(device, preview);
    CHECK(block.environment().flags == 0);
    CHECK_FALSE(block.image("environment_specular").valid());
    device.destroy_image(lookup);
}

TEST_CASE("a frame counts the meshes it draws and those it culls", "[scene_renderer][culling]") {
    test::CountingDevice device;
    SceneRenderer scene(device, renderer_desc(true));
    const lighting::LightData lights[] = {sun()};
    test::ViewGraph view(device);

    Draw mesh;
    mesh.position_buffer = device.create_buffer({.size = 12});
    mesh.attribute_buffer = device.create_buffer({.size = 36});
    mesh.index_buffer = device.create_buffer({.size = 12});
    mesh.index_count = 3;
    mesh.bounds = {.min = core::Vec3{-0.5F}, .max = core::Vec3{0.5F}, .valid = true};
    std::vector<Draw> draws(3, mesh);
    draws[1].model[3] = glm::vec4(0.0F, 0.0F, 9.0F, 1.0F);   // behind the camera
    draws[2].model[3] = glm::vec4(1.0e5F, 0.0F, 0.0F, 1.0F); // and far from every cascade

    FrameInput input = frame_with(lights);
    input.draws = draws;
    scene.begin_frame(input);
    const FrameStats stats = scene.frame_stats();
    CHECK(stats.draws_submitted == 1);
    CHECK(stats.draws_culled == 2);
    CHECK(stats.shadow_draws_submitted > 0);
    CHECK(stats.shadow_draws_submitted + stats.shadow_draws_culled == 3 * shadows::kCascadeCount);
    RecordingCommandList cmd;
    view.record(scene, cmd);
    CHECK(std::ranges::count(cmd.order, 'm') ==
          stats.draws_submitted + stats.shadow_draws_submitted);

    input.shadows_enabled = false;
    scene.begin_frame(input);
    CHECK(scene.frame_stats().draws_submitted == 1);
    CHECK(scene.frame_stats().shadow_draws_submitted == 0);
    CHECK(scene.frame_stats().shadow_draws_culled == 0);
}

TEST_CASE("an environment changes no draw: the same frame submits the same draws with and without",
          "[scene_renderer][environment]") {
    test::CountingDevice device;
    SceneRenderer scene(device, renderer_desc(true));
    const lighting::EnvironmentMap map(device, make_cube(device), params_with_marker());
    const rhi::ImageHandle lookup = make_lookup(device);
    const lighting::LightData lights[] = {sun()};
    test::ViewGraph view(device);

    FrameInput plain = frame_with(lights);
    scene.begin_frame(plain);
    const FrameStats without = scene.frame_stats();
    RecordingCommandList plain_cmd;
    view.record(scene, plain_cmd);

    FrameInput lit = frame_with(lights);
    lit.environment = {.map = &map, .brdf_lookup = lookup};
    scene.begin_frame(lit);
    const FrameStats with = scene.frame_stats();
    RecordingCommandList lit_cmd;
    view.record(scene, lit_cmd);

    CHECK(with.environment_active);
    CHECK(with.draws_submitted == without.draws_submitted);
    CHECK(with.draws_skipped == without.draws_skipped);
    CHECK(with.shadows_active == without.shadows_active);
    CHECK(with.has_sun == without.has_sun);
    CHECK(lit_cmd.dispatches == plain_cmd.dispatches);
    CHECK(lit_cmd.pipelines_bound == plain_cmd.pipelines_bound);
    CHECK(lit_cmd.barriers == plain_cmd.barriers);
    device.destroy_image(lookup);
}

namespace {

SceneRendererDesc background_desc(bool background) {
    SceneRendererDesc desc = renderer_desc(true);
    desc.environment_background = background;
    desc.entity_id_output = true;
    return desc;
}

Draw mesh_draw() {
    Draw draw;
    draw.position_buffer = {.id = 11};
    draw.attribute_buffer = {.id = 12};
    draw.index_buffer = {.id = 13};
    draw.index_count = 3;
    draw.bindless_texture_index = 0;
    return draw;
}

} // namespace

TEST_CASE("the background rays project back to the pixels they were made for",
          "[scene_renderer][environment]") {
    // The shader looks along forward + x * right_scaled - y * up_scaled for NDC (x, y): the point
    // on that ray must land on the same NDC through the camera's own view-projection, for any
    // aspect and field of view (this pins the Y flip and the scaling the shader relies on).
    for (const float aspect : {1.0F, 16.0F / 9.0F, 0.5F}) {
        core::Camera camera;
        camera.position = {1.0F, 2.0F, 6.0F};
        camera.target = {0.3F, 0.5F, -1.0F};
        camera.fov_radians = 1.1F;
        camera.aspect = aspect;
        const BackgroundBasis basis = background_basis(camera);
        for (const float x : {-1.0F, -0.4F, 0.0F, 0.7F, 1.0F}) {
            for (const float y : {-1.0F, -0.2F, 0.0F, 0.9F, 1.0F}) {
                const core::Vec3 ray =
                    glm::normalize(basis.forward + x * basis.right_scaled - y * basis.up_scaled);
                const glm::vec4 clip =
                    camera.view_projection() * glm::vec4(camera.position + ray * 10.0F, 1.0F);
                CHECK(clip.x / clip.w == Approx(x).margin(1e-4));
                CHECK(clip.y / clip.w == Approx(y).margin(1e-4));
            }
        }
    }
    // The centre looks along the camera, and the basis is orthogonal to it.
    core::Camera camera;
    const BackgroundBasis basis = background_basis(camera);
    CHECK(glm::length(basis.forward) == Approx(1.0F));
    CHECK(glm::dot(basis.forward, basis.right_scaled) == Approx(0.0F).margin(1e-6));
    CHECK(glm::dot(basis.forward, basis.up_scaled) == Approx(0.0F).margin(1e-6));
}

TEST_CASE("the background is the first draw of a frame and only when asked for",
          "[scene_renderer][environment]") {
    test::CountingDevice device;
    SceneRenderer scene(device, background_desc(true));
    SceneRenderer without_pipeline(device, background_desc(false));
    const lighting::EnvironmentMap map(device, make_cube(device), params_with_marker());
    const rhi::ImageHandle lookup = make_lookup(device);
    const Draw draws[] = {mesh_draw(), mesh_draw()};

    const auto frame = [&](bool background, bool with_environment) {
        FrameInput input = frame_with({});
        input.draws = draws;
        if (with_environment) {
            input.environment = {.map = &map, .brdf_lookup = lookup, .background = background};
        }
        return input;
    };
    test::ViewGraph view(device);
    const auto record = [&](SceneRenderer& renderer, bool prepasses = false) {
        RecordingCommandList cmd;
        view.record(renderer, cmd, {.prepasses = prepasses});
        return cmd;
    };

    // On, with an environment: one non-indexed draw (48 B of push constants) before the meshes.
    scene.begin_frame(frame(true, true));
    CHECK(scene.frame_stats().background_active);
    RecordingCommandList on = record(scene);
    CHECK(on.order == "bmmp");
    REQUIRE_FALSE(on.push_sizes.empty());
    CHECK(on.push_sizes.front() == 48);
    CHECK(scene.frame_stats().draws_submitted == 2);

    // Off (the default), without an environment, or with the heatmap: the same meshes only.
    scene.begin_frame(frame(false, true));
    CHECK_FALSE(scene.frame_stats().background_active);
    CHECK(record(scene).order == "mmp");
    scene.begin_frame(frame(true, false));
    CHECK_FALSE(scene.frame_stats().background_active);
    CHECK(record(scene).order == "mmp");
    FrameInput heatmap = frame(true, true);
    heatmap.debug_heatmap = true;
    scene.begin_frame(heatmap);
    CHECK_FALSE(scene.frame_stats().background_active);
    CHECK(record(scene).order == "mmp");

    // A frame with no meshes still draws it; a frame that does not upload the environment (a
    // preview) and a renderer without the pipeline never do.
    FrameInput empty = frame_with({});
    empty.environment = {.map = &map, .brdf_lookup = lookup, .background = true};
    scene.begin_frame(empty);
    CHECK(record(scene).order == "bp");
    FrameInput preview = frame(true, true);
    preview.upload_environment = false;
    scene.begin_frame(preview);
    CHECK_FALSE(scene.frame_stats().background_active);
    CHECK(record(scene).order == "mmp");
    without_pipeline.begin_frame(frame(true, true));
    CHECK_FALSE(without_pipeline.frame_stats().background_active);
    CHECK(record(without_pipeline).order == "mmp");
    device.destroy_image(lookup);
}

TEST_CASE("with a sky the background is the sky only when the frame recorded its sky view",
          "[scene_renderer][environment][atmosphere]") {
    // 0035:T002 (ADR-0033 section 1): the sky replaces the environment as the background.
    test::CountingDevice device;
    SceneRenderer scene(device, background_desc(true));
    const lighting::EnvironmentMap map(device, make_cube(device), params_with_marker());
    const rhi::ImageHandle lookup = make_lookup(device);
    const lighting::AtmosphereSettings settings{};
    const lighting::LightData lights[] = {sun()};
    const Draw draws[] = {mesh_draw(), mesh_draw()};
    const auto frame = [&](bool sky_background, bool environment_background) {
        FrameInput input = frame_with(lights);
        input.draws = draws;
        input.atmosphere = &settings;
        input.sky_background = sky_background;
        input.environment = {
            .map = &map, .brdf_lookup = lookup, .background = environment_background};
        return input;
    };
    test::ViewGraph view(device);
    const auto record = [&](SceneRenderer& renderer, bool prepasses = false) {
        RecordingCommandList cmd;
        view.record(renderer, cmd, {.prepasses = prepasses});
        return cmd;
    };

    // A view without prepasses records no sky view, so there is nothing to draw the sky from.
    scene.begin_frame(frame(true, false));
    CHECK(scene.frame_stats().background_active);
    CHECK(record(scene).order == "mmp");
    scene.begin_frame(frame(true, false));
    const RecordingCommandList drawn = record(scene, true);
    // The two lookups, the sky view, the aerial perspective and the light culling.
    CHECK(drawn.dispatches == 5);
    const std::string shadows(std::size(draws) * shadows::kCascadeCount, 'm');
    CHECK(drawn.order == shadows + "bmmp");

    // A view that does not want the sky (the editor's unlit view) draws no background, not even
    // the environment's; neither does the heatmap.
    scene.begin_frame(frame(false, true));
    CHECK_FALSE(scene.frame_stats().background_active);
    CHECK(record(scene, true).order == shadows + "mmp");
    FrameInput heatmap = frame(true, true);
    heatmap.debug_heatmap = true;
    scene.begin_frame(heatmap);
    CHECK_FALSE(scene.frame_stats().background_active);
    CHECK(record(scene, true).order == shadows + "mmp");

    // Again without prepasses: no sky rather than the previous frame's.
    scene.begin_frame(frame(true, true));
    CHECK(scene.frame_stats().background_active);
    CHECK(record(scene).order == "mmp");
    device.destroy_image(lookup);
}

TEST_CASE("an environment and its background use no texture slot",
          "[scene_renderer][environment]") {
    test::CountingDevice device;
    SceneRenderer scene(device, background_desc(true));
    const lighting::EnvironmentMap map(device, make_cube(device), params_with_marker());
    const rhi::ImageHandle lookup = make_lookup(device);
    const std::uint32_t free_slots = device.free_texture_slots();

    FrameInput input = frame_with({});
    input.environment = {.map = &map, .brdf_lookup = lookup, .background = true};
    for (int i = 0; i < 4; ++i) {
        scene.begin_frame(input);
    }
    CHECK(device.textures_created() == 0);
    CHECK(device.live_textures() == 0);
    CHECK(device.free_texture_slots() == free_slots);
    device.destroy_image(lookup);
}

TEST_CASE("a frame draws with its own copy of the material records",
          "[scene_renderer][materials]") {
    test::CountingDevice device;
    SceneRenderer scene(device, renderer_desc(false));
    std::vector<gpu_layouts::MaterialParams> materials(2);
    materials[0].roughness = 0.25F;
    materials[1].roughness = 0.75F;
    FrameInput input = frame_with({});
    input.materials = materials;

    scene.begin_frame(input);
    materials[1].roughness = 0.5F; // an edit after begin_frame belongs to the next frame
    const test::SceneBlock first(device, scene);
    CHECK(first.material(0).roughness == 0.25F);
    CHECK(first.material(1).roughness == 0.75F);

    // The next frame writes another slice: the frame in flight keeps what it was recorded with.
    scene.begin_frame(input);
    const test::SceneBlock second(device, scene);
    CHECK(second.material(1).roughness == 0.5F);
    CHECK(first.material(1).roughness == 0.75F);

    materials.resize(gpu_layouts::kMaxMaterials);
    input.materials = materials;
    CHECK_NOTHROW(scene.begin_frame(input));
    materials.emplace_back();
    input.materials = materials;
    CHECK_THROWS_AS(scene.begin_frame(input), std::invalid_argument);
}
