#include <aurore/assets/environment_asset.hpp>
#include <aurore/scene_io/scene.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "../editor/edit_history.hpp"
#include "../editor/environment_authoring.hpp"
#include "../editor/environment_state.hpp"
#include "../editor/scene_assets.hpp"
#include "../editor/selection_state.hpp"
#include "counting_device.hpp"
#include "project_test_support.hpp"

using namespace aurore;
using aurore::assets::AssetKind;
using aurore::core::AssetId;
using aurore::test::CountingDevice;
using aurore::test::TempDir;
using aurore::world::EnvironmentSettings;
using Catch::Approx;
using Catch::Matchers::ContainsSubstring;

namespace {

EnvironmentSettings settings_for(const AssetId& asset,
                                 float intensity = aurore::core::kRelativeIntensityScale,
                                 float yaw = 0.0F, bool visible = false) {
    return {.asset = asset, .intensity = intensity, .yaw_degrees = yaw, .visible = visible};
}

// The narrowest 2:1 environment image: 6 x 3 flat RGBE pixels (widths below 8 are stored flat).
std::vector<std::byte> flat_hdr_6x3() {
    const std::string header = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 3 +X 6\n";
    std::vector<std::byte> bytes;
    for (const char c : header) {
        bytes.push_back(static_cast<std::byte>(c));
    }
    for (int i = 0; i < 18; ++i) {
        for (const unsigned value : {128U, 96U, 64U, 130U}) { // radiance above 1.0
            bytes.push_back(static_cast<std::byte>(value));
        }
    }
    return bytes;
}

} // namespace

TEST_CASE("an environment edit is one undo step and redo restores it", "[editor][environment]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    const AssetId sky = AssetId::generate();

    editor::assign_scene_environment(scene, history, sky);
    REQUIRE(scene.environment().has_value());
    CHECK(scene.environment()->asset == sky);
    // The default intensity is physical (ADR-0033 section 5).
    CHECK(scene.environment()->intensity == aurore::core::kRelativeIntensityScale);
    CHECK(history.undo_count() == 1);

    editor::set_scene_environment(scene, history, settings_for(sky, 2.5F, 90.0F, true));
    CHECK(history.undo_count() == 2);
    editor::clear_scene_environment(scene, history);
    CHECK_FALSE(scene.environment().has_value());
    CHECK(history.undo_count() == 3);

    REQUIRE(history.undo(scene, selection));
    CHECK(scene.environment() == settings_for(sky, 2.5F, 90.0F, true));
    REQUIRE(history.undo(scene, selection));
    CHECK(scene.environment() == settings_for(sky));
    REQUIRE(history.undo(scene, selection));
    CHECK_FALSE(scene.environment().has_value());
    CHECK_FALSE(history.undo(scene, selection));

    REQUIRE(history.redo(scene, selection));
    CHECK(scene.environment() == settings_for(sky));
    REQUIRE(history.redo(scene, selection));
    REQUIRE(history.redo(scene, selection));
    CHECK_FALSE(scene.environment().has_value());
}

TEST_CASE("an unchanged environment records nothing and a new edit ends the redo branch",
          "[editor][environment]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    const AssetId sky = AssetId::generate();

    editor::clear_scene_environment(scene, history); // already none
    CHECK(history.undo_count() == 0);
    editor::assign_scene_environment(scene, history, sky);
    editor::assign_scene_environment(scene, history, sky); // same asset again
    CHECK(history.undo_count() == 1);

    REQUIRE(history.undo(scene, selection));
    CHECK(history.can_redo());
    editor::set_scene_environment(scene, history, settings_for(AssetId::generate()));
    CHECK_FALSE(history.can_redo());
}

