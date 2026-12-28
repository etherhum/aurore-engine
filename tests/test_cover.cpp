// 0053:T003 (ADR-0056 Decision 3): where the map from above lies, what a frame draws into it and
// when, on the recording device. tests/test_gpu_cover.cpp reads its heights on a real GPU.
#include <aurore/lighting/light_data.hpp>
#include <aurore/scene_renderer/cover_logic.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/gtc/matrix_transform.hpp>
#include <limits>
#include <optional>
#include <string_view>
#include <vector>

#include "counting_device.hpp"
#include "frame_block.hpp"
#include "log_capture.hpp"
#include "view_graph.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;
using Catch::Approx;

namespace {

Draw box_at(const core::Vec3& place) {
    Draw draw;
    draw.position_buffer = {.id = 201};
    draw.attribute_buffer = {.id = 202};
    draw.index_buffer = {.id = 203};
    draw.index_count = 36;
    draw.bounds = {.min = core::Vec3{-1.0F}, .max = core::Vec3{1.0F}, .valid = true};
    draw.model = glm::translate(core::Mat4{1.0F}, place);
    return draw;
}

struct Fixture {
    test::CountingDevice device;
    ParticleInput particles{.rain = 0.5F};
    std::vector<Draw> draws{box_at({5.0F, 0.0F, 0.0F}), box_at({500.0F, 0.0F, 0.0F})};
    std::vector<VegetationTypeInput> types{
        {.draw_distance = 10.0F, .cast_shadows = false, .draw_count = 1}};
    std::vector<VegetationDrawInput> parts{{.position_buffer = {.id = 101},
                                            .attribute_buffer = {.id = 102},
                                            .index_buffer = {.id = 103},
                                            .index_count = 6}};
    std::vector<VegetationInstance> plants{{.position = {-9.0F, 0.0F, 25.0F}}};
    VegetationInput vegetation;
    std::vector<TerrainChunk> chunks{TerrainChunk{}};
    TerrainInput terrain;
    std::vector<gpu_layouts::MaterialParams> materials{1};
    FrameInput input;

    Fixture() {
        device.enable_frames(true);
        std::uint64_t id = 301;
        for (TerrainLodMesh& lod : chunks[0].lods) {
            lod = {.vertex_buffer = {.id = id++}, .attribute_buffer = {.id = id++}};
        }
        chunks[0].bounds_min = {-32.0F, -1.0F, -32.0F};
        chunks[0].bounds_max = {32.0F, 1.0F, 32.0F};
        terrain.chunks = chunks;
        for (std::size_t lod = 0; lod < kTerrainLodLevels; ++lod) {
            terrain.index_buffers.at(lod) = {.id = 401 + lod};
            terrain.index_counts.at(lod) = 96;
        }
        vegetation = {.types = types, .draws = parts, .instances = plants, .revision = 1};
        input.camera.aspect = 1.0F;
        input.camera.position = {0.0F, 2.0F, 0.0F};
        input.render_width = 64;
        input.render_height = 64;
        input.draws = draws;
        input.materials = materials;
        input.terrain = &terrain;
        input.vegetation = &vegetation;
        input.particles = &particles;
    }

    static SceneRendererDesc desc() {
        SceneRendererDesc desc;
        desc.color_format = rhi::Format::R8G8B8A8_SRGB;
        return desc;
    }

    // Records a frame and returns how often it draws the map.
    int run(SceneRenderer& renderer, const ViewDesc& view = {}) {
        test::ViewGraph graph(device);
        renderer.begin_frame(input);
        REQUIRE(
            device.render_frame([&](rhi::CommandList& cmd) { graph.record(renderer, cmd, view); }));
        return passes("Map from above");
    }
    [[nodiscard]] int passes(std::string_view name) {
        return static_cast<int>(
            std::ranges::count(device.last_frame().timings, name, &rhi::GpuPassTiming::name));
    }
};

} // namespace

