// 0052:T010 (ADR-0055): the committed cloud scene in the Sandbox project,
// `projects/Sandbox/Assets/Scenes/cloud_scene.json`: the committed terrain scene under the six
// ready weather states, with a sequence that shows each in turn in Play.
//
// The hidden case "[.][cloud-scene-generate]" writes it; run it only to change the scene on
// purpose:
//   scripts/dev.sh build && build/macos-debug/tests/aurore_cpu_tests "[cloud-scene-generate]"

#include <aurore/core/utf8.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/weather.hpp>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

using aurore::scene_io::Scene;
using aurore::world::Weather;

namespace {

namespace fs = std::filesystem;

// Seconds in each state and between two.
constexpr float kHold = 20.0F;
constexpr float kTransition = 20.0F;

fs::path scene_path(const char* name) {
    return fs::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets" / "Scenes" / name;
}

Weather scene_weather() {
    Weather weather = aurore::world::ready_weather();
    // Its golden cases are about the sky: only rain and snow fall in it (0053:T009).
    for (aurore::world::WeatherState& state : weather.states) {
        const auto& particles = state.conditions.particles;
        state.conditions.particles = {.rain = particles.rain, .snow = particles.snow};
    }
    for (std::uint32_t i = 0; i < weather.states.size(); ++i) {
        weather.sequence.push_back({.state = i, .hold = kHold, .transition = kTransition});
    }
    return weather;
}

void build_cloud_scene(Scene& scene) {
    REQUIRE(scene.load(scene_path("terrain_scene.json")));
    scene.set_weather(scene_weather());
}

// The bytes of a file, of a text without its CRs (Scene::save writes CRLF on Windows).
std::string file_bytes(const fs::path& path, bool text) {
    std::ifstream in(path, std::ios::binary);
    std::string bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (text) {
        std::erase(bytes, '\r');
    }
    return bytes;
}

std::vector<fs::path> sidecars(const fs::path& scene) {
    std::vector<fs::path> found;
    const std::string prefix = aurore::core::to_utf8(scene.stem()) + ".terrain";
    for (const auto& entry : fs::directory_iterator(scene.parent_path())) {
        if (aurore::core::to_utf8(entry.path().filename()).starts_with(prefix)) {
            found.push_back(entry.path().filename());
        }
    }
    std::ranges::sort(found);
    return found;
}

} // namespace

TEST_CASE("Write the cloud scene", "[.][cloud-scene-generate]") {
    Scene scene;
    build_cloud_scene(scene);
    REQUIRE(scene.save(scene_path("cloud_scene.json")));
}

TEST_CASE("The cloud scene is reproducible byte for byte (line endings aside)",
          "[weather][cloud-scene]") {
    const fs::path directory = fs::temp_directory_path() / "aurore_cloud_scene_test";
    fs::remove_all(directory);
    fs::create_directories(directory);
    const fs::path committed = scene_path("cloud_scene.json");
    const fs::path generated = directory / committed.filename();
    Scene scene;
    build_cloud_scene(scene);
    REQUIRE(scene.save(generated));

    CHECK(file_bytes(generated, true) == file_bytes(committed, true));
    const std::vector<fs::path> files = sidecars(generated);
    CHECK(files == sidecars(committed));
    REQUIRE(files.size() == 2);
    for (const fs::path& file : files) {
        INFO(file.string());
        CHECK(file_bytes(directory / file, false) ==
              file_bytes(committed.parent_path() / file, false));
    }
    std::error_code ignored;
    fs::remove_all(directory, ignored);
}

TEST_CASE("The committed cloud scene shows every ready state in turn", "[weather][cloud-scene]") {
    Scene scene;
    REQUIRE(scene.load(scene_path("cloud_scene.json")));
    REQUIRE(scene.weather().has_value());
    const Weather& weather = *scene.weather();
    CHECK(weather == scene_weather());
    REQUIRE(weather.states.size() == 6);
    for (std::size_t i = 0; i < weather.states.size(); ++i) {
        INFO(weather.states[i].name);
        const double middle = (static_cast<double>(i) * (kHold + kTransition)) + (kHold * 0.5);
        CHECK(aurore::world::weather_at(weather, middle) == weather.states[i].conditions);
    }
}