TEST_CASE("a drag of the intensity is one undo step and a drag back leaves none",
          "[editor][environment]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    const AssetId sky = AssetId::generate();
    editor::assign_scene_environment(scene, history, sky);
    REQUIRE(history.undo_count() == 1);

    history.begin_environment_edit(scene.registry());
    CHECK(history.environment_edit_open());
    for (const float intensity : {1.2F, 1.8F, 2.4F, 3.0F}) {
        editor::set_scene_environment(scene, history, settings_for(sky, intensity));
    }
    history.end_environment_edit();
    CHECK_FALSE(history.environment_edit_open());
    CHECK(history.undo_count() == 2);
    CHECK(scene.environment()->intensity == 3.0F);
    REQUIRE(history.undo(scene, selection));
    CHECK(scene.environment()->intensity == aurore::core::kRelativeIntensityScale);
    REQUIRE(history.redo(scene, selection));
    CHECK(scene.environment()->intensity == 3.0F);

    // A second drag is a second step, and a drag that ends where it began is none.
    history.begin_environment_edit(scene.registry());
    editor::set_scene_environment(scene, history, settings_for(sky, 5.0F));
    editor::set_scene_environment(scene, history, settings_for(sky, 3.0F));
    history.end_environment_edit();
    CHECK(history.undo_count() == 2);
    CHECK(scene.environment()->intensity == 3.0F);

    history.begin_environment_edit(scene.registry());
    editor::set_scene_environment(scene, history, settings_for(sky, 4.0F, 30.0F));
    history.end_environment_edit();
    CHECK(history.undo_count() == 3);
}

TEST_CASE("without a bracket every environment change is its own step", "[editor][environment]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    const AssetId sky = AssetId::generate();
    editor::assign_scene_environment(scene, history, sky);
    editor::set_scene_environment(scene, history, settings_for(sky, 2.0F));
    editor::set_scene_environment(scene, history, settings_for(sky, 3.0F));
    CHECK(history.undo_count() == 3);
}

TEST_CASE("another edit, another interaction or an undo ends the environment interaction",
          "[editor][environment]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    const AssetId sky = AssetId::generate();
    editor::assign_scene_environment(scene, history, sky);
    const ecs::Entity entity = scene.registry().create();
    scene.registry().emplace<world::Transform>(entity, world::Transform{});

    // Another recorded edit between two changes of one interaction splits it.
    history.begin_environment_edit(scene.registry());
    editor::set_scene_environment(scene, history, settings_for(sky, 2.0F));
    world::Transform moved;
    moved.position = {1.0F, 2.0F, 3.0F};
    history.record_transform(entity, world::Transform{}, moved);
    editor::set_scene_environment(scene, history, settings_for(sky, 4.0F));
    history.end_environment_edit();
    CHECK(history.undo_count() == 4);

    // Beginning another interaction ends this one, and so does an undo.
    history.begin_environment_edit(scene.registry());
    history.begin_edit<aurore::world::Transform>(scene.registry(), entity);
    CHECK_FALSE(history.environment_edit_open());
    history.cancel_edit();
    history.begin_environment_edit(scene.registry());
    REQUIRE(history.undo(scene, selection));
    CHECK_FALSE(history.environment_edit_open());
    history.begin_environment_edit(scene.registry());
    scene.registry().emplace<world::Light>(entity, world::Light{});
    history.begin_edit<aurore::world::Light>(scene.registry(), entity);
    CHECK_FALSE(history.environment_edit_open());
}