TEST_CASE("the map from above follows the camera in steps", "[scene_renderer][cover]") {
    const core::Vec3 first = cover_center(std::nullopt, {3.2F, 40.0F, -6.9F});
    CHECK(first == core::Vec3{4.0F, 64.0F, -6.0F});
    // It stays for a camera within a step of it, also one that goes to and fro over a grid line.
    CHECK(cover_center(first, {5.9F, 100.0F, -4.1F}) == first);
    CHECK(cover_center(first, {4.99F, 2.0F, -6.99F}) == first);
    CHECK(cover_center(first, {6.1F, 2.0F, -6.0F}) == core::Vec3{6.0F, 64.0F, -6.0F});
    CHECK(cover_center(first, {4.0F, -1.0F, 900.0F}) == core::Vec3{4.0F, 0.0F, 900.0F});
    // A step is a whole number of texels at every quality.
    for (const QualityLevel level : kQualityLevels) {
        const float texel =
            kCoverExtent / static_cast<float>(quality_profile(level).particles.cover_size);
        CHECK(std::fmod(kCoverStep, texel) == 0.0F);
    }
}

TEST_CASE("the map's view and its record agree on places and heights", "[scene_renderer][cover]") {
    const core::Vec3 center{6.0F, 64.0F, -8.0F};
    const CoverParams params = make_cover_params(center, 1024);
    const core::Mat4 matrix = cover_view_projection(center);
    for (const core::Vec3 place :
         {core::Vec3{6.1F, 3.0F, -7.9F}, core::Vec3{-25.0F, -100.0F, 20.0F},
          core::Vec3{37.9F, 300.0F, -39.9F}}) {
        const glm::vec4 clip = matrix * glm::vec4(place, 1.0F);
        REQUIRE(clip.w == 1.0F);
        const std::optional<glm::uvec2> texel = cover_texel(params, {place.x, place.z});
        REQUIRE(texel.has_value());
        CHECK(static_cast<float>(texel->x) == std::floor((clip.x * 0.5F + 0.5F) * 1024.0F));
        CHECK(static_cast<float>(texel->y) == std::floor((clip.y * 0.5F + 0.5F) * 1024.0F));
        CHECK(clip.z > 0.0F);
        CHECK(clip.z < 1.0F);
        CHECK(cover_height(params, clip.z) == Approx(place.y).margin(1.0e-3F));
    }
    CHECK_FALSE(cover_texel(params, {38.1F, -8.0F}).has_value());
    CHECK_FALSE(cover_texel(params, {6.0F, std::numeric_limits<float>::quiet_NaN()}).has_value());
}

TEST_CASE("the map from above is drawn again only when it moves or its content changes",
          "[scene_renderer][cover]") {
    Fixture f;
    SceneRenderer renderer(f.device, Fixture::desc());
    CHECK(f.run(renderer) == 1);
    CHECK(renderer.cover_map().image.valid());

    // Time, wind, a turn, a short way, other amounts and what is far away change nothing.
    f.input.time_seconds = 3.0;
    f.vegetation.wind_velocity = {8.0F, 0.0F, 0.0F};
    f.input.camera.position.x += 1.5F;
    f.input.camera.target = {9.0F, 0.0F, 9.0F};
    f.particles.rain = 0.9F;
    f.draws[1] = box_at({600.0F, 0.0F, 0.0F});
    CHECK(f.run(renderer) == 0);
    CHECK(renderer.frame_stats().cover_active);
    CHECK(renderer.cover_map().image.valid());
    CHECK(renderer.cover_map().params.center[0] == 0.0F);

    SECTION("the camera goes a step further") {
        f.input.camera.position.x += 1.0F;
    }
    SECTION("an object near it moves") {
        f.draws[0] = box_at({5.0F, 1.0F, 0.0F});
    }
    SECTION("an object goes away") {
        f.input.draws = {};
    }
    SECTION("the plants change") {
        ++f.vegetation.revision;
    }
    SECTION("the ground changes") {
        f.chunks[0].lods[0].vertex_buffer = {.id = 999};
    }
    SECTION("the ground moves") {
        f.terrain.translation.y = 1.0F;
    }
    SECTION("the quality changes") {
        REQUIRE_FALSE(renderer.set_quality(quality_profile(QualityLevel::Low)).has_value());
    }
    CHECK(f.run(renderer) == 1);
    CHECK(f.run(renderer) == 0);
}

