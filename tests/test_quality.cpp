#include <aurore/scene_renderer/quality.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>
#include <aurore/shadows/cascade_math.hpp>

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "../editor/command_registry.hpp"
#include "../editor/session_commands.hpp"
#include "../editor/user_settings.hpp"
#include "../engine/scene_renderer/src/features/sky_environment_feature.hpp"
#include "counting_device.hpp"
#include "frame_block.hpp"
#include "view_graph.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;
using Catch::Approx;

namespace {

constexpr std::uint64_t kGibibyte = std::uint64_t{1} << 30U;

// A renderer drawing 64 x 36 frames with a sun, a sky and a fog.
struct Scene {
    test::CountingDevice device;
    SceneRenderer renderer{device, [] {
                               SceneRendererDesc desc;
                               desc.color_format = rhi::Format::R8G8B8A8_SRGB;
                               return desc;
                           }()};
    test::ViewGraph view{device};
    lighting::LightData sun{};
    lighting::AtmosphereSettings atmosphere{};
    lighting::FogSettings fog{};

    Scene() {
        device.enable_frames(true);
        sun.type = static_cast<std::uint32_t>(lighting::LightType::Directional);
        sun.position_or_direction[1] = -1.0F;
        sun.intensity = 3.0F;
    }

    const test::CountingDevice::FrameCommandList& draw() {
        FrameInput input;
        input.render_width = 64;
        input.render_height = 36;
        input.lights = std::span(&sun, 1);
        input.atmosphere = &atmosphere;
        input.fog = &fog;
        renderer.begin_frame(input);
        REQUIRE(device.render_frame([&](rhi::CommandList& cmd) { view.record(renderer, cmd); }));
        return device.last_frame();
    }
    [[nodiscard]] rhi::ImageHandle shadow_map() {
        return test::FrameBlock(device, renderer).values().sampled("shadow_map");
    }
    [[nodiscard]] rhi::ImageHandle fog_volume() {
        return test::FrameBlock(device, renderer).values().sampled("fog_volume");
    }
    [[nodiscard]] rhi::ImageHandle sky_view() {
        return test::FrameBlock(device, renderer).values().sampled("atmosphere_sky_view");
    }
};

std::size_t shadow_passes(const test::CountingDevice::FrameCommandList& frame) {
    return static_cast<std::size_t>(
        std::ranges::count_if(frame.timings, [](const rhi::GpuPassTiming& timing) {
            return timing.name.starts_with("Shadow cascade");
        }));
}

} // namespace