TEST_CASE("the environment choices list the project's environments and name unknown ones",
          "[editor][environment]") {
    TempDir dir{"aurore_envauthor_"};
    test::write_project(dir.root, "Env");
    const std::filesystem::path sky_a = dir.root / "Assets" / "Sky" / "a_sky.hdr";
    const std::filesystem::path sky_b = dir.root / "Assets" / "Sky" / "b_dusk.hdr";
    const std::filesystem::path texture = dir.root / "Assets" / "Tex" / "wall.png";
    for (const auto& path : {sky_a, sky_b, texture}) {
        test::write_text_file(path, "x");
    }
    const AssetId a = AssetId::generate();
    const AssetId b = AssetId::generate();
    const AssetId tex = AssetId::generate();
    test::write_sidecar(sky_a, a, AssetKind::Environment);
    test::write_sidecar(sky_b, b, AssetKind::Environment);
    test::write_sidecar(texture, tex, AssetKind::Texture);
    const assets::AssetCatalog catalog = assets::AssetCatalog::scan(dir.root / "Assets");

    const std::vector<editor::EnvironmentChoice> choices = editor::environment_choices(catalog);
    REQUIRE(choices.size() == 2);
    CHECK(choices[0].id == a);
    CHECK(choices[0].name == "a_sky");
    CHECK(choices[1].id == b);
    CHECK(editor::environment_asset_label(catalog, b) == "b_dusk");
    const AssetId unknown = AssetId::generate();
    CHECK_THAT(editor::environment_asset_label(catalog, unknown),
               ContainsSubstring(unknown.to_string()));
    CHECK_THAT(editor::environment_asset_label(catalog, unknown),
               ContainsSubstring("not in the project"));
}

TEST_CASE("dropping an environment sets it as one step, a non-environment changes nothing",
          "[editor][environment]") {
    TempDir dir{"aurore_envdrop_"};
    test::write_project(dir.root, "Env");
    const std::filesystem::path sky = dir.root / "Assets" / "sky.hdr";
    const std::filesystem::path texture = dir.root / "Assets" / "wall.png";
    test::write_text_file(sky, "x");
    test::write_text_file(texture, "x");
    const AssetId sky_id = AssetId::generate();
    const AssetId tex_id = AssetId::generate();
    test::write_sidecar(sky, sky_id, AssetKind::Environment);
    test::write_sidecar(texture, tex_id, AssetKind::Texture);
    const assets::AssetCatalog catalog = assets::AssetCatalog::scan(dir.root / "Assets");

    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    scene.set_environment(settings_for(AssetId::generate(), 3.0F, 45.0F, true));

    const editor::AuthoringResult refused_kind =
        editor::drop_environment(catalog, scene, history, tex_id);
    CHECK_FALSE(refused_kind.ok);
    CHECK_THAT(refused_kind.message, ContainsSubstring("not an environment"));
    const editor::AuthoringResult refused_missing =
        editor::drop_environment(catalog, scene, history, AssetId::generate());
    CHECK_FALSE(refused_missing.ok);
    CHECK_THAT(refused_missing.message, ContainsSubstring("not in the project"));
    CHECK(history.undo_count() == 0);
    CHECK(scene.environment()->intensity == 3.0F);

    const editor::AuthoringResult accepted =
        editor::drop_environment(catalog, scene, history, sky_id);
    CHECK(accepted.ok);
    CHECK_THAT(accepted.message, ContainsSubstring("sky"));
    CHECK(history.undo_count() == 1);
    // The drop swaps the asset and keeps what was authored.
    CHECK(scene.environment() == settings_for(sky_id, 3.0F, 45.0F, true));
    REQUIRE(history.undo(scene, selection));
    CHECK(scene.environment()->asset != sky_id);
}

namespace {

// A project with real environment files, a device that runs the compute build on the CPU fake and
// the state under test.
struct StateFixture {
    TempDir dir{"aurore_envstate_"};
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    editor::SceneAssets manager{manager_db, manager_gpu};
    AssetId sky_a = AssetId::generate();
    AssetId sky_b = AssetId::generate();
    AssetId texture = AssetId::generate();