TEST_CASE("a pose draws the map from above again at most ten times per second",
          "[scene_renderer][cover][animation]") {
    Fixture f;
    SceneRenderer renderer(f.device, Fixture::desc());
    std::array joints{core::Mat4{1.0F}};
    const auto stream = [&] {
        return f.device.create_buffer({.size = 4096, .usage = rhi::BufferUsage::StorageBuffer});
    };
    const std::array skinned{SkinnedMesh{.key = 1,
                                         .position_buffer = stream(),
                                         .attribute_buffer = stream(),
                                         .weight_buffer = stream(),
                                         .vertex_count = 24,
                                         .joints = joints}};
    f.draws[0].skinned = 0;
    f.input.skinned = skinned;
    f.input.time_seconds = 5.0;
    CHECK(f.run(renderer) == 1);
    CHECK(f.run(renderer) == 0); // the same pose

    int drawn = 0;
    for (int frame = 1; frame <= 64; ++frame) { // a second
        f.input.time_seconds = 5.0 + (frame / 64.0);
        joints[0][3].y = static_cast<float>(frame);
        drawn += f.run(renderer);
    }
    CHECK(drawn <= 10);
    CHECK(drawn >= 8);

    // The pose it stops in is drawn too, and a change of anything else does not wait.
    f.input.time_seconds = 8.0;
    CHECK(f.run(renderer) == 1);
    f.input.time_seconds = 9.0;
    CHECK(f.run(renderer) == 0);
    joints[0][3].y = 1.0F;
    CHECK(f.run(renderer) == 1);
    joints[0][3].y = 2.0F;
    CHECK(f.run(renderer) == 0);
    f.draws[0].model = glm::translate(core::Mat4{1.0F}, {5.0F, 1.0F, 0.0F});
    CHECK(f.run(renderer) == 1);
    joints[0][3].y = 3.0F;
    f.input.time_seconds = 2.0; // the clock of another scene
    CHECK(f.run(renderer) == 1);

    // Far from the camera no pose matters.
    f.draws[0] = box_at({500.0F, 0.0F, 0.0F});
    f.draws[0].skinned = 0;
    CHECK(f.run(renderer) == 1);
    joints[0][3].y = 4.0F;
    f.input.time_seconds = 4.0;
    CHECK(f.run(renderer) == 0);
}

TEST_CASE("a cut-out surface in the map follows its material", "[scene_renderer][cover]") {
    Fixture f;
    f.draws[0].alpha_masked = true;
    SceneRenderer renderer(f.device, Fixture::desc());
    CHECK(f.run(renderer) == 1);
    CHECK(f.run(renderer) == 0);
    f.materials[0].alpha_cutoff = 0.9F;
    CHECK(f.run(renderer) == 1);
}

TEST_CASE("a frame that has no use for the map from above has none", "[scene_renderer][cover]") {
    Fixture f;
    SceneRenderer renderer(f.device, Fixture::desc());
    const std::size_t images = f.device.images_created();
    ViewDesc view;
    SECTION("only dust and pollen") {
        f.particles = {.dust = 1.0F, .pollen = 1.0F};
    }
    SECTION("no particles") {
        f.input.particles = nullptr;
    }
    SECTION("no place for it") {
        f.input.camera.position.x = std::numeric_limits<float>::quiet_NaN();
        f.input.draws = {};
        f.input.terrain = nullptr;
        f.input.vegetation = nullptr;
        f.input.shadows_enabled = false;
        f.input.particles = &f.particles;
        renderer.begin_frame(f.input);
        CHECK_FALSE(renderer.frame_stats().cover_active);
        CHECK(f.device.images_created() == images);
        return;
    }
    CHECK(f.run(renderer, view) == 0);
    CHECK_FALSE(renderer.frame_stats().cover_active);
    CHECK_FALSE(renderer.cover_map().image.valid());
    CHECK(renderer.cover_map().params.flags == 0);
    const VegetationParams params = test::SceneBlock(f.device, renderer).vegetation();
    CHECK(params.above_view == 0);

    // The first one brings the map, and the last one takes it away.
    f.particles = {.snow = 0.1F};
    f.input.particles = &f.particles;
    CHECK(f.run(renderer) == 1);
    f.particles.snow = 0.0F;
    CHECK(f.run(renderer) == 0);
    CHECK_FALSE(renderer.cover_map().image.valid());
    f.particles.leaves = 0.1F;
    CHECK(f.run(renderer) == 1);
}

