// 0025:T004 and T005 (ADR-0058 Decision 6): which spots have a shadow map, what a map shows and
// when it is drawn again, and that a lit surface stays out of its own shadow for any cone.

#include <aurore/core/camera.hpp>
#include <aurore/core/math.hpp>
#include <aurore/lighting/light_data.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>
#include <aurore/scene_renderer/spot_shadow_logic.hpp>
#include <aurore/scene_renderer/vegetation_logic.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/vec4.hpp>
#include <limits>
#include <random>
#include <string>
#include <vector>

#include "counting_device.hpp"
#include "frame_block.hpp"
#include "log_capture.hpp"
#include "view_graph.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;
using Catch::Approx;

namespace {

lighting::LightData spot(core::Vec3 position, core::Vec3 direction, float outer_degrees,
                         float range = 20.0F) {
    lighting::LightData light;
    light.type = static_cast<std::uint32_t>(lighting::LightType::Spot);
    const core::Vec3 axis = glm::normalize(direction);
    for (int i = 0; i < 3; ++i) {
        light.position_or_direction[i] = position[i];
        light.direction[i] = axis[i];
        light.color[i] = 1.0F;
    }
    light.range = range;
    light.intensity = 5.0F;
    const lighting::SpotCone cone = lighting::spot_cone(0.5F * outer_degrees, outer_degrees);
    light.cone_scale = cone.scale;
    light.cone_offset = cone.offset;
    return light;
}

// A unit vector at a right angle to `axis`.
core::Vec3 beside(core::Vec3 axis) {
    return glm::normalize(glm::cross(axis, std::abs(axis.x) < 0.9F ? core::Vec3{1.0F, 0.0F, 0.0F}
                                                                   : core::Vec3{0.0F, 1.0F, 0.0F}));
}

std::vector<std::uint64_t> holders(const SpotShadowSlots& slots) {
    std::vector<std::uint64_t> keys;
    for (const auto& slot : slots) {
        if (slot.has_value()) {
            keys.push_back(*slot);
        }
    }
    std::ranges::sort(keys);
    return keys;
}

} // namespace

TEST_CASE("the nearest spots have the shadow maps, and the others are named nearest first",
          "[scene_renderer][shadows]") {
    const std::vector<SpotShadowCandidate> candidates{
        {.key = 1, .distance = 9.0F},  {.key = 2, .distance = 3.0F}, {.key = 3, .distance = 30.0F},
        {.key = 4, .distance = 12.0F}, {.key = 5, .distance = 1.0F}, {.key = 6, .distance = 5.0F}};
    const SpotShadowChoice choice = choose_spot_shadows(candidates, {});
    CHECK(holders(choice.slots) == std::vector<std::uint64_t>{1, 2, 5, 6});
    CHECK(choice.without == std::vector<std::uint64_t>{4, 3});

    const SpotShadowChoice few = choose_spot_shadows(std::span(candidates).first(2), {});
    CHECK(holders(few.slots) == std::vector<std::uint64_t>{1, 2});
    CHECK(few.without.empty());
    CHECK(holders(choose_spot_shadows({}, few.slots).slots).empty());
}

TEST_CASE("a spot keeps its shadow map, in its layer, until another is clearly nearer",
          "[scene_renderer][shadows]") {
    // Key 4 has the last map; key 5 passes it back and forth.
    const auto at = [](float fourth, float fifth) {
        return std::vector<SpotShadowCandidate>{{.key = 1, .distance = 1.0F},
                                                {.key = 2, .distance = 1.0F},
                                                {.key = 3, .distance = 1.0F},
                                                {.key = 4, .distance = fourth},
                                                {.key = 5, .distance = fifth}};
    };
    const SpotShadowSlots first = choose_spot_shadows(at(10.0F, 11.0F), {}).slots;
    CHECK(holders(first) == std::vector<std::uint64_t>{1, 2, 3, 4});
    SpotShadowSlots held = first;
    for (int frame = 0; frame < 20; ++frame) {
        held = choose_spot_shadows(at(10.0F, frame % 2 == 0 ? 9.0F : 11.0F), held).slots;
        CHECK(held == first);
    }

    // Clearly nearer: it takes the layer of the one it replaces, and keeps it in turn.
    held = choose_spot_shadows(at(10.0F, 7.0F), held).slots;
    CHECK(holders(held) == std::vector<std::uint64_t>{1, 2, 3, 5});
    for (std::size_t slot = 0; slot < held.size(); ++slot) {
        CHECK((held[slot] == first[slot] || first[slot] == 4U));
    }
    CHECK(choose_spot_shadows(at(8.0F, 9.0F), held).slots == held);
}