TEST_CASE("the quality levels have names and grow from low to ultra", "[scene_renderer][quality]") {
    for (const QualityLevel level : kQualityLevels) {
        CHECK(quality_level_named(quality_level_name(level)) == level);
    }
    CHECK_FALSE(quality_level_named("epic").has_value());
    CHECK_FALSE(quality_level_named("").has_value());

    // High is what the renderer did before it had levels.
    const QualityProfile high = quality_profile(QualityLevel::High);
    CHECK(high == QualityProfile{});
    CHECK(high.shadows.cascades == 4);
    CHECK(high.shadows.map_size == 2048);
    CHECK(high.fog.tile_size == 8);
    CHECK(high.fog.slices == 128);
    CHECK(high.clouds.every_pixel);
    CHECK(high.sky.view_width == 192);
    CHECK(high.sky.view_height == 108);

    for (std::size_t i = 0; i < kQualityLevels.size(); ++i) {
        const QualityProfile profile = quality_profile(kQualityLevels[i]);
        CHECK(profile.shadows.cascades >= 1);
        CHECK(profile.shadows.cascades <= shadows::kCascadeCount);
        CHECK(profile.fog.slices % 4 == 0); // the injection's groups
        CHECK(profile.terrain.lod_distance_scale >= 1.0F);
        CHECK(profile.terrain.finest_lod < kTerrainLodLevels);
        CHECK(profile.grass.density_scale <= 1.0F);
        if (i > 0) {
            const QualityProfile lower = quality_profile(kQualityLevels[i - 1]);
            CHECK(shadow_map_bytes(profile.shadows) > shadow_map_bytes(lower.shadows));
            CHECK(spot_shadow_map_bytes(profile.shadows) >= spot_shadow_map_bytes(lower.shadows));
            CHECK(fog_volume_bytes(profile.fog, 3840, 2160) >
                  fog_volume_bytes(lower.fog, 3840, 2160));
            CHECK(profile.clouds.every_pixel >= lower.clouds.every_pixel);
            CHECK(profile.clouds.step_scale <= lower.clouds.step_scale);
            CHECK(profile.clouds.max_steps > lower.clouds.max_steps);
            CHECK(profile.clouds.light_steps > lower.clouds.light_steps);
            CHECK(profile.sky.view_width > lower.sky.view_width);
            CHECK(profile.vegetation.distance_scale > lower.vegetation.distance_scale);
            CHECK(profile.vegetation.version_error_pixels < lower.vegetation.version_error_pixels);
            CHECK(profile.vegetation.shadow_version_error_texels <=
                  lower.vegetation.shadow_version_error_texels);
            CHECK(profile.grass.distance_scale > lower.grass.distance_scale);
            CHECK(profile.particles.dust_slots > lower.particles.dust_slots);
            CHECK(profile.particles.pollen_slots > lower.particles.pollen_slots);
            CHECK(profile.particles.leaf_slots > lower.particles.leaf_slots);
            CHECK(profile.particles.rain_slots > lower.particles.rain_slots);
            CHECK(profile.particles.snow_slots > lower.particles.snow_slots);
            CHECK(profile.particles.cover_size >= lower.particles.cover_size);
            CHECK(profile.residency.memory_bytes > lower.residency.memory_bytes);
            CHECK(profile.residency.texture_slots > lower.residency.texture_slots);
            CHECK(profile.residency.upload_bytes_per_frame >=
                  lower.residency.upload_bytes_per_frame);
        }
    }
    // Three RGBA16F volumes of 480 x 270 x 128.
    CHECK(fog_volume_bytes(high.fog, 3840, 2160) == std::uint64_t{3} * 480 * 270 * 128 * 8);
    CHECK(shadow_map_bytes(high.shadows) == std::uint64_t{2048} * 2048 * 4 * 4);
}

TEST_CASE("the default level follows the memory budget", "[scene_renderer][quality]") {
    rhi::DeviceCapabilities discrete;
    rhi::DeviceCapabilities unified;
    unified.unified_memory = true;
    const auto level = [](const rhi::DeviceCapabilities& capabilities, std::uint64_t gibibytes) {
        return default_quality_level(capabilities, {.budget_bytes = gibibytes * kGibibyte});
    };
    CHECK(level(discrete, 24) == QualityLevel::High);
    CHECK(level(discrete, 6) == QualityLevel::High);
    CHECK(level(discrete, 5) == QualityLevel::Medium);
    CHECK(level(discrete, 2) == QualityLevel::Low);
    CHECK(level(unified, 24) == QualityLevel::High);
    CHECK(level(unified, 11) == QualityLevel::High); // a Mac with 16 GB
    CHECK(level(unified, 10) == QualityLevel::High);
    CHECK(level(unified, 9) == QualityLevel::Medium);
    CHECK(level(unified, 5) == QualityLevel::Low);     // a Mac with 8 GB
    CHECK(level(discrete, 0) == QualityLevel::Medium); // unknown
}

TEST_CASE("fewer cascades cover the same range", "[scene_renderer][quality]") {
    const core::Camera camera{};
    const core::Vec3 sun{0.3F, -1.0F, 0.2F};
    const ShadowQuality quality{.cascades = 3, .map_size = 1024};
    const auto cascades = fit_shadow_cascades(camera, sun, 80.0F, quality);
    CHECK(cascades[2].far_split_depth == Approx(80.0F));
    for (std::size_t i = 0; i < 3; ++i) {
        CHECK(cascades[i].far_split_depth > (i == 0 ? 0.0F : cascades[i - 1].far_split_depth));
        CHECK(cascades[i].texel_uv_size == 1.0F / 1024.0F);
    }
    // The shaders read the range's end from the last record.
    CHECK(cascades[3].far_split_depth == cascades[2].far_split_depth);
    CHECK(std::ranges::equal(cascades[3].view_projection, cascades[2].view_projection));

    // As many as before, as before.
    const auto four = fit_shadow_cascades(camera, sun, 80.0F);
    const auto splits = shadows::compute_cascade_splits<4>(0.1F, 80.0F, kCascadeSplitLambda);
    for (std::size_t i = 0; i < 4; ++i) {
        // Optimized builds may round the last bit differently here than in the library.
        CHECK(four[i].far_split_depth == Approx(splits[i]).epsilon(1e-6));
        CHECK(four[i].texel_uv_size == 1.0F / 2048.0F);
    }
}

