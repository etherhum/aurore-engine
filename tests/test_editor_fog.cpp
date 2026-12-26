// 0036:T003 (ADR-0034 sections 3 and 7): the editor's authoring of the scene's volumetric fog,
// window-free: one undo step per edit, drags merged into one step, values kept in the range the
// scene loader accepts, and what is authored saves and loads unchanged.

#include <aurore/scene_io/scene.hpp>
#include <aurore/world/fields.hpp>
#include <aurore/world/fog_settings.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <limits>
#include <optional>

#include "../editor/edit_history.hpp"
#include "../editor/environment_state.hpp"
#include "../editor/fog_authoring.hpp"
#include "../editor/selection_state.hpp"
#include "../editor/sky_authoring.hpp"
#include "project_test_support.hpp"

using namespace aurore;
using aurore::test::TempDir;
using aurore::world::FogSettings;

namespace {

FogSettings fog_with(float density, float anisotropy = 0.2F) {
    return {.density = density, .anisotropy = anisotropy};
}

constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
constexpr float kInf = std::numeric_limits<float>::infinity();

} // namespace

TEST_CASE("turning the fog on and off is one undo step each and keeps an existing fog",
          "[editor][fog]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    REQUIRE_FALSE(scene.fog().has_value());

    editor::enable_scene_fog(scene, history, true);
    REQUIRE(scene.fog().has_value());
    CHECK(*scene.fog() == FogSettings{}); // the defaults
    CHECK(history.undo_count() == 1);

    editor::set_scene_fog(scene, history, fog_with(0.08F));
    editor::enable_scene_fog(scene, history, true); // already on: kept, nothing recorded
    CHECK(scene.fog() == fog_with(0.08F));
    CHECK(history.undo_count() == 2);
    editor::set_scene_fog(scene, history, fog_with(0.08F)); // unchanged
    CHECK(history.undo_count() == 2);

    editor::enable_scene_fog(scene, history, false);
    CHECK_FALSE(scene.fog().has_value());
    editor::enable_scene_fog(scene, history, false); // already off
    CHECK(history.undo_count() == 3);

    REQUIRE(history.undo(scene, selection));
    CHECK(scene.fog() == fog_with(0.08F));
    REQUIRE(history.undo(scene, selection));
    CHECK(scene.fog() == FogSettings{});
    REQUIRE(history.undo(scene, selection));
    CHECK_FALSE(scene.fog().has_value());
    CHECK_FALSE(history.can_undo());
    REQUIRE(history.redo(scene, selection));
    REQUIRE(history.redo(scene, selection));
    CHECK(scene.fog() == fog_with(0.08F));
    REQUIRE(history.redo(scene, selection));
    CHECK_FALSE(scene.fog().has_value());
}

TEST_CASE("fog values are clamped to the loader's range", "[editor][fog]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::set_scene_fog(scene, history,
                          FogSettings{.density = -1.0F,
                                      .base_height = -12.5F,
                                      .height_falloff = 1000.0F,
                                      .albedo = {-1.0F, 0.5F, 3.0F},
                                      .anisotropy = 2.0F,
                                      .noise_strength = 1.5F,
                                      .noise_scale = 0.0F,
                                      .volumetric_distance = 0.0F});
    REQUIRE(scene.fog().has_value());
    const FogSettings low = *scene.fog();
    CHECK(low.density == 0.0F);
    CHECK(low.base_height == -12.5F); // kept
    CHECK(low.height_falloff == aurore::world::kMaxAuthoredFogHeightFalloff);
    CHECK(low.albedo == std::array<float, 3>{0.0F, 0.5F, 1.0F});
    CHECK(low.anisotropy == world::kFogMaxAnisotropy);
    CHECK(low.noise_strength == 1.0F);
    CHECK(low.noise_scale == aurore::world::kMinAuthoredFogNoiseScale);
    CHECK(low.volumetric_distance == world::kFogMinVolumetricDistance);

    editor::set_scene_fog(scene, history,
                          FogSettings{.density = 50.0F,
                                      .height_falloff = -1.0F,
                                      .anisotropy = -5.0F,
                                      .noise_strength = -1.0F,
                                      .noise_scale = 1.0e9F,
                                      .volumetric_distance = 1.0e9F});
    const FogSettings high = *scene.fog();
    CHECK(high.density == aurore::world::kMaxAuthoredFogDensity);
    CHECK(high.height_falloff == 0.0F);
    CHECK(high.anisotropy == -world::kFogMaxAnisotropy);
    CHECK(high.noise_strength == 0.0F);
    CHECK(high.noise_scale == aurore::world::kMaxAuthoredFogNoiseScale);
    CHECK(high.volumetric_distance == world::kFogMaxVolumetricDistance);
    CHECK(history.undo_count() == 2);
}

TEST_CASE("a fog value that is not finite changes nothing", "[editor][fog]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::set_scene_fog(scene, history, fog_with(0.05F));
    const std::optional<FogSettings> kept = scene.fog();
    REQUIRE(history.undo_count() == 1);

    FogSettings bad = fog_with(0.05F);
    for (const auto& poison : {
             +[](FogSettings& f) { f.density = kNaN; },
             +[](FogSettings& f) { f.base_height = kInf; },
             +[](FogSettings& f) { f.height_falloff = kNaN; },
             +[](FogSettings& f) { f.albedo[1] = kNaN; },
             +[](FogSettings& f) { f.anisotropy = kNaN; },
             +[](FogSettings& f) { f.noise_strength = kInf; },
             +[](FogSettings& f) { f.noise_scale = kNaN; },
             +[](FogSettings& f) { f.volumetric_distance = kNaN; },
         }) {
        bad = fog_with(0.5F);
        poison(bad);
        editor::set_scene_fog(scene, history, bad);
        CHECK(scene.fog() == kept);
    }
    CHECK(history.undo_count() == 1);
}