TEST_CASE("only a spot that gives light and has a cone casts a shadow",
          "[scene_renderer][shadows]") {
    const lighting::LightData usable = spot({0.0F, 5.0F, 0.0F}, {0.0F, -1.0F, 0.0F}, 60.0F);
    CHECK(casts_spot_shadow(usable));
    const auto changed = [&usable](auto change) {
        lighting::LightData light = usable;
        change(light);
        return casts_spot_shadow(light);
    };
    CHECK_FALSE(changed([](lighting::LightData& light) {
        light.type = static_cast<std::uint32_t>(lighting::LightType::Point);
    }));
    CHECK_FALSE(changed([](lighting::LightData& light) { light.intensity = 0.0F; }));
    CHECK_FALSE(changed([](lighting::LightData& light) { light.range = 0.0F; }));
    CHECK_FALSE(changed([](lighting::LightData& light) { light.cone_scale = 0.0F; }));
    CHECK_FALSE(changed([](lighting::LightData& light) {
        light.position_or_direction[1] = std::numeric_limits<float>::quiet_NaN();
    }));
}

TEST_CASE("a spot counts as in view when the camera may see what it lights",
          "[scene_renderer][shadows]") {
    const core::Camera camera{}; // at z = 3, looking down -z
    const auto seen = [&camera](const lighting::LightData& light) {
        return spot_in_view(light, camera.view_projection());
    };
    const core::Vec3 behind{0.0F, 0.0F, 13.0F};
    CHECK(seen(spot({0.0F, 0.0F, -5.0F}, {0.0F, -1.0F, 0.0F}, 40.0F)));
    CHECK(seen(spot(behind, {0.0F, 0.0F, -1.0F}, 40.0F))); // over the camera's shoulder
    CHECK_FALSE(seen(spot(behind, {0.0F, 0.0F, 1.0F}, 40.0F)));
    CHECK_FALSE(seen(spot(behind, {0.0F, 0.0F, -1.0F}, 40.0F, 5.0F))); // it ends before it
    CHECK_FALSE(seen(spot({60.0F, 0.0F, 0.0F}, {1.0F, 0.0F, 0.0F}, 40.0F)));
}

TEST_CASE("the map of a spot shows its whole cone, from close to the light to its range",
          "[scene_renderer][shadows]") {
    for (const float outer : {1.0F, 10.0F, 45.0F, 90.0F, 150.0F, 170.0F}) {
        for (const core::Vec3 axis :
             {core::Vec3{0.0F, -1.0F, 0.0F}, core::Vec3{0.0F, 1.0F, 0.0F},
              core::Vec3{1.0F, -2.0F, 0.5F}, core::Vec3{0.0F, 0.0F, -1.0F}}) {
            CAPTURE(outer, axis.x, axis.y, axis.z);
            const lighting::LightData light = spot({3.0F, 4.0F, 5.0F}, axis, outer);
            const SpotShadowData shadow = make_spot_shadow(light, 1024);
            const core::Mat4 matrix = glm::make_mat4(shadow.view_projection);
            const core::Vec3 apex{3.0F, 4.0F, 5.0F};
            const core::Vec3 along = glm::normalize(axis);
            const core::Vec3 u = beside(along);
            const core::Vec3 v = glm::cross(along, u);
            const float half = glm::radians(0.5F * outer);
            float widest = 0.0F;
            for (int step = 0; step < 16; ++step) {
                const float turn = glm::radians(22.5F * static_cast<float>(step));
                const core::Vec3 out = (u * std::cos(turn)) + (v * std::sin(turn));
                const core::Vec3 edge = (along * std::cos(half)) + (out * std::sin(half));
                const glm::vec4 clip = matrix * glm::vec4(apex + (edge * light.range), 1.0F);
                REQUIRE(clip.w > 0.0F);
                widest = std::max({widest, std::abs(clip.x / clip.w), std::abs(clip.y / clip.w)});
            }
            // The filter's texels fit between the cone and the map's edge.
            CHECK(widest < 1.0F - (2.0F * 1.5F / 1024.0F));
            CHECK(widest > 0.9F);
            const auto depth = [&](float distance) {
                const glm::vec4 clip = matrix * glm::vec4(apex + (along * distance), 1.0F);
                return clip.z / clip.w;
            };
            CHECK(depth(0.06F) > 0.0F);
            CHECK(depth(1.0F) < depth(2.0F));
            CHECK(depth(light.range) < 1.0F);
        }
    }
}