TEST_CASE("every quality keeps the casters of the default one", "[scene_renderer][quality]") {
    // A low sun and a tall far wall: a shorter range must not let light through it.
    core::Camera camera;
    camera.position = {0.0F, 2.0F, 0.0F};
    camera.far_plane = 1000.0F;
    const core::Vec3 forward{0.0F, 0.0F, -1.0F};
    camera.target = camera.position + forward;
    for (const core::Vec3 sun : {core::Vec3{0.0F, -0.05F, 1.0F}, core::Vec3{0.2F, -0.1F, -1.0F},
                                 core::Vec3{1.0F, -0.3F, 0.1F}, core::Vec3{0.0F, -1.0F, 0.0F}}) {
        const core::Vec3 light = core::normalize(sun);
        const auto high = fit_shadow_cascades(camera, sun, 200.0F);
        const auto depth_in = [&](const auto& cascades, float view_depth, const core::Vec3& point) {
            const auto cascade = std::ranges::find_if(
                cascades, [&](const auto& c) { return view_depth <= c.far_split_depth; });
            REQUIRE(cascade != cascades.end());
            const auto& m = cascade->view_projection;
            return m[2] * point.x + m[6] * point.y + m[10] * point.z + m[14];
        };
        for (const QualityLevel level : kQualityLevels) {
            const ShadowQuality quality = quality_profile(level).shadows;
            const auto cascades = fit_shadow_cascades(camera, sun, 200.0F, quality);
            for (int i = 0; i < 20; ++i) {
                const float depth = std::pow(1.3F, static_cast<float>(i));
                if (depth >= 190.0F * quality.distance_scale) {
                    break;
                }
                const core::Vec3 receiver = camera.position + forward * depth;
                CHECK(depth_in(cascades, depth, receiver) <= 1.0F);
                for (int j = 0; j < 15; ++j) {
                    const float back = std::pow(1.5F, static_cast<float>(j));
                    const core::Vec3 caster = receiver - light * back;
                    if (depth_in(high, depth, caster) >= 1e-4F) {
                        CHECK(depth_in(cascades, depth, caster) >= 0.0F);
                    }
                }
            }
        }
    }
}

TEST_CASE("a quality switch replaces what the profile sizes", "[scene_renderer][quality]") {
    Scene scene;
    static_cast<void>(scene.draw());
    CHECK(shadow_passes(scene.draw()) == 4);
    const rhi::ImageHandle old_map = scene.shadow_map();
    const rhi::ImageHandle old_fog = scene.fog_volume();
    const rhi::ImageHandle old_sky = scene.sky_view();
    REQUIRE(scene.device.image_desc(old_map) != nullptr);
    REQUIRE(scene.device.sampled_image_desc(old_fog) != nullptr);
    CHECK(scene.renderer.frame_stats().sky_environment_active);

    const QualityProfile low = quality_profile(QualityLevel::Low);
    CHECK_FALSE(scene.renderer.set_quality(low).has_value());
    CHECK(scene.renderer.quality() == low);
    CHECK(scene.device.image_desc(old_map) == nullptr);
    CHECK(scene.device.sampled_image_desc(old_fog) == nullptr);
    CHECK(scene.device.sampled_image_desc(old_sky) == nullptr);

    // The next frame draws three cascades into the new map and starts the fog again; the sky's
    // environment stays until the new sky view has been written.
    const auto& switched = scene.draw();
    CHECK(shadow_passes(switched) == 3);
    CHECK_FALSE(scene.renderer.frame_stats().fog_history_used);
    CHECK_FALSE(scene.renderer.frame_stats().fog_volume_bound);
    CHECK(scene.renderer.frame_stats().sky_environment_active);
    CHECK_FALSE(scene.renderer.frame_stats().sky_environment_rebuilt);
    const auto* map = scene.device.image_desc(scene.shadow_map());
    REQUIRE(map != nullptr);
    CHECK(map->width == 1024);
    CHECK(map->array_layers == 3);

    static_cast<void>(scene.draw());
    // Rebuilt a step per frame, then swapped (0045:T008).
    for (std::uint32_t frame = 0; frame < kSkyEnvironmentSteps; ++frame) {
        CHECK_FALSE(scene.renderer.frame_stats().sky_environment_rebuilt);
        static_cast<void>(scene.draw());
    }
    CHECK(scene.renderer.frame_stats().sky_environment_rebuilt);
    const auto* fog = scene.device.sampled_image_desc(scene.fog_volume());
    REQUIRE(fog != nullptr);
    CHECK(fog->width == 4);
    CHECK(fog->height == 3);
    CHECK(fog->depth == 64);
    const auto* sky = scene.device.sampled_image_desc(scene.sky_view());
    REQUIRE(sky != nullptr);
    CHECK(sky->width == 96);
    CHECK(sky->height == 54);
    CHECK(scene.device
              .read_record<lighting::FogParams>(
                  test::FrameBlock(scene.device, scene.renderer).values().range("fog"))
              .slice_count == 64);

    // The same profile again costs nothing.
    const std::size_t attempts = scene.device.sampled_image_attempts();
    const std::size_t images = scene.device.images_created();
    CHECK_FALSE(scene.renderer.set_quality(low).has_value());
    CHECK(scene.device.sampled_image_attempts() == attempts);
    CHECK(scene.device.images_created() == images);
}

