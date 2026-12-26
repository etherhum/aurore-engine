#include <aurore/lighting/fog.hpp>
#include <aurore/physics/physics_backend.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/scene_renderer/vegetation_logic.hpp>

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <filesystem>
#include <limits>
#include <memory>
#include <stdexcept>
#include <vector>

#include "../editor/environment_state.hpp"
#include "../editor/play_session.hpp"
#include "../editor/scene_clock.hpp"
#include "../editor/selection_state.hpp"
#include "../editor/viewport_pick.hpp"

namespace {
namespace editor = aurore::editor;
using editor::SceneClock;

struct Sample {
    editor::RenderSize size;
    double seconds;
    double delta;
    float wind;
    double fog_x;
    double fog_z;
    bool operator==(const Sample&) const = default;
};

std::vector<Sample> sequence(double step, float wall_delta, editor::ViewportPoint panel) {
    aurore::scene_io::Scene scene;
    REQUIRE(scene.load(std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) /
                       "Assets/Scenes/vegetation_scene.json"));
    REQUIRE(scene.sky().has_value());
    const auto settings = editor::fog_settings_for(editor::scene_air(scene));
    REQUIRE(settings.has_value());
    glm::dvec3 offset{0.0};
    double before = 0.0;
    SceneClock clock(step, []() -> SceneClock::Steady::time_point {
        throw std::logic_error("Fixed frames must not sample the wall clock");
    });
    std::vector<Sample> samples;
    for (int i = 0; i < 120; ++i) {
        const auto delta = clock.begin_frame(wall_delta);
        const auto layout = editor::viewport_layout(panel, editor::RenderSize{1920, 1080});
        REQUIRE(layout.has_value());
        const double seconds = clock.seconds();
        offset = aurore::lighting::fog_noise_drift_after(offset, *settings, seconds - before);
        before = seconds;
        samples.push_back({layout->render, seconds, delta,
                           aurore::scene_renderer::wind_time_seconds(seconds), offset.x, offset.z});
        panel.x += 1.0F;
    }
    return samples;
}

TEST_CASE("Fixed scene inputs repeat across two loads with different panels and frame rates",
          "[editor][scene_clock]") {
    constexpr double step = aurore::physics::kFixedTickSeconds;
    const auto first = sequence(step, 0.2F, {500, 300});
    const auto second = sequence(step, 0.004F, {1600, 900});
    REQUIRE(first == second);
    CHECK(first.front().seconds == 0.0);
    CHECK(first.back().seconds == 119.0 * step);
    CHECK(first[60].delta == step);
    CHECK(first[60].size == editor::RenderSize{1920, 1080});
    CHECK(first[60].wind != first.front().wind);
    CHECK(first[60].fog_x != first.front().fog_x);
    CHECK(first[60].fog_z != first.front().fog_z);
}

TEST_CASE("A zero scene step freezes fog and wind without consuming wall time",
          "[editor][scene_clock]") {
    const auto frozen = sequence(0.0, 0.125F, {380, 600});
    CHECK(frozen.front().delta == 0.0F);
    for (const auto& frame : frozen) {
        CHECK(frame == frozen.front());
    }
}

TEST_CASE("The interactive clock samples once per frame and preserves platform deltas",
          "[editor][scene_clock]") {
    auto now = SceneClock::Steady::time_point{};
    SceneClock clock(std::nullopt, [&] { return now; });
    now += std::chrono::milliseconds(125);
    CHECK(clock.begin_frame(0.05F) == 0.05F);
    CHECK(clock.seconds() == 0.125);
    clock.begin_play();
    now += std::chrono::seconds(2);
    CHECK(clock.seconds() == 0.125);
    CHECK(clock.begin_frame(0.02F) == 0.02F);
    CHECK(clock.seconds(0.5) == 0.625);
    CHECK(clock.seconds() == 2.125);
}

TEST_CASE("Fixed deltas drive Play ticks and respect pause, step and stop",
          "[editor][scene_clock]") {
    auto scene = std::make_unique<aurore::scene_io::Scene>();
    editor::PlaySession play;
    editor::SelectionState selection;
    SceneClock clock(0.125);
    CHECK(clock.begin_frame(0.01F) == 0.125F);
    CHECK(clock.begin_frame(0.02F) == 0.125F);
    REQUIRE(play.play(scene, selection, [](auto&) {}).status == editor::PlayStartStatus::Started);
    clock.begin_play();
    for (int i = 0; i < 2; ++i) {
        REQUIRE(play.advance(scene, selection, clock.begin_frame(0.01F)).stepped);
    }
    CHECK(play.stats().ticks == 15);
    play.pause();
    const auto paused = clock.seconds(play.simulation_seconds());
    CHECK(paused == 0.375);
    CHECK_FALSE(play.advance(scene, selection, clock.begin_frame(0.2F)).stepped);
    CHECK(clock.seconds(play.simulation_seconds()) == paused);
    REQUIRE(play.step_once(scene, selection).stepped);
    CHECK(play.stats().ticks == 16);
    CHECK(clock.seconds(play.simulation_seconds()) > paused);
    REQUIRE(play.stop(scene, selection));
    CHECK(clock.seconds() == 0.5);
}

TEST_CASE("Five 10 ms frames reach the third Play tick", "[editor][scene_clock]") {
    auto scene = std::make_unique<aurore::scene_io::Scene>();
    editor::PlaySession play;
    editor::SelectionState selection;
    SceneClock clock(0.01);
    REQUIRE(play.play(scene, selection, [](auto&) {}).status == editor::PlayStartStatus::Started);
    clock.begin_play();
    for (int i = 0; i < 5; ++i) {
        play.advance(scene, selection, clock.begin_frame(0.2F));
    }
    CHECK(play.stats().ticks == 3);
    REQUIRE(play.stop(scene, selection));
}

TEST_CASE("A scene clock rejects deltas the simulation would discard", "[editor][scene_clock]") {
    CHECK_THROWS_AS(SceneClock(-0.1), std::invalid_argument);
    CHECK_THROWS_AS(SceneClock(0.251), std::invalid_argument);
    CHECK_THROWS_AS(SceneClock(std::numeric_limits<double>::quiet_NaN()), std::invalid_argument);
}
} // namespace