TEST_CASE("no cone and no slope puts a lit surface in its own shadow",
          "[scene_renderer][shadows]") {
    std::mt19937 random(25);
    std::uniform_real_distribution<float> unit(0.0F, 1.0F);
    int compared = 0;
    for (const float outer : {1.0F, 10.0F, 45.0F, 90.0F, 120.0F, 150.0F, 170.0F}) {
        const lighting::LightData light = spot({0.0F, 0.0F, 0.0F}, {0.0F, 0.0F, -1.0F}, outer);
        const SpotShadowData shadow = make_spot_shadow(light, 1024);
        const float side = std::tan(glm::radians(0.5F * outer));
        for (int sample = 0; sample < 400; ++sample) {
            // The light looks down -z: a place is its slope sideways times its depth.
            const float turn = 6.2831853F * unit(random);
            const float way = side * std::sqrt(unit(random));
            const core::Vec3 ray{way * std::cos(turn), way * std::sin(turn), -1.0F};
            const float depth = 0.2F + (unit(random) * 15.0F);
            const core::Vec3 place = ray * depth;
            const core::Vec3 normal = glm::normalize(
                core::Vec3{unit(random) - 0.5F, unit(random) - 0.5F, unit(random) - 0.5F});
            if (glm::dot(normal, -glm::normalize(ray)) < 0.02F) {
                continue; // its light is as good as nothing
            }
            const core::Vec3 moved =
                place + (normal * spot_shadow_offset(shadow, depth, -normal.z));
            if (moved.z > -0.01F) {
                continue; // past the light
            }
            const core::Vec3 centre = moved / -moved.z;
            for (int y = -2; y <= 2; ++y) {
                for (int x = -2; x <= 2; ++x) {
                    const core::Vec3 texel = centre + (core::Vec3{x, y, 0} * shadow.texel_size);
                    const float facing = glm::dot(normal, texel);
                    if (facing >= 0.0F) {
                        continue; // the map does not see the plane there
                    }
                    const float drawn = glm::dot(normal, place) / facing; // the depth in the map
                    CAPTURE(outer, depth, normal.x, normal.y, normal.z, x, y);
                    REQUIRE(-moved.z <= drawn * (1.0F + 1.0e-6F));
                    ++compared;
                }
            }
        }
    }
    CHECK(compared > 10000);
}

TEST_CASE("the shadow of a spot starts close to the foot of what casts it",
          "[scene_renderer][shadows]") {
    // The ground 5 m under a light that shines at 45 degrees: a caster lower than the offset is
    // lost, so it stays below the height of a shoe for the cones in use.
    const auto height = [](float outer) {
        const lighting::LightData light = spot({0.0F, 5.0F, 0.0F}, {1.0F, -1.0F, 0.0F}, outer);
        const float along = 5.0F * std::sqrt(2.0F);
        return spot_shadow_offset(make_spot_shadow(light, 1024), along, -std::sqrt(0.5F));
    };
    CHECK(height(10.0F) < 0.005F);
    CHECK(height(45.0F) < 0.02F);
    CHECK(height(90.0F) < 0.04F);
    CHECK(height(150.0F) < 0.15F);
}

TEST_CASE("cull_draws keeps for each spot the casters inside its map",
          "[scene_renderer][culling][shadows]") {
    const core::Camera camera{}; // at z = 3, looking down -z
    const auto box_at = [](core::Vec3 position) {
        Draw draw{};
        draw.model = glm::translate(core::Mat4{1.0F}, position);
        draw.bounds = {.min = core::Vec3{-0.5F}, .max = core::Vec3{0.5F}, .valid = true};
        return draw;
    };
    std::vector<Draw> draws{box_at({0.0F, 0.0F, 0.0F}), box_at({0.0F, 0.0F, 20.0F}),
                            box_at({0.0F, 6.0F, 20.0F}), box_at({0.0F, 0.0F, 0.0F})};
    draws.back().casts_shadow = false;
    SpotViews spots;
    // Behind the camera, over the second box and under the third.
    spots[2] =
        glm::make_mat4(make_spot_shadow(spot({0.0F, 4.0F, 20.0F}, {0.0F, -1.0F, 0.0F}, 60.0F), 1024)
                           .view_projection);
    const DrawCulling culling = cull_draws(draws, camera, {}, spots);
    CHECK(culling.views == std::vector<std::uint32_t>{kCameraView, cascade_view(kFirstSpotView + 2),
                                                      0U, kCameraView});
    CHECK(culling.shadow_drawn == 1);
    CHECK(culling.shadow_culled == 2);
}