TEST_CASE("the map from above takes the plants whatever their distance and shadows",
          "[scene_renderer][cover]") {
    Fixture f;
    SceneRenderer renderer(f.device, Fixture::desc());
    f.run(renderer);
    const VegetationParams params = test::SceneBlock(f.device, renderer).vegetation();
    REQUIRE(params.above_view == params.view_count - 1);
    VegetationTypeRecord type{};
    type.draw_distance = 10.0F;
    type.radius = 1.0F;
    CHECK(vegetation_visible(params, type, f.plants[0], params.above_view));
    CHECK_FALSE(vegetation_visible(params, type, f.plants[0], 0));
    CHECK_FALSE(
        vegetation_visible(params, type, {.position = {-9.0F, 0.0F, 40.0F}}, params.above_view));
    const VegetationDrawRecord record{};
    CHECK(plant_version_limit(params, record, f.plants[0], params.above_view) ==
          Approx(VegetationQuality{}.shadow_version_error_texels / 16.0F));

    // The next frame does not draw the map, and culls nothing for it.
    f.run(renderer);
    CHECK(test::SceneBlock(f.device, renderer).vegetation().above_view == 0);
}

TEST_CASE("the plants' buffer grows once for the map from above", "[scene_renderer][cover]") {
    Fixture f;
    SceneRenderer renderer(f.device, Fixture::desc());
    f.input.particles = nullptr;
    f.run(renderer);
    CHECK(renderer.frame_stats().vegetation_uploaded);
    f.input.particles = &f.particles;
    f.run(renderer);
    CHECK(renderer.frame_stats().vegetation_uploaded);
    f.input.camera.position.x += 10.0F;
    CHECK(f.run(renderer) == 1);
    CHECK_FALSE(renderer.frame_stats().vegetation_uploaded);

    // A device without memory for that keeps the plants in the scene, and tries once.
    ++f.vegetation.revision;
    f.device.fail_creation_at(f.device.buffers_created() + 1);
    const test::LogCapture log("SceneRenderer");
    CHECK(f.run(renderer) == 1);
    CHECK(renderer.frame_stats().vegetation_instances == 1);
    CHECK(test::SceneBlock(f.device, renderer).vegetation().above_view == 0);
    f.input.camera.position.x += 10.0F;
    CHECK(f.run(renderer) == 1);
    CHECK_FALSE(renderer.frame_stats().vegetation_uploaded);
    CHECK(log.count("The map from above and the spots' shadows have no plants") == 1);

    std::vector<std::uint32_t> bases;
    CHECK(build_vegetation_buffer(f.vegetation, bases, 1).total_size ==
          build_vegetation_buffer(f.vegetation, bases).total_size + sizeof(InstanceData));
}

TEST_CASE("the debug view shows the map from above in place of the scene",
          "[scene_renderer][cover]") {
    Fixture f;
    f.input.particles = nullptr;
    f.input.debug_cover = true;
    SceneRenderer renderer(f.device, Fixture::desc());
    CHECK(f.run(renderer) == 1);
    CHECK(f.passes("Map from above view") == 1);
    CHECK(f.passes("Post") == 0);
    // A view without prepasses has no map to show.
    CHECK(f.run(renderer, {.prepasses = false}) == 0);
    CHECK(f.passes("Post") == 1);
}