TEST_CASE("a refused quality switch keeps the previous profile and its resources",
          "[scene_renderer][quality]") {
    Scene scene;
    static_cast<void>(scene.draw());
    static_cast<void>(scene.draw());
    const rhi::ImageHandle map = scene.shadow_map();
    const rhi::ImageHandle fog = scene.fog_volume();
    const rhi::ImageHandle sky = scene.sky_view();
    const QualityProfile before = scene.renderer.quality();

    SECTION("the shadow map, the first one") {
        scene.device.fail_image_at(1);
        CHECK(scene.renderer.set_quality(quality_profile(QualityLevel::Ultra)).has_value());
    }
    SECTION("the second fog volume") {
        scene.device.fail_sampled_image_at(2);
        CHECK(scene.renderer.set_quality(quality_profile(QualityLevel::Ultra)).has_value());
    }
    SECTION("the sky view, the last one") {
        scene.device.fail_sampled_image_at(4);
        CHECK(scene.renderer.set_quality(quality_profile(QualityLevel::Ultra)).has_value());
    }
    SECTION("not enough memory: nothing is tried") {
        scene.device.budget = {.usage_bytes = 900U << 20U, .budget_bytes = 1000U << 20U};
        const std::size_t images = scene.device.images_created();
        CHECK(scene.renderer.set_quality(quality_profile(QualityLevel::Ultra)).has_value());
        CHECK(scene.device.images_created() == images);
        // A smaller profile is taken even past the budget.
        scene.device.budget.usage_bytes = 1100U << 20U;
        CHECK_FALSE(scene.renderer.set_quality(quality_profile(QualityLevel::Low)).has_value());
        return;
    }
    CHECK(scene.renderer.quality() == before);
    const auto& after = scene.draw();
    CHECK(shadow_passes(after) == 4);
    CHECK(scene.renderer.frame_stats().fog_history_used);
    CHECK(scene.shadow_map() == map);
    CHECK(scene.fog_volume() == fog);
    CHECK(scene.sky_view() == sky);

    // Asked again, it applies.
    CHECK_FALSE(scene.renderer.set_quality(quality_profile(QualityLevel::Ultra)).has_value());
    static_cast<void>(scene.draw());
    CHECK(scene.device.image_desc(scene.shadow_map())->width == 4096);
}

TEST_CASE("the plants' draw distance follows the quality", "[scene_renderer][quality]") {
    VegetationTypeRecord type{};
    type.draw_distance = 50.0F;
    type.radius = 1.0F;
    VegetationInstance plant{};
    plant.position[2] = -40.0F;
    const core::Camera camera{};
    const auto visible = [&](const VegetationQuality& quality) {
        const VegetationParams params = make_vegetation_params({}, {}, camera.view_projection(), {},
                                                               camera.position, 0.0, quality);
        return vegetation_visible(params, type, plant, 0);
    };
    CHECK(visible({}));
    CHECK_FALSE(visible({.distance_scale = 0.6F}));
    CHECK(visible({.distance_scale = 1.5F}));
}