namespace {

// A spot 6 m over the ground that shines on a box, a plant and a chunk of terrain, and a box behind
// it that it does not reach.
struct Yard {
    test::CountingDevice device;
    std::vector<lighting::LightData> lights{spot({0.0F, 6.0F, 0.0F}, {0.0F, -1.0F, 0.0F}, 60.0F)};
    std::vector<SpotShadowRequest> requests{{.light = 0, .key = 7}};
    std::vector<Draw> draws{box({0.0F, 1.0F, 0.0F}), box({0.0F, 1.0F, 30.0F})};
    std::vector<VegetationTypeInput> types{{.draw_distance = 3.0F, .draw_count = 1}};
    std::vector<VegetationDrawInput> parts{{.position_buffer = {.id = 101},
                                            .attribute_buffer = {.id = 102},
                                            .index_buffer = {.id = 103},
                                            .index_count = 6,
                                            .radius = 1.0F}};
    std::vector<VegetationInstance> plants{{.position = {1.0F, 0.0F, 0.0F}}};
    VegetationInput vegetation;
    std::vector<TerrainChunk> chunks{TerrainChunk{}};
    TerrainInput terrain;
    std::vector<gpu_layouts::MaterialParams> materials{1};
    FrameInput input;

    Yard() {
        device.enable_frames(true);
        std::uint64_t id = 301;
        for (TerrainLodMesh& lod : chunks[0].lods) {
            lod = {.vertex_buffer = {.id = id++}, .attribute_buffer = {.id = id++}};
        }
        chunks[0].bounds_min = {-8.0F, -1.0F, -8.0F};
        chunks[0].bounds_max = {8.0F, 0.0F, 8.0F};
        terrain.chunks = chunks;
        for (std::size_t lod = 0; lod < kTerrainLodLevels; ++lod) {
            terrain.index_buffers.at(lod) = {.id = 401 + lod};
            terrain.index_counts.at(lod) = 96;
        }
        vegetation = {.types = types, .draws = parts, .instances = plants, .revision = 1};
        input.camera.position = {0.0F, 2.0F, 9.0F};
        input.render_width = 64;
        input.render_height = 64;
        input.lights = lights;
        input.spot_shadows = requests;
        input.draws = draws;
        input.materials = materials;
        input.terrain = &terrain;
        input.vegetation = &vegetation;
    }

    static Draw box(core::Vec3 place) {
        Draw draw;
        draw.position_buffer = {.id = 201};
        draw.attribute_buffer = {.id = 202};
        draw.index_buffer = {.id = 203};
        draw.index_count = 36;
        draw.bounds = {.min = core::Vec3{-0.5F}, .max = core::Vec3{0.5F}, .valid = true};
        draw.model = glm::translate(core::Mat4{1.0F}, place);
        return draw;
    }
    static SceneRendererDesc desc() {
        SceneRendererDesc desc;
        desc.color_format = rhi::Format::R8G8B8A8_SRGB;
        desc.light_culling = true;
        return desc;
    }
    // Records a frame and returns the maps that it draws, the cleared ones too.
    std::vector<std::string> run(SceneRenderer& renderer) {
        test::ViewGraph graph(device);
        renderer.begin_frame(input);
        REQUIRE(device.render_frame([&](rhi::CommandList& cmd) { graph.record(renderer, cmd); }));
        std::vector<std::string> maps;
        for (const rhi::GpuPassTiming& timing : device.last_frame().timings) {
            if (timing.name.starts_with("Spot shadow")) {
                maps.push_back(timing.name);
            }
        }
        return maps;
    }
};

const std::vector<std::string> kFirstMap{"Spot shadow 0"};

} // namespace