    StateFixture() {
        test::write_project(dir.root, "Env");
        add_environment("a.hdr", sky_a);
        add_environment("b.hdr", sky_b);
        const std::filesystem::path wall = dir.root / "Assets" / "wall.png";
        test::write_text_file(wall, "x");
        test::write_sidecar(wall, texture, AssetKind::Texture);
        manager.database.open_project(assets::load_project(dir.root).value());
    }
    void add_environment(const std::string& name, const AssetId& id) const {
        const std::filesystem::path path = dir.root / "Assets" / name;
        const std::vector<std::byte> bytes = flat_hdr_6x3();
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
        out.close();
        test::write_sidecar(path, id, AssetKind::Environment);
    }
};

} // namespace

TEST_CASE("the environment state builds on assignment, rebuilds only for another asset and "
          "releases on clear",
          "[editor][environment]") {
    StateFixture fixture;
    scene_io::Scene scene;
    {
        editor::EnvironmentState state(fixture.device, fixture.manager);
        state.sync(scene);
        CHECK(state.status().state == editor::EnvironmentStatus::State::None);
        CHECK(fixture.device.compute_jobs_run() == 0);
        CHECK(state.frame(scene).map == nullptr);

        scene.set_environment(settings_for(fixture.sky_a, 2.0F, 90.0F));
        state.sync(scene);
        REQUIRE(state.status().state == editor::EnvironmentStatus::State::Ready);
        const std::size_t jobs_after_first = fixture.device.compute_jobs_run();
        CHECK(jobs_after_first > 0);
        scene_renderer::EnvironmentFrame frame = state.frame(scene);
        REQUIRE(frame.map != nullptr);
        CHECK(frame.map->valid());
        CHECK(frame.brdf_lookup.valid());
        CHECK(frame.intensity == 2.0F);
        CHECK(frame.yaw_degrees == 90.0F);
        CHECK(fixture.device.live_sampled_images() == 2); // the cube and the lookup

        // Intensity, yaw and visibility never rebuild; the frame follows the scene.
        scene.set_environment(settings_for(fixture.sky_a, 0.5F, -30.0F, true));
        state.sync(scene);
        CHECK(fixture.device.compute_jobs_run() == jobs_after_first);
        frame = state.frame(scene);
        CHECK(frame.intensity == 0.5F);
        CHECK(frame.yaw_degrees == -30.0F);

        // Another asset rebuilds and frees the previous cube.
        scene.set_environment(settings_for(fixture.sky_b));
        state.sync(scene);
        CHECK(state.status().state == editor::EnvironmentStatus::State::Ready);
        CHECK(fixture.device.compute_jobs_run() > jobs_after_first);
        CHECK(fixture.device.live_sampled_images() == 2);

        // Clearing releases the cube and keeps only the builder's lookup.
        scene.set_environment(std::nullopt);
        state.sync(scene);
        CHECK(state.status().state == editor::EnvironmentStatus::State::None);
        CHECK(state.frame(scene).map == nullptr);
        CHECK(fixture.device.live_sampled_images() == 1);
    }
    CHECK(fixture.device.live_sampled_images() == 0);
    CHECK(fixture.device.invalid_destroys() == 0);
}