TEST_CASE("the user's settings have a place on this system", "[editor][quality]") {
    const auto path = editor::user_settings_path();
    REQUIRE(path.has_value());
    CHECK(path->is_absolute());
#ifdef __APPLE__
    const std::filesystem::path place = "Library/Application Support/Aurore/editor_settings.json";
    CHECK(*path == std::filesystem::path(std::getenv("HOME")) / place);
#else
    CHECK(path->filename() == "editor_settings.json");
    CHECK(path->parent_path().filename() == "Aurore");
#endif
    const auto cache = editor::user_cache_path();
    REQUIRE(cache.has_value());
#ifdef __APPLE__
    CHECK(*cache == std::filesystem::path(std::getenv("HOME")) / "Library/Caches/Aurore");
#else
    CHECK(cache->filename() == "Cache");
    CHECK(cache->parent_path() == path->parent_path());
#endif
}

TEST_CASE("the user's quality is kept between starts", "[editor][quality]") {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / "aurore_test_user_settings";
    std::filesystem::remove_all(folder);
    const std::filesystem::path file = folder / "nested" / "editor_settings.json";
    CHECK_FALSE(editor::load_user_settings(file).quality.has_value()); // no file yet

    for (const QualityLevel level : kQualityLevels) {
        CHECK_FALSE(editor::save_user_settings(file, {.quality = level}).has_value());
        CHECK(editor::load_user_settings(file).quality == level);
    }
    for (const char* text : {"", "{", "[]", R"({"quality": 3})", R"({"quality": "epic"})", "{}"}) {
        std::ofstream(file, std::ios::binary | std::ios::trunc) << text;
        CHECK_FALSE(editor::load_user_settings(file).quality.has_value());
    }
    // The resolution of the views is kept beside the quality, and one without the other.
    CHECK_FALSE(editor::load_user_settings(file).half_resolution);
    CHECK_FALSE(
        editor::save_user_settings(file, {.quality = QualityLevel::Low, .half_resolution = true})
            .has_value());
    CHECK(editor::load_user_settings(file).half_resolution);
    CHECK(editor::load_user_settings(file).quality == QualityLevel::Low);
    CHECK_FALSE(editor::save_user_settings(file, {.quality = std::nullopt, .half_resolution = true})
                    .has_value());
    CHECK(editor::load_user_settings(file).half_resolution);
    CHECK_FALSE(editor::load_user_settings(file).quality.has_value());
    // The version of the window layout, 0 until one was applied.
    CHECK(editor::load_user_settings(file).layout_version == 0);
    CHECK_FALSE(editor::save_user_settings(file, {.quality = std::nullopt, .layout_version = 3})
                    .has_value());
    CHECK(editor::load_user_settings(file).layout_version == 3);
    // The steps of snapping; one that makes no sense keeps the default.
    CHECK(editor::load_user_settings(file).snap == editor::SnapSteps{});
    const editor::SnapSteps steps{.move = 2.0F, .angle = 45.0F, .scale = 0.25F};
    CHECK_FALSE(
        editor::save_user_settings(file, {.quality = std::nullopt, .snap = steps}).has_value());
    CHECK(editor::load_user_settings(file).snap == steps);
    {
        std::ofstream odd(file, std::ios::binary | std::ios::trunc);
        odd << R"({"version": 1, "layout_version": 3, "snap": {"move": -1, "angle": 30}})";
    }
    CHECK(editor::load_user_settings(file).snap == editor::SnapSteps{.angle = 30.0F});
    CHECK(editor::load_user_settings(file).layout_version == 3);
    // A folder that cannot be made.
    CHECK(editor::save_user_settings(file / "below" / "a_file.json", {}).has_value());
    std::filesystem::remove_all(folder);
}

TEST_CASE("view.quality reports the level and the memory of each", "[editor][quality]") {
    editor::CommandRegistry commands;
    editor::register_quality_command(commands, [] {
        return editor::QualityState{.level = QualityLevel::Medium,
                                    .render_size = {.width = 1920, .height = 1080}};
    });
    const editor::CommandResult result = commands.run("view.quality");
    REQUIRE(result.ok());
    CHECK(result.data.at("level") == "medium");
    CHECK(result.data.at("width") == 1920);
    REQUIRE(result.data.at("levels").size() == kQualityLevels.size());
    CHECK(result.data.at("levels").at("high").at("fog_bytes") == fog_volume_bytes({}, 1920, 1080));
    CHECK(result.data.at("levels").at("low").at("shadow_map_bytes") == 1024 * 1024 * 3 * 4);
}
