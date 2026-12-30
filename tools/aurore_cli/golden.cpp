#include "golden.hpp"

#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "cli.hpp"
#include "golden_diff.hpp"
#include "host.hpp"

// The standalone CLI does not link the engine or the editor.
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_WINDOWS_UTF8 // stbi_info and stbi_load take a UTF-8 file name
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define STB_IMAGE_WRITE_STATIC
#define STBIW_WINDOWS_UTF8 // stbi_write_png takes a UTF-8 file name
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

namespace aurore::cli {
namespace {
namespace fs = std::filesystem;
using Json = nlohmann::json;
// The UTF-8 form of a path; the CLI does not link aurore::core (its to_utf8 does the same).
std::string utf8(const fs::path& path) {
    const std::u8string text = path.u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
}

std::string generic_utf8(const fs::path& path) {
    const std::u8string text = path.generic_u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
}

constexpr int kWidth = 1920;
constexpr int kHeight = 1080;
constexpr int kPixels = kWidth * kHeight;
const fs::path kSuite = "tests/golden";

std::vector<std::uint8_t> read_png(const fs::path& path) {
    const auto filename = utf8(path);
    int width = 0;
    int height = 0;
    int channels = 0;
    if (!stbi_info(filename.c_str(), &width, &height, &channels) || width != kWidth ||
        height != kHeight || channels != 4 || stbi_is_16_bit(filename.c_str())) {
        throw std::runtime_error("expected 1920x1080 RGBA8 PNG (check git lfs pull): " + filename);
    }
    const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> rgb(
        stbi_load(filename.c_str(), &width, &height, &channels, 3), stbi_image_free);
    if (!rgb || width != kWidth || height != kHeight) {
        throw std::runtime_error("cannot decode " + filename);
    }
    return {rgb.get(), rgb.get() + kPixels * 3};
}

void check_name(const std::string& value) {
    if (value.empty() ||
        value.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos) {
        throw std::invalid_argument("invalid golden fixture name");
    }
}

int limit(const Json& value, int maximum) {
    if (!value.is_number_unsigned() || value > maximum) {
        throw std::invalid_argument("invalid golden threshold");
    }
    return value.get<int>();
}

// The frames of a case, the last one captured. A case with `play` starts Play and holds the input
// of each of its steps for a number of frames; the others show the scene as it was saved, at frame
// 8 or at their own `frame`, for what takes longer to settle (KI-0034).
Json scenario_of(const Json& fixture) {
    auto frames = Json::array({{{"frame", 0}, {"commands", fixture.at("commands")}}});
    int last = limit(fixture.value("frame", Json(8U)), 600);
    if (last < 1) {
        throw std::invalid_argument("a golden case cannot capture frame 0");
    }
    if (fixture.contains("play")) {
        last = 1;
        auto commands = Json::array();
        commands.push_back({{"name", "play.play"}});
        frames.push_back({{"frame", last}, {"commands", commands}});
        for (const Json& step : fixture.at("play")) {
            const int held = limit(step.at("frames"), 600);
            for (int i = 0; i < held; ++i) {
                frames.push_back(
                    {{"frame", ++last}, {"input", step.value("input", Json::object())}});
            }
        }
        ++last;
    }
    frames.push_back({{"frame", last}, {"capture", true}, {"heatmap", fixture.at("heatmap")}});
    return frames;
}

// The image of the case.
fs::path capture(const fs::path& project, const fs::path& out, const Json& fixture,
                 const GoldenRequest& request) {
    const auto scene = fixture.at("scene").get<std::string>();
    check_name(scene);
    const auto source = project / "Assets" / "Scenes" / (scene + ".json");
    const auto script = out / "scenario.json";
    const auto frames = scenario_of(fixture);
    fs::create_directory(out);
    std::ofstream file(script);
    file << frames.dump(2);
    file.close();
    std::vector<std::string> options{"--scenario", utf8(script), "--project", utf8(project),
                                     "--scene",    utf8(source), "--out",     utf8(out)};
    const auto add_switch = [&](const char* name, const std::optional<std::string>& value) {
        if (value) {
            options.insert(options.end(), {name, *value});
        }
    };
    add_switch("--transient-memory", request.transient_memory);
    add_switch("--async-compute", request.async_compute);
    if (!file || launch_editor(options) != 0) {
        throw std::runtime_error("replay failed, see " + utf8(out / "editor.log"));
    }
    return out / std::format("frame-{:05}.png", frames.back().at("frame").get<int>());
}

void write_map(const fs::path& path, const PixelDiff& diff, Json& result, const char* key) {
    const auto map = utf8(path);
    if (diff.map.size() != kPixels * 3 ||
        !stbi_write_png(map.c_str(), kWidth, kHeight, 3, diff.map.data(), kWidth * 3)) {
        throw std::runtime_error("cannot write " + map);
    }
    result[key] = map;
}

// Every pixel against the set of this host, and what is visible against the Windows set. On
// Windows they are one set and the pixels decide. Elsewhere both do (ADR-0052 Decision 2).
// `windows_pending` names the task that will add the Windows image of a new case, or renew that of
// a changed one: until then only the set of this host decides, and the report says so.
// `hosts_differ` names the known issue that makes a case differ visibly between the hosts: what is
// visible is reported, but does not decide.
Json compare(const std::string& name, const fs::path& image, const GoldenSet& set, int count,
             int peak, const std::string& windows_pending, const std::string& hosts_differ) {
    const auto actual = read_png(image);
    const auto out = image.parent_path();
    const bool own_set = !set.folder.empty();
    const bool with_windows = !own_set || windows_pending.empty();
    const auto windows =
        with_windows ? read_png(kSuite / (name + ".png")) : std::vector<std::uint8_t>{};
    Json result = {{"passed", true}};
    if (set.not_exact.empty()) {
        const auto diff = compare_rgb(
            own_set ? read_png(kSuite / set.folder / (name + ".png")) : windows, actual);
        result["changed"] = diff.changed;
        result["max_error"] = diff.peak;
        result["mean_error"] = diff.mean;
        if (!diff.passes(static_cast<std::size_t>(count), peak)) {
            result["passed"] = false;
            write_map(out / "difference.png", diff, result, "map");
        }
    }
    if (!with_windows) {
        result["windows"] = "not compared: pending " + windows_pending;
        return result;
    }
    const auto flip = flip_rgb(windows, actual, kWidth, kHeight);
    result["flip_mean"] = flip.mean;
    result["flip_worst_tile"] = {
        {"value", flip.worst_tile}, {"x", flip.tile_x}, {"y", flip.tile_y}};
    if (own_set && !hosts_differ.empty()) {
        result["windows"] = "does not decide: " + hosts_differ;
        return result;
    }
    if (own_set && !flip.passes(kMaxFlipTile)) {
        result["passed"] = false;
        write_map(out / "difference-windows.png", compare_rgb(windows, actual), result,
                  "windows_map");
    }
    return result;
}

} // namespace

fs::path create_run_folder(const fs::path& parent, std::int64_t stamp) {
    fs::create_directories(parent);
    for (;; ++stamp) {
        fs::path folder = parent / ("golden-" + std::to_string(stamp));
        // False when it exists, so only one run gets each name.
        if (fs::create_directory(folder)) {
            return folder;
        }
    }
}

int golden(std::span<const std::string> args, std::ostream& output) {
    Json report = Json::object();
    try {
        const GoldenRequest request = parse_golden(args);
        const bool update = request.update;
        const std::optional<std::string>& scene = request.scene;
        const GoldenSet set = golden_set();
        if (update && !set.not_exact.empty()) {
            throw std::runtime_error("cannot update the references: " + set.not_exact);
        }
        static_cast<void>(editor_program()); // before any copy of the project
        const auto suite = Json::parse(std::ifstream(kSuite / "suite.json"));
        if (!suite.is_object() || suite.size() < 8 || suite.size() > 24) {
            throw std::invalid_argument(
                "expected 8-24 golden cases in tests/golden (run from repository root)");
        }
        if (scene && !suite.contains(*scene)) {
            throw std::invalid_argument("unknown golden scene: " + *scene);
        }
        const auto work =
            create_run_folder("build", std::chrono::system_clock::now().time_since_epoch().count());
        report["output"] = generic_utf8(work);
        if (!set.folder.empty()) {
            report["max_flip_tile"] = kMaxFlipTile;
        }
        if (!set.not_exact.empty()) {
            report["exact"] = "not compared: " + set.not_exact;
        }
        const auto project = work / "Sandbox";
        fs::copy("projects/Sandbox", project, fs::copy_options::recursive);
        bool passed = true;
        std::map<std::string, fs::path> images;
        for (const auto& [name, fixture] : suite.items()) {
            if (scene && name != *scene) {
                continue;
            }
            check_name(name);
            // A case may have limits of its own for the set of a host (KI-0029).
            const auto host = utf8(set.folder);
            const Json& limits =
                !host.empty() && fixture.contains(host) ? fixture.at(host) : fixture;
            const int count = limit(limits.at("max_changed"), kPixels);
            const int peak = limit(limits.at("max_error"), 255);
            const auto out = work / name;
            std::cerr << "Rendering " << name << '\n';
            const auto image = capture(project, out, fixture, request);
            if (update) {
                static_cast<void>(read_png(image));
                images[name] = image;
                continue;
            }
            auto result = compare(name, image, set, count, peak,
                                  fixture.value("windows_pending", std::string()),
                                  fixture.value("hosts_differ", std::string()));
            passed = passed && result.at("passed").get<bool>();
            report["scenes"][name] = std::move(result);
        }
        // Only the fresh copy created in this run. Keep the captures, logs and scripts.
        fs::remove_all(project);
        // Never start replacing references until every replay and decode succeeded.
        if (update) {
            const auto references = kSuite / set.folder;
            fs::create_directories(references);
            for (const auto& [name, image] : images) {
                fs::copy_file(image, references / (name + ".png"),
                              fs::copy_options::overwrite_existing);
                report["updated"].push_back(name);
            }
        }
        report["passed"] = passed;
        output << report.dump() << '\n';
        return passed ? 0 : 1;
    } catch (const std::exception& ex) {
        report["error"] = ex.what();
        report["passed"] = false;
        output << report.dump() << '\n';
        return 2;
    }
}
} // namespace aurore::cli