TEST_CASE("a map from above that the device refuses is reported once", "[scene_renderer][cover]") {
    Fixture f;
    SceneRenderer renderer(f.device, Fixture::desc());
    const test::LogCapture log("SceneRenderer");
    f.device.fail_image_at(1);
    renderer.begin_frame(f.input);
    CHECK_FALSE(renderer.frame_stats().cover_active);
    CHECK(f.run(renderer) == 0);
    CHECK(log.count("could not be created") == 1);
    REQUIRE_FALSE(renderer.set_quality(quality_profile(QualityLevel::Low)).has_value());
    CHECK(f.run(renderer) == 1);
}

TEST_CASE("open ground gets wet in the rain and dries more slowly", "[scene_renderer][cover]") {
    CHECK(settled_wetness(0.0F) == 0.0F);
    CHECK(settled_wetness(kSoakingRain / 2.0F) == Approx(0.5F));
    CHECK(settled_wetness(5.0F) == 1.0F);
    CHECK(settled_wetness(std::numeric_limits<float>::quiet_NaN()) == 0.0F);

    CHECK(next_wetness(0.0F, 1.0F, kWettingSeconds / 2.0) == Approx(0.5F));
    CHECK(next_wetness(0.0F, 0.5F, kWettingSeconds / 2.0) == Approx(0.25F));
    CHECK(next_wetness(0.9F, 1.0F, 100.0) == 1.0F);
    CHECK(next_wetness(1.0F, 0.0F, kDryingSeconds / 2.0) == Approx(0.5F));
    CHECK(next_wetness(1.0F, kSoakingRain / 2.0F, 1000.0) == Approx(0.5F));
    CHECK(next_wetness(0.4F, 0.0F, 1000.0) == 0.0F);
    CHECK(next_wetness(0.4F, 0.0F, -3.0) == 0.4F);
    float wetness = 0.0F;
    for (int i = 0; i < 120; ++i) {
        wetness = next_wetness(wetness, 0.6F, 1.0 / 60.0);
    }
    CHECK(wetness == Approx(next_wetness(0.0F, 0.6F, 2.0)));
}

TEST_CASE("the ground stays wet after the rain, with the map from above",
          "[scene_renderer][cover]") {
    Fixture f;
    SceneRenderer renderer(f.device, Fixture::desc());
    const auto record = [&] {
        const test::FrameBlock block(f.device, renderer);
        return f.device.read_record<CoverParams>(block.values().range("cover"));
    };
    // The scene begins in the rain.
    f.input.time_seconds = 10.0;
    CHECK(f.run(renderer) == 1);
    CHECK(record().wetness == 1.0F);
    CHECK(record().flags == gpu_layouts::kCoverReadable);

    f.particles.rain = 0.0F;
    f.input.time_seconds += kDryingSeconds / 4.0;
    f.run(renderer);
    CHECK(record().wetness == Approx(0.75F));
    CHECK(record().flags == gpu_layouts::kCoverReadable);

    SECTION("until it is dry") {
        f.input.time_seconds += kDryingSeconds;
    }
    SECTION("until another scene comes") {
        f.input.reset_fog_history = true;
    }
    SECTION("until nothing floats in the air of a new scene") {
        f.input.particles = nullptr;
        f.input.reset_fog_history = true;
    }
    f.run(renderer);
    CHECK(record().wetness == 0.0F);
    CHECK(record().flags == 0);
    CHECK_FALSE(renderer.frame_stats().cover_active);
    CHECK_FALSE(renderer.cover_map().image.valid());
}

TEST_CASE("without a map from above all the ground gets wet", "[scene_renderer][cover]") {
    Fixture f;
    SceneRenderer renderer(f.device, Fixture::desc());
    ViewDesc view;
    std::optional<test::LogCapture> log;
    SECTION("the device refuses it") {
        log.emplace("SceneRenderer");
        f.device.fail_image_at(1);
        renderer.begin_frame(f.input);
    }
    SECTION("the view draws none, and no frame did before") {
        view.prepasses = false;
    }
    CHECK(f.run(renderer, view) == 0);
    const test::FrameBlock block(f.device, renderer);
    const auto record = f.device.read_record<CoverParams>(block.values().range("cover"));
    CHECK(record.wetness == 1.0F);
    CHECK(record.flags == 0);
    CHECK_FALSE(block.image("cover_map").valid());
}
