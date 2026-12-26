// 0052:T003 (ADR-0055): the editor's authoring of the scene's clouds, without a window.
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/cloud_settings.hpp>
#include <aurore/world/fields.hpp>

#include <catch2/catch_test_macros.hpp>
#include <limits>
#include <optional>

#include "../editor/cloud_authoring.hpp"
#include "../editor/edit_history.hpp"
#include "../editor/environment_state.hpp"
#include "../editor/fog_authoring.hpp"
#include "../editor/play_session.hpp"
#include "../editor/selection_state.hpp"
#include "project_test_support.hpp"

using namespace aurore;
using aurore::world::CloudSettings;

TEST_CASE("turning the clouds on and off is one undo step each and keeps existing clouds",
          "[editor][clouds]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;

    editor::enable_scene_clouds(scene, history, true);
    CHECK(scene.clouds() == CloudSettings{});
    const CloudSettings edited{.low_coverage = 0.8F, .high_coverage = 0.3F};
    editor::set_scene_clouds(scene, history, edited);
    editor::enable_scene_clouds(scene, history, true); // already on
    editor::set_scene_clouds(scene, history, edited);  // unchanged
    CHECK(scene.clouds() == edited);
    CHECK(history.undo_count() == 2);
    editor::enable_scene_clouds(scene, history, false);
    CHECK_FALSE(scene.clouds().has_value());
    CHECK(history.undo_count() == 3);

    REQUIRE(history.undo(scene, selection));
    CHECK(scene.clouds() == edited);
    REQUIRE(history.undo(scene, selection));
    CHECK(scene.clouds() == CloudSettings{});
    REQUIRE(history.undo(scene, selection));
    CHECK_FALSE(scene.clouds().has_value());
    REQUIRE(history.redo(scene, selection));
    REQUIRE(history.redo(scene, selection));
    CHECK(scene.clouds() == edited);
}

TEST_CASE("a drag of a cloud value is one undo step", "[editor][clouds]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    editor::enable_scene_clouds(scene, history, true);

    history.begin_environment_edit(scene.registry());
    for (const float coverage : {0.5F, 0.6F, 0.9F}) {
        editor::set_scene_clouds(scene, history, CloudSettings{.low_coverage = coverage});
    }
    history.end_environment_edit();
    CHECK(history.undo_count() == 2);
    REQUIRE(history.undo(scene, selection));
    CHECK(scene.clouds() == CloudSettings{});
    REQUIRE(history.redo(scene, selection));
    CHECK(scene.clouds()->low_coverage == 0.9F);
}

TEST_CASE("cloud values stay in the loader's range, save and load", "[editor][clouds]") {
    const test::TempDir dir("aurore-editor-clouds");
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::set_scene_clouds(scene, history,
                             CloudSettings{.low_coverage = 3.0F,
                                           .low_kind = -1.0F,
                                           .low_base_height = 1.0e6F,
                                           .low_thickness = 0.0F,
                                           .density = -2.0F});
    REQUIRE(scene.clouds().has_value());
    const CloudSettings settled = *scene.clouds();
    CHECK(settled.low_coverage == 1.0F);
    CHECK(settled.low_kind == 0.0F);
    CHECK(settled.low_base_height == world::kMaxCloudBaseHeight);
    CHECK(settled.low_thickness == world::kMinCloudThickness);
    CHECK(settled.density == 0.0F);

    // A number that is not finite changes nothing, whichever it is.
    for (const auto& field : world::fields_of<CloudSettings>()) {
        CAPTURE(field.name);
        CloudSettings bad;
        world::field_numbers(field, bad).front() = std::numeric_limits<float>::quiet_NaN();
        editor::set_scene_clouds(scene, history, bad);
        CHECK(scene.clouds() == settled);
    }
    CHECK(history.undo_count() == 1);

    const auto path = dir.root / "clouds.json";
    REQUIRE(scene.save(path));
    scene_io::Scene loaded;
    REQUIRE(loaded.load(path));
    CHECK(loaded.clouds() == settled);
}

TEST_CASE("the renderer gets the scene's clouds with its wind, in Play too", "[editor][clouds]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    CHECK_FALSE(editor::cloud_settings_for(editor::scene_air(scene)).has_value());

    editor::set_scene_clouds(scene, history,
                             CloudSettings{.low_coverage = 0.1F,
                                           .low_kind = 0.2F,
                                           .low_base_height = 300.0F,
                                           .low_thickness = 400.0F,
                                           .high_coverage = 0.5F,
                                           .high_kind = 0.6F,
                                           .high_base_height = 700.0F,
                                           .high_thickness = 800.0F,
                                           .thin_coverage = 0.7F,
                                           .density = 0.09F});
    editor::set_scene_wind(scene, history, world::WindSettings{.velocity = {1.0F, 2.0F, 3.0F}});
    const lighting::CloudSettings expected{
        .low = {.coverage = 0.1F, .kind = 0.2F, .base_height = 300.0F, .thickness = 400.0F},
        .high = {.coverage = 0.5F, .kind = 0.6F, .base_height = 700.0F, .thickness = 800.0F},
        .thin_coverage = 0.7F,
        .density = 0.09F,
        .wind = {1.0F, 2.0F, 3.0F}};
    CHECK(editor::cloud_settings_for(editor::scene_air(scene)) == expected);

    // What Play runs is a copy; Stop gives the authored scene back.
    const editor::RuntimeCopy copy = editor::copy_scene_for_play(scene);
    CHECK(editor::cloud_settings_for(editor::scene_air(*copy.scene)) == expected);
}
