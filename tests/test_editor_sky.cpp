// 0035:T003 (ADR-0033 section 6): the editor's authoring of the scene's exposure and computed sky,
// window-free: one undo step per edit, drags merged into one step, values kept in the range the
// scene loader accepts, and what is authored saves and loads unchanged.

#include <aurore/core/light_units.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/fields.hpp>
#include <aurore/world/sky_settings.hpp>

#include <catch2/catch_test_macros.hpp>
#include <limits>
#include <optional>

#include "../editor/edit_history.hpp"
#include "../editor/environment_authoring.hpp"
#include "../editor/selection_state.hpp"
#include "../editor/sky_authoring.hpp"
#include "project_test_support.hpp"

using namespace aurore;
using aurore::test::TempDir;
using aurore::world::ExposureSettings;
using aurore::world::SkySettings;

namespace {

SkySettings sky_with(float aerosol, float albedo = 0.3F) {
    return {.aerosol_density = aerosol, .ground_albedo = {albedo, albedo, albedo}};
}

} // namespace

TEST_CASE("an exposure edit is one undo step and redo restores it", "[editor][sky]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    REQUIRE(scene.exposure().ev100 == core::kDefaultEv100);

    editor::set_scene_exposure(scene, history, {.ev100 = 12.5F});
    CHECK(scene.exposure().ev100 == 12.5F);
    CHECK(history.undo_count() == 1);
    editor::set_scene_exposure(scene, history, {.ev100 = 12.5F}); // unchanged
    CHECK(history.undo_count() == 1);

    REQUIRE(history.undo(scene, selection));
    CHECK(scene.exposure().ev100 == core::kDefaultEv100);
    REQUIRE(history.redo(scene, selection));
    CHECK(scene.exposure().ev100 == 12.5F);
}

TEST_CASE("the exposure is clamped to the loader's range and a NaN changes nothing",
          "[editor][sky]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::set_scene_exposure(scene, history, {.ev100 = 1000.0F});
    CHECK(scene.exposure().ev100 == core::kMaxEv100);
    editor::set_scene_exposure(scene, history, {.ev100 = -1000.0F});
    CHECK(scene.exposure().ev100 == core::kMinEv100);
    CHECK(history.undo_count() == 2);
    editor::set_scene_exposure(scene, history, {.ev100 = std::numeric_limits<float>::quiet_NaN()});
    CHECK(scene.exposure().ev100 == core::kMinEv100);
    CHECK(history.undo_count() == 2);

    // The adaptive one: each number in its range, and the brighter limit above the darker one.
    editor::set_scene_exposure(scene, history,
                               {.adaptive = true,
                                .min_ev100 = 12.0F,
                                .max_ev100 = 3.0F,
                                .compensation = -50.0F,
                                .brighten_speed = 0.0F,
                                .darken_speed = 1000.0F});
    CHECK(scene.exposure() == ExposureSettings{.adaptive = true,
                                               .min_ev100 = 12.0F,
                                               .max_ev100 = 12.0F,
                                               .compensation = -10.0F,
                                               .brighten_speed = 0.05F,
                                               .darken_speed = 100.0F});
}

TEST_CASE("turning the sky on and off is one undo step each and keeps an existing sky",
          "[editor][sky]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;

    editor::enable_scene_sky(scene, history, true);
    REQUIRE(scene.sky().has_value());
    CHECK(*scene.sky() == SkySettings{}); // the Earth defaults
    CHECK(history.undo_count() == 1);

    editor::set_scene_sky(scene, history, sky_with(3.0F));
    editor::enable_scene_sky(scene, history, true); // already on: kept, nothing recorded
    CHECK(scene.sky() == sky_with(3.0F));
    CHECK(history.undo_count() == 2);

    editor::enable_scene_sky(scene, history, false);
    CHECK_FALSE(scene.sky().has_value());
    editor::enable_scene_sky(scene, history, false); // already off
    CHECK(history.undo_count() == 3);

    REQUIRE(history.undo(scene, selection));
    CHECK(scene.sky() == sky_with(3.0F));
    REQUIRE(history.undo(scene, selection));
    CHECK(scene.sky() == SkySettings{});
    REQUIRE(history.undo(scene, selection));
    CHECK_FALSE(scene.sky().has_value());
    REQUIRE(history.redo(scene, selection));
    REQUIRE(history.redo(scene, selection));
    REQUIRE(history.redo(scene, selection));
    CHECK_FALSE(scene.sky().has_value());
}