TEST_CASE("a drag of a fog value is one undo step and does not merge with a sky change",
          "[editor][fog]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    editor::enable_scene_fog(scene, history, true);
    REQUIRE(history.undo_count() == 1);

    history.begin_environment_edit(scene.registry());
    for (const float density : {0.02F, 0.05F, 0.1F, 0.3F}) {
        editor::set_scene_fog(scene, history, fog_with(density));
    }
    history.end_environment_edit();
    CHECK(history.undo_count() == 2);
    REQUIRE(history.undo(scene, selection));
    CHECK(scene.fog() == FogSettings{});
    REQUIRE(history.redo(scene, selection));
    CHECK(scene.fog()->density == 0.3F);

    // A drag that ends where it began records nothing.
    history.begin_environment_edit(scene.registry());
    editor::set_scene_fog(scene, history, fog_with(0.9F));
    editor::set_scene_fog(scene, history, fog_with(0.3F));
    history.end_environment_edit();
    CHECK(history.undo_count() == 2);

    // A sky change inside the same bracket is its own entry.
    history.begin_environment_edit(scene.registry());
    editor::set_scene_fog(scene, history, fog_with(0.4F));
    editor::enable_scene_sky(scene, history, true);
    history.end_environment_edit();
    CHECK(history.undo_count() == 4);
    REQUIRE(history.undo(scene, selection));
    CHECK_FALSE(scene.sky().has_value());
    CHECK(scene.fog()->density == 0.4F);
}

TEST_CASE("authored fog saves and loads unchanged", "[editor][fog]") {
    const TempDir dir("aurore-editor-fog");
    const FogSettings edge{.density = aurore::world::kMaxAuthoredFogDensity,
                           .base_height = -3.25F,
                           .height_falloff = aurore::world::kMaxAuthoredFogHeightFalloff,
                           .albedo = {0.0F, 0.37F, 1.0F},
                           .anisotropy = -world::kFogMaxAnisotropy,
                           .noise_strength = 0.0F,
                           .noise_scale = aurore::world::kMinAuthoredFogNoiseScale,
                           .volumetric_distance = world::kFogMaxVolumetricDistance};
    for (const std::optional<FogSettings>& fog :
         {std::optional<FogSettings>{}, std::optional<FogSettings>{FogSettings{}},
          std::optional<FogSettings>{fog_with(0.0F, world::kFogMaxAnisotropy)},
          std::optional<FogSettings>{edge}}) {
        scene_io::Scene scene;
        editor::EditHistory history;
        editor::set_scene_fog(scene, history, fog);
        const auto path = dir.root / "fog.json";
        REQUIRE(scene.save(path));
        scene_io::Scene loaded;
        REQUIRE(loaded.load(path));
        CHECK(loaded.fog() == scene.fog());
    }
}

// 0038:T002 (ADR-0037 section 5): the fog drifts with the scene's wind, authored on its own.
TEST_CASE("the scene wind is one undo step, clamped, and refuses values that are not finite",
          "[editor][fog][wind]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    const world::WindSettings original = scene.wind();

    editor::set_scene_wind(scene, history,
                           world::WindSettings{.velocity = {2.0F, 0.0F, -3.0F}, .gustiness = 4.0F});
    CHECK(scene.wind().velocity == std::array<float, 3>{2.0F, 0.0F, -3.0F}); // kept
    CHECK(scene.wind().gustiness == 1.0F);                                   // clamped
    const world::WindSettings authored = scene.wind();

    // Equal values and non-finite values record nothing.
    editor::set_scene_wind(scene, history, authored);
    editor::set_scene_wind(scene, history,
                           world::WindSettings{.velocity = {kNaN, 0.0F, 0.0F}, .gustiness = 0.5F});
    editor::set_scene_wind(scene, history,
                           world::WindSettings{.velocity = {1.0F, 0.0F, 0.0F}, .gustiness = kInf});
    CHECK(scene.wind() == authored);

    REQUIRE(history.undo(scene, selection));
    CHECK(scene.wind() == original);
    CHECK_FALSE(history.can_undo());
    REQUIRE(history.redo(scene, selection));
    CHECK(scene.wind() == authored);

    // A drag merges into one step.
    history.begin_environment_edit(scene.registry());
    for (const float x : {3.0F, 4.0F, 5.0F}) {
        editor::set_scene_wind(scene, history,
                               world::WindSettings{.velocity = {x, 0.0F, 0.0F}, .gustiness = 0.5F});
    }
    history.end_environment_edit();
    CHECK(scene.wind().velocity[0] == 5.0F);
    REQUIRE(history.undo(scene, selection));
    CHECK(scene.wind() == authored);
}

TEST_CASE("the renderer's fog drifts with the scene wind of a version 4 file",
          "[editor][fog][wind]") {
    const TempDir dir("aurore-editor-fog-v4");
    const auto path = dir.root / "fog_v4.json";
    aurore::test::write_text_file(path, R"({"version": 4, "entities": [], "fog": {
        "density": 0.04, "base_height": 0.0, "height_falloff": 0.15, "albedo": [1.0, 1.0, 1.0],
        "anisotropy": 0.6, "noise_strength": 0.4, "noise_scale": 8.0, "wind": [1.0, 0.0, 0.5],
        "volumetric_distance": 128.0}})");
    scene_io::Scene scene;
    REQUIRE(scene.load(path));

    const auto fog = editor::fog_settings_for(editor::scene_air(scene));
    REQUIRE(fog.has_value());
    CHECK(fog->wind.x == 1.0F);
    CHECK(fog->wind.y == 0.0F);
    CHECK(fog->wind.z == 0.5F);
    CHECK(fog->density == 0.04F);
}