TEST_CASE("the map of a spot is drawn again only when its light or what it shines on changes",
          "[scene_renderer][shadows]") {
    Yard yard;
    SceneRenderer renderer(yard.device, Yard::desc());
    CHECK(yard.run(renderer).size() == kSpotShadowCount); // a new map: every layer
    CHECK(renderer.frame_stats().spot_shadows_drawn == 1);

    // Time, wind, the camera, the light's own strength and what is beside the cone change nothing,
    // and the surfaces go on reading the map.
    yard.input.time_seconds = 3.0;
    yard.vegetation.wind_velocity = {8.0F, 0.0F, 0.0F};
    yard.input.camera.position = {4.0F, 3.0F, 7.0F};
    yard.lights[0].intensity = 2.0F;
    yard.draws[1] = Yard::box({3.0F, 1.0F, 30.0F});
    CHECK(yard.run(renderer).empty());
    CHECK(renderer.frame_stats().spot_shadows == 1);
    CHECK(renderer.frame_stats().spot_shadows_drawn == 0);

    SECTION("the light moves") {
        yard.lights[0].position_or_direction[0] = 0.5F;
    }
    SECTION("the cone widens") {
        const lighting::SpotCone cone = lighting::spot_cone(30.0F, 70.0F);
        yard.lights[0].cone_scale = cone.scale;
        yard.lights[0].cone_offset = cone.offset;
    }
    SECTION("an object in the light moves") {
        yard.draws[0] = Yard::box({0.1F, 1.0F, 0.0F});
    }
    SECTION("an object comes into the light") {
        yard.draws[1] = Yard::box({1.0F, 1.0F, 1.0F});
    }
    SECTION("an object goes away") {
        yard.input.draws = {};
    }
    SECTION("the plants change") {
        ++yard.vegetation.revision;
    }
    SECTION("the ground changes") {
        yard.chunks[0].lods[0].vertex_buffer = {.id = 999};
    }
    SECTION("the ground stops casting shadows") {
        yard.terrain.casts_shadow = false;
    }
    SECTION("a cut-out material changes") {
        yard.draws[0].alpha_masked = true;
        CHECK(yard.run(renderer) == kFirstMap);
        yard.materials[0].alpha_cutoff = 0.9F;
    }
    CHECK(yard.run(renderer) == kFirstMap);
    CHECK(yard.run(renderer).empty());
}

TEST_CASE("a character that moves in the light of a spot has the map drawn again, and no other",
          "[scene_renderer][shadows][animation]") {
    Yard yard;
    yard.lights.push_back(spot({0.0F, 6.0F, -12.0F}, {0.0F, -1.0F, 0.0F}, 60.0F));
    yard.requests.push_back({.light = 1, .key = 8});
    yard.input.lights = yard.lights;
    yard.input.spot_shadows = yard.requests;
    std::array joints{core::Mat4{1.0F}};
    const auto stream = [&] {
        return yard.device.create_buffer({.size = 4096, .usage = rhi::BufferUsage::StorageBuffer});
    };
    const std::array skinned{SkinnedMesh{.key = 1,
                                         .position_buffer = stream(),
                                         .attribute_buffer = stream(),
                                         .weight_buffer = stream(),
                                         .vertex_count = 24,
                                         .joints = joints}};
    yard.draws[0].skinned = 0;
    yard.input.skinned = skinned;
    SceneRenderer renderer(yard.device, Yard::desc());
    CHECK(yard.run(renderer).size() == kSpotShadowCount);
    CHECK(renderer.frame_stats().spot_shadows_drawn == 2);
    CHECK(yard.run(renderer).empty());
    for (int frame = 1; frame <= 3; ++frame) { // every frame, unlike the map from above
        joints[0][3].y = static_cast<float>(frame);
        CHECK(yard.run(renderer) == kFirstMap);
    }
    CHECK(yard.run(renderer).empty());
}

TEST_CASE("a camera that changes the shape of the terrain in the light has the map drawn again",
          "[scene_renderer][shadows][terrain]") {
    Yard yard;
    // A chunk is at level 0 up to 2.25 times its diagonal of 22.6 m, and begins to move toward
    // level 1 at three quarters of that way.
    yard.input.camera.far_plane = 1000.0F;
    SceneRenderer renderer(yard.device, Yard::desc());
    static_cast<void>(yard.run(renderer));
    yard.input.camera.position.z = 14.0F;
    CHECK(yard.run(renderer).empty());
    for (const float away : {40.0F, 41.0F, 80.0F}) { // it moves, on, and at level 1
        yard.input.camera.position.z = away;
        CHECK(yard.run(renderer) == kFirstMap);
        CHECK(yard.run(renderer).empty());
    }
}