TEST_CASE("sky values are clamped to the loader's range and a NaN changes nothing",
          "[editor][sky]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::set_scene_sky(
        scene, history,
        SkySettings{.aerosol_density = -2.0F, .ground_albedo = {-1.0F, 0.5F, 4.0F}});
    REQUIRE(scene.sky().has_value());
    CHECK(scene.sky()->aerosol_density == 0.0F);
    CHECK(scene.sky()->ground_albedo == std::array<float, 3>{0.0F, 0.5F, 1.0F});
    editor::set_scene_sky(scene, history, sky_with(1.0e9F));
    CHECK(scene.sky()->aerosol_density == aurore::world::kMaxAuthoredAerosolDensity);
    CHECK(history.undo_count() == 2);

    const std::optional<SkySettings> kept = scene.sky();
    editor::set_scene_sky(scene, history, sky_with(std::numeric_limits<float>::quiet_NaN()));
    editor::set_scene_sky(scene, history, sky_with(1.0F, std::numeric_limits<float>::infinity()));
    CHECK(scene.sky() == kept);
    CHECK(history.undo_count() == 2);
}

TEST_CASE("a drag of a sky or exposure value is one undo step and a drag back leaves none",
          "[editor][sky]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    editor::enable_scene_sky(scene, history, true);
    REQUIRE(history.undo_count() == 1);

    history.begin_environment_edit(scene.registry());
    for (const float aerosol : {2.0F, 5.0F, 40.0F, 400.0F}) {
        editor::set_scene_sky(scene, history, sky_with(aerosol, 0.0F));
    }
    history.end_environment_edit();
    CHECK(history.undo_count() == 2);
    REQUIRE(history.undo(scene, selection));
    CHECK(scene.sky() == SkySettings{});
    REQUIRE(history.redo(scene, selection));
    CHECK(scene.sky()->aerosol_density == 400.0F);

    history.begin_environment_edit(scene.registry());
    for (const float ev100 : {14.0F, 13.0F, 12.0F}) {
        editor::set_scene_exposure(scene, history, {.ev100 = ev100});
    }
    history.end_environment_edit();
    CHECK(history.undo_count() == 3);
    REQUIRE(history.undo(scene, selection));
    CHECK(scene.exposure().ev100 == core::kDefaultEv100);
    REQUIRE(history.redo(scene, selection));

    // A drag that ends where it began records nothing.
    history.begin_environment_edit(scene.registry());
    editor::set_scene_exposure(scene, history, {.ev100 = 10.0F});
    editor::set_scene_exposure(scene, history, {.ev100 = 12.0F});
    history.end_environment_edit();
    CHECK(history.undo_count() == 3);

    // Without a bracket every change is its own step.
    editor::set_scene_exposure(scene, history, {.ev100 = 11.0F});
    editor::set_scene_exposure(scene, history, {.ev100 = 10.0F});
    CHECK(history.undo_count() == 5);
}

TEST_CASE("an exposure change inside an environment drag does not merge into its entry",
          "[editor][sky]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    const core::AssetId image = core::AssetId::generate();
    editor::assign_scene_environment(scene, history, image);

    history.begin_environment_edit(scene.registry());
    editor::set_scene_environment(scene, history,
                                  world::EnvironmentSettings{.asset = image, .intensity = 2.0F});
    editor::set_scene_exposure(scene, history, {.ev100 = 9.0F});
    history.end_environment_edit();
    CHECK(history.undo_count() == 3);
    REQUIRE(history.undo(scene, selection));
    CHECK(scene.exposure().ev100 == core::kDefaultEv100);
    CHECK(scene.environment()->intensity == 2.0F);
}

TEST_CASE("authored sky and exposure save and load unchanged", "[editor][sky]") {
    const TempDir dir("aurore-editor-sky");
    for (const std::optional<SkySettings>& sky :
         {std::optional<SkySettings>{}, std::optional<SkySettings>{SkySettings{}},
          std::optional<SkySettings>{sky_with(aurore::world::kMaxAuthoredAerosolDensity, 1.0F)},
          std::optional<SkySettings>{
              SkySettings{.aerosol_density = 0.0F, .ground_albedo = {0.1F, 0.25F, 0.0F}}}}) {
        for (const float ev100 : {core::kMinEv100, 9.25F, core::kMaxEv100}) {
            scene_io::Scene scene;
            editor::EditHistory history;
            editor::set_scene_sky(scene, history, sky);
            editor::set_scene_exposure(scene, history, {.ev100 = ev100});
            const auto path = dir.root / "sky.json";
            REQUIRE(scene.save(path));
            scene_io::Scene loaded;
            REQUIRE(loaded.load(path));
            CHECK(loaded.sky() == scene.sky());
            CHECK(loaded.exposure() == scene.exposure());
        }
    }
}