TEST_CASE("an environment that does not resolve is kept, reported once and renders the fallback",
          "[editor][environment]") {
    StateFixture fixture;
    scene_io::Scene scene;
    editor::EnvironmentState state(fixture.device, fixture.manager);

    // Unknown id, wrong kind and an unreadable file each fail with the constant ambient light.
    const AssetId unknown = AssetId::generate();
    scene.set_environment(settings_for(unknown, 4.0F, 12.0F, true));
    state.sync(scene);
    CHECK(state.status().state == editor::EnvironmentStatus::State::Failed);
    CHECK_FALSE(state.status().message.empty());
    CHECK(state.frame(scene).map == nullptr);
    CHECK(scene.environment() == settings_for(unknown, 4.0F, 12.0F, true)); // still the data
    CHECK(fixture.device.compute_jobs_run() == 0);

    scene.set_environment(settings_for(fixture.texture));
    state.sync(scene);
    CHECK(state.status().state == editor::EnvironmentStatus::State::Failed);
    CHECK_THAT(state.status().message, ContainsSubstring("WrongKind"));

    // The failure is reported once per asset: a file that appears later is not retried until a
    // new scene is loaded.
    const AssetId late = AssetId::generate();
    const std::filesystem::path late_path = fixture.dir.root / "Assets" / "late.hdr";
    test::write_text_file(late_path, "not an image");
    test::write_sidecar(late_path, late, AssetKind::Environment);
    scene.set_environment(settings_for(late));
    static_cast<void>(fixture.manager.rescan_project());
    state.sync(scene);
    CHECK(state.status().state == editor::EnvironmentStatus::State::Failed);
    CHECK_THAT(state.status().message, ContainsSubstring("ImportFailed"));
    {
        const std::vector<std::byte> good = flat_hdr_6x3();
        std::ofstream out(late_path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(good.data()),
                  static_cast<std::streamsize>(good.size()));
    }
    state.sync(scene);
    CHECK(state.status().state == editor::EnvironmentStatus::State::Failed); // not retried
    state.scene_replaced();
    state.sync(scene);
    CHECK(state.status().state == editor::EnvironmentStatus::State::Ready);
    CHECK(state.frame(scene).map != nullptr);
}

TEST_CASE("undo and redo of the environment drive the build through the scene",
          "[editor][environment]") {
    StateFixture fixture;
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    editor::EnvironmentState state(fixture.device, fixture.manager);

    editor::assign_scene_environment(scene, history, fixture.sky_a);
    state.sync(scene);
    REQUIRE(state.status().state == editor::EnvironmentStatus::State::Ready);

    REQUIRE(history.undo(scene, selection));
    state.sync(scene);
    CHECK(state.status().state == editor::EnvironmentStatus::State::None);
    CHECK(state.frame(scene).map == nullptr);

    REQUIRE(history.redo(scene, selection));
    state.sync(scene);
    CHECK(state.status().state == editor::EnvironmentStatus::State::Ready);
    CHECK(state.frame(scene).map != nullptr);
}

TEST_CASE("a build that cannot start is one failure with the cause and the scene keeps its value",
          "[editor][environment]") {
    StateFixture fixture;
    scene_io::Scene scene;
    // A shader directory with no compiled shaders: the builder cannot be created.
    editor::EnvironmentState state(fixture.device, fixture.manager,
                                   fixture.dir.root / "no_such_shaders");
    scene.set_environment(settings_for(fixture.sky_a, 2.0F));
    state.sync(scene);
    CHECK(state.status().state == editor::EnvironmentStatus::State::Failed);
    CHECK_FALSE(state.status().message.empty());
    CHECK(state.frame(scene).map == nullptr);
    CHECK(scene.environment() == settings_for(fixture.sky_a, 2.0F));
    CHECK(fixture.device.live_sampled_images() == 0);
    CHECK(fixture.device.invalid_destroys() == 0);
}

TEST_CASE("the renderer's sky is the scene's sky entry", "[editor][environment][atmosphere]") {
    // 0035:T002: the editor feeds FrameInput::atmosphere from the scene's `sky` entry.
    scene_io::Scene scene;
    CHECK_FALSE(editor::atmosphere_settings_for(scene).has_value());
    scene.set_sky(world::SkySettings{.aerosol_density = 2.5F, .ground_albedo = {0.1F, 0.2F, 0.3F}});
    const std::optional<lighting::AtmosphereSettings> settings =
        editor::atmosphere_settings_for(scene);
    REQUIRE(settings.has_value());
    CHECK(settings->aerosol_density == 2.5F);
    CHECK(settings->ground_albedo.x == 0.1F);
    CHECK(settings->ground_albedo.y == 0.2F);
    CHECK(settings->ground_albedo.z == 0.3F);
    scene.set_sky(std::nullopt);
    CHECK_FALSE(editor::atmosphere_settings_for(scene).has_value());
}