TEST_CASE("the maps of the spots have the size of the quality",
          "[scene_renderer][shadows][quality]") {
    Yard yard;
    SceneRenderer renderer(yard.device, Yard::desc());
    static_cast<void>(yard.run(renderer));
    for (const auto& [level, size] :
         {std::pair{QualityLevel::Low, 512U}, std::pair{QualityLevel::Medium, 1024U},
          std::pair{QualityLevel::High, 1024U}, std::pair{QualityLevel::Ultra, 2048U}}) {
        CAPTURE(quality_level_name(level));
        const QualityProfile profile = quality_profile(level);
        REQUIRE_FALSE(renderer.set_quality(profile).has_value());
        CHECK_FALSE(yard.run(renderer).empty());
        CHECK(yard.run(renderer).empty());
        const test::FrameBlock block(yard.device, renderer);
        const auto* const map = yard.device.image_desc(block.values().sampled("spot_shadow_map"));
        REQUIRE(map != nullptr);
        CHECK(map->width == size);
        CHECK(spot_shadow_map_bytes(profile.shadows) == std::uint64_t{size} * size * 4 * 4);
    }
}

TEST_CASE("the plants cast their shadow from a spot at any distance from the camera",
          "[scene_renderer][shadows][vegetation]") {
    Yard yard;
    SceneRenderer renderer(yard.device, Yard::desc());
    static_cast<void>(yard.run(renderer));
    const VegetationParams params = test::SceneBlock(yard.device, renderer).vegetation();
    REQUIRE(params.first_spot_view == params.view_count - 1);
    CHECK(params.above_view == 0);
    VegetationTypeRecord type{};
    type.draw_distance = 3.0F;
    type.cast_shadows = 1;
    type.radius = 0.5F;
    const auto seen = [&](core::Vec3 place) {
        return vegetation_visible(params, type, {.position = {place.x, place.y, place.z}},
                                  params.first_spot_view);
    };
    CHECK(seen({1.0F, 0.0F, 0.0F}));
    CHECK_FALSE(vegetation_visible(params, type, yard.plants[0], 0)); // too far for the camera
    CHECK_FALSE(seen({9.0F, 0.0F, 0.0F}));                            // beside the cone
    CHECK_FALSE(seen({0.0F, 8.0F, 0.0F}));                            // behind the light
    CHECK_FALSE(seen({0.0F, -20.0F, 0.0F}));                          // past its range
    type.cast_shadows = 0;
    CHECK_FALSE(seen({1.0F, 0.0F, 0.0F}));

    // The error of a simplified part is a number of texels at its nearest place: 5 m from the
    // light.
    VegetationDrawRecord record{};
    record.sphere[3] = 1.0F;
    const SpotShadowData shadow = make_spot_shadow(yard.lights[0], 1024);
    CHECK(plant_version_limit(params, record, yard.plants[0], params.first_spot_view) ==
          Approx(VegetationQuality{}.shadow_version_error_texels * shadow.texel_size * 5.0F));

    // A frame that does not draw the map culls nothing for it.
    static_cast<void>(yard.run(renderer));
    const VegetationParams at_rest = test::SceneBlock(yard.device, renderer).vegetation();
    CHECK(at_rest.first_spot_view == 0);
    CHECK(at_rest.view_count == params.view_count - 1);
}

TEST_CASE("the plants' buffer grows for the maps of the spots, and a device may refuse it",
          "[scene_renderer][shadows][vegetation]") {
    Yard yard;
    SceneRenderer renderer(yard.device, Yard::desc());
    yard.input.spot_shadows = {};
    static_cast<void>(yard.run(renderer));
    yard.input.spot_shadows = yard.requests;
    static_cast<void>(yard.run(renderer));
    CHECK(renderer.frame_stats().vegetation_uploaded);
    yard.lights[0].position_or_direction[0] = 0.5F;
    CHECK(yard.run(renderer) == kFirstMap);
    CHECK_FALSE(renderer.frame_stats().vegetation_uploaded);

    // Without memory for it the plants stay in the scene and the box casts its shadow; one try.
    ++yard.vegetation.revision;
    yard.device.fail_creation_at(yard.device.buffers_created() + 1);
    const test::LogCapture log("SceneRenderer");
    CHECK(yard.run(renderer) == kFirstMap);
    CHECK(renderer.frame_stats().vegetation_instances == 1);
    CHECK(test::SceneBlock(yard.device, renderer).vegetation().first_spot_view == 0);
    yard.lights[0].position_or_direction[0] = 0.0F;
    CHECK(yard.run(renderer) == kFirstMap);
    CHECK_FALSE(renderer.frame_stats().vegetation_uploaded);
    CHECK(log.count("the spots' shadows have no plants") == 1);
}
