#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <nlohmann/json.hpp>
#include <sstream>
#include <stb_image.h>
#include <stdexcept>
#include <string>
#include <vector>

#include "../editor/automation_rpc.hpp"
#include "../tools/aurore_cli/cli.hpp"
#include "../tools/aurore_cli/golden_diff.hpp"

TEST_CASE("Golden filters are explicit and cannot update a subset", "[cli][golden]") {
    const auto parse = [](const std::vector<std::string>& args) {
        return aurore::cli::parse_golden(args);
    };
    const auto all = parse({"golden", "compare"});
    CHECK_FALSE(all.update);
    CHECK_FALSE(all.scene);
    const auto one = parse({"golden", "compare", "--scene", "grass"});
    CHECK_FALSE(one.update);
    CHECK(one.scene == "grass");
    CHECK_FALSE(one.transient_memory);
    const auto pooled =
        parse({"golden", "compare", "--transient-memory", "pooled", "--scene", "fog"});
    CHECK(pooled.transient_memory == "pooled");
    CHECK(pooled.scene == "fog");
    CHECK_THROWS(parse({"golden", "compare", "--transient-memory", "shared"}));
    CHECK(parse({"golden", "compare", "--async-compute", "off"}).async_compute == "off");
    CHECK_THROWS(parse({"golden", "compare", "--async-compute", "no"}));
    CHECK_THROWS(parse({"golden", "update", "--transient-memory", "pooled"}));
    CHECK(parse({"golden", "update"}).update);
    CHECK_THROWS(parse({"golden", "update", "--scene", "grass"}));
    CHECK_THROWS(parse({"golden", "compare", "--scene"}));
    CHECK_THROWS(parse({"golden", "compare", "--scene", ""}));
    CHECK_THROWS(parse({"golden", "compare", "--scene", "grass", "--scene", "fog"}));
    CHECK_THROWS(parse({"golden", "compare", "--sceen", "fog"}));
}

TEST_CASE("Golden fixtures have full resolution LFS images and Sandbox scenes", "[cli][golden]") {
    namespace fs = std::filesystem;
    const fs::path sandbox = AURORE_DEFAULT_PROJECT_DIR;
    const auto folder = sandbox.parent_path().parent_path() / "tests/golden";
    const auto suite = nlohmann::json::parse(std::ifstream(folder / "suite.json"));
    REQUIRE(suite.is_object());
    REQUIRE(suite.size() >= 8);
    REQUIRE(suite.size() <= 24);
    for (const auto& [name, fixture] : suite.items()) {
        CAPTURE(name);
        const auto scene = fixture.at("scene").get<std::string>();
        CHECK(fs::is_regular_file(sandbox / "Assets/Scenes" / (scene + ".json")));
        // The Windows set, but for a case that names the task which will add its image, then the
        // Mac set (ADR-0052 Decision 2).
        std::vector<fs::path> images{folder / "metal" / (name + ".png")};
        if (!fixture.contains("windows_pending")) {
            images.push_back(folder / (name + ".png"));
        }
        for (const auto& png : images) {
            CAPTURE(png);
            std::ifstream file(png, std::ios::binary);
            std::array<unsigned char, 64> bytes{};
            REQUIRE(file.read(reinterpret_cast<char*>(bytes.data()), bytes.size()));
            int width = 0;
            int height = 0;
            int channels = 0;
            REQUIRE(stbi_info_from_memory(bytes.data(), static_cast<int>(bytes.size()), &width,
                                          &height, &channels));
            CHECK(width == 1920);
            CHECK(height == 1080);
            CHECK(channels == 4);
        }
    }
}

TEST_CASE("Golden comparison counts pixels once and enforces both limits", "[cli][golden]") {
    using aurore::cli::compare_rgb;
    const std::vector<std::uint8_t> a{0, 255, 1, 0, 0, 0};
    const std::vector<std::uint8_t> b{1, 235, 4, 0, 0, 0};
    const auto exact = compare_rgb(a, a);
    CHECK(exact.passes(0, 0));
    CHECK(exact.mean == 0);
    const auto diff = compare_rgb(a, b);
    CHECK(diff.changed == 1);
    CHECK(diff.peak == 20);
    CHECK(diff.mean == 4);
    CHECK(diff.map == std::vector<std::uint8_t>{16, 255, 48, 0, 0, 0});
    CHECK(diff.passes(1, 20));
    CHECK_FALSE(diff.passes(0, 20));
    CHECK_FALSE(diff.passes(1, 19));
    CHECK(compare_rgb(b, a).map == diff.map);
    CHECK_THROWS(compare_rgb(a, {}));
    CHECK_THROWS(compare_rgb({}, {}));
}

TEST_CASE("The FLIP scores are those of NVIDIA's tool", "[cli][golden]") {
    using aurore::cli::flip_rgb;
    using aurore::cli::kMaxFlipTile;
    constexpr int kWidth = 120;
    constexpr int kHeight = 100;
    const auto load = [](const char* name) {
        const std::string path = std::string(AURORE_FLIP_FIXTURES_DIR) + "/" + name;
        int width = 0;
        int height = 0;
        int channels = 0;
        const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> rgb(
            stbi_load(path.c_str(), &width, &height, &channels, 3), stbi_image_free);
        REQUIRE(rgb);
        REQUIRE(width == kWidth);
        REQUIRE(height == kHeight);
        return std::vector<std::uint8_t>(rgb.get(), rgb.get() + (kWidth * kHeight * 3));
    };
    const auto reference = load("reference.png");

    // Two backends that draw the same picture.
    const auto healthy = flip_rgb(reference, load("metal.png"), kWidth, kHeight);
    CHECK(healthy.mean == Catch::Approx(0.014771).margin(2e-6));
    CHECK(healthy.worst_tile == Catch::Approx(0.0377).margin(0.002));
    CHECK(healthy.tile_x == 40);
    CHECK(healthy.tile_y == 80);
    CHECK(healthy.passes(kMaxFlipTile));

    // A small fault: the mean stays below the limit, its tile does not.
    const auto fault = flip_rgb(reference, load("patch.png"), kWidth, kHeight);
    CHECK(fault.mean == Catch::Approx(0.022504).margin(2e-6));
    CHECK(fault.mean < kMaxFlipTile);
    CHECK(fault.worst_tile == Catch::Approx(0.3333).margin(0.002));
    CHECK(fault.tile_x == 80);
    CHECK(fault.tile_y == 80);
    CHECK_FALSE(fault.passes(kMaxFlipTile));

    const auto same = flip_rgb(reference, reference, kWidth, kHeight);
    CHECK(same.mean == 0);
    CHECK(same.passes(0));
    CHECK_THROWS(flip_rgb(reference, reference, kHeight, kHeight));
    CHECK_THROWS(flip_rgb(reference, {}, kWidth, kHeight));
    CHECK_THROWS(flip_rgb({}, {}, 0, 0));
}

namespace {

using nlohmann::json;
using Args = std::vector<std::string>;
constexpr auto kGuid = "5354415200000021";

json success(const json& id, std::uint64_t frame) {
    return {{"jsonrpc", "2.0"},
            {"id", id},
            {"frame", frame},
            {"result", {{"status", "ok"}, {"message", "one\nline"}, {"data", json::object()}}}};
}

json invoke(const Args& args, const aurore::cli::Exchange& exchange, int expected) {
    std::ostringstream stream;
    const auto code = aurore::cli::run(args, exchange, stream);
    const auto text = stream.str();
    INFO(text.substr(0, 256));
    REQUIRE(code == expected);
    auto output = json::parse(text);
    CHECK(text == output.dump() + "\n");
    CHECK(output.at("jsonrpc") == "2.0");
    return output;
}

struct Fixture {
    std::optional<std::uint32_t> target;
    std::vector<json> calls;
    json send(const Args& args, int expected = 0) {
        return invoke(
            args,
            [this](auto pid, std::string_view request) {
                target = pid;
                calls.push_back(json::parse(request));
                const auto& call = calls.back();
                CHECK(call.at("jsonrpc") == "2.0");
                CHECK(call.at("id") == calls.size());
                CHECK(call.at("params").is_object());
                return success(call.at("id"), 100 + 2 * calls.size()).dump();
            },
            expected);
    }
};

TEST_CASE("The CLI maps shortcuts to registered commands and prints one compact reply",
          "[editor][cli]") {
    const std::vector<std::pair<Args, std::string>> cases = {
        {{"scene", "new"}, "file.new_scene"},
        {{"scene", "save"}, "file.save_scene"},
        {{"entity", "query"}, "entity.query"},
        {{"entity", "create"}, "create.empty_entity"},
        {{"entity", "create", "empty"}, "create.empty_entity"},
        {{"entity", "create", "directional_light"}, "create.directional_light"},
        {{"entity", "create", "point_light"}, "create.point_light"},
        {{"entity", "create", "spot_light"}, "create.spot_light"},
        {{"entity", "create", "terrain"}, "create.terrain"},
        {{"entity", "create", "vegetation"}, "create.vegetation"},
        {{"camera", "frame"}, "edit.frame_selected"},
        {{"play", "start"}, "play.play"},
        {{"play", "pause"}, "play.pause"},
        {{"play", "step"}, "play.step"},
        {{"play", "stop"}, "play.stop"},
        {{"logs"}, "editor.logs"},
        {{"run", "commands.list"}, "commands.list"},
    };
    for (const auto& [args, method] : cases) {
        CAPTURE(args);
        Fixture fixture;
        CHECK(fixture.send(args) == success(1, 102));
        REQUIRE(fixture.calls.size() == 1);
        CHECK_FALSE(fixture.target.has_value());
        CHECK(fixture.calls.front().at("method") == method);
        CHECK(fixture.calls.front().at("params").empty());
    }
}

TEST_CASE("Scene and capture paths resolve on the client including spaces and UTF-8",
          "[editor][cli]") {
    const std::string scene = "My sc\xC3\xA8ne.json";
    const auto absolute = [](const std::string& path) {
        const auto text = std::filesystem::absolute(
                              std::filesystem::path(std::u8string(path.begin(), path.end())))
                              .u8string();
        return std::string(text.begin(), text.end());
    };
    const auto check = [&](const Args& args, const std::string& method, const std::string& path) {
        Fixture fixture;
        fixture.send(args);
        REQUIRE(fixture.calls.size() == 1);
        CHECK(fixture.calls.front().at("method") == method);
        CHECK(fixture.calls.front().at("params") == json{{"path", absolute(path)}});
    };
    check({"scene", "load", scene}, "file.load_scene", scene);
    check({"scene", "save", scene}, "file.save_scene_as", scene);
    check({"capture"}, "capture_view", "capture.png");
    check({"capture", "My capture.png"}, "capture_view", "My capture.png");
    check({"capture", "--window"}, "editor.capture", "window.png");
    check({"capture", "--window", "My window.png"}, "editor.capture", "My window.png");
}

TEST_CASE("CLI parameters preserve GUID strings, JSON types and an explicit editor PID",
          "[editor][cli]") {
    const auto check = [](Args args, const std::string& method, const json& params) {
        args.insert(args.begin(), {"--pid", "123"});
        Fixture fixture;
        fixture.send(args);
        REQUIRE(fixture.calls.size() == 1);
        CHECK(fixture.target == 123U);
        CHECK(fixture.calls.front().at("method") == method);
        CHECK(fixture.calls.front().at("params") == params);
    };
    check({"entity", "get", kGuid}, "entity.get", {{"guid", kGuid}});
    check({"entity", "delete", kGuid}, "entity.delete", {{"guid", kGuid}});
    check({"camera", "frame", kGuid}, "camera.frame", {{"guid", kGuid}});
    check({"entity", "set", kGuid, "Name", R"("A bright star")"}, "entity.set",
          {{"guid", kGuid}, {"component", "Name"}, {"value", "A bright star"}});
    check({"entity", "set", kGuid, "Light", R"({"color":[0.25,0.5,1]})"}, "entity.set",
          {{"guid", kGuid}, {"component", "Light"}, {"value", {{"color", {0.25, 0.5, 1}}}}});
    check({"camera", "set", R"({"distance":12})"}, "camera.set", {{"distance", 12}});
    check({"run", "test.any", R"({"toggle":true})"}, "test.any", {{"toggle", true}});
}

TEST_CASE("Waiting measures editor frames and prints only the final reply", "[editor][cli]") {
    Fixture fixture;
    CHECK(fixture.send({"wait-frames", "3"}) == success(3, 106));
    REQUIRE(fixture.calls.size() == 3);
    for (const auto& call : fixture.calls) {
        CHECK(call.at("method") == "editor.frame");
    }
    const auto stalled = invoke(
        {"wait-frames", "1"},
        [](auto, std::string_view request) {
            return success(json::parse(request).at("id"), 5).dump();
        },
        3);
    CHECK(stalled.at("error").at("code") == -32001);
}

TEST_CASE("Malformed invocations fail locally before opening a pipe", "[editor][cli]") {
    const std::vector<Args> cases = {
        {},
        {"--pid", "0", "logs"},
        {"--pid", "4294967296", "logs"},
        {"unknown"},
        {"scene", "load"},
        {"scene", "save", ""},
        {"scene", "load", std::string("a\0b", 3)},
        {"entity", "get", "123"},
        {"entity", "delete", "0000000000000000"},
        {"entity", "set", kGuid, "Name", "{"},
        {"entity", "create", "other"},
        {"camera", "frame", "oops"},
        {"camera", "set", "[]"},
        {"play", "unknown"},
        {"capture", "a", "b"},
        {"logs", "x"},
        {"wait-frames", "-1"},
        {"wait-frames", "0"},
        {"wait-frames", "1a"},
        {"wait-frames", "1000001"},
        {"run"},
        {"run", "x", "null"},
        {"run", "x", std::string(65, '[')},
    };
    for (const auto& args : cases) {
        CAPTURE(args);
        Fixture fixture;
        const auto reply = fixture.send(args, 2);
        CHECK(reply.at("id").is_null());
        CHECK(reply.at("error").at("code") == -32602);
        CHECK(fixture.calls.empty());
    }
    Fixture oversized;
    oversized.send({"run", std::string(aurore::editor::kAutomationLimit, 'x')}, 2);
    CHECK(oversized.calls.empty());
}

TEST_CASE("Editor refusals and RPC errors survive the CLI with exit code one", "[editor][cli]") {
    auto refused = success(1, 3);
    refused["result"]["status"] = "refused";
    const json error = {{"jsonrpc", "2.0"},
                        {"frame", 4},
                        {"id", 1},
                        {"error", {{"code", -32601}, {"message", "unknown"}}}};
    for (const auto& reply : {refused, error}) {
        CHECK(invoke(
                  {"play", "step"}, [&](auto, std::string_view) { return reply.dump(); }, 1) ==
              reply);
    }
}

TEST_CASE("Transport failures and invalid replies produce local errors", "[editor][cli]") {
    auto no_frame = success(1, 3);
    no_frame.erase("frame");
    auto ambiguous = success(1, 3);
    ambiguous["error"] = {{"code", -32601}, {"message", "unknown"}};
    auto bad_status = success(1, 3);
    bad_status["result"]["status"] = "maybe";
    const std::vector<std::string> replies = {
        "", "{}", "{", success(2, 3).dump(), no_frame.dump(), ambiguous.dump(), bad_status.dump()};
    for (const auto& text : replies) {
        const auto output = invoke({"logs"}, [&](auto, std::string_view) { return text; }, 3);
        CHECK(output.at("error").at("code") == -32001);
    }
    const auto output = invoke(
        {"logs"},
        [](auto, std::string_view) -> std::string { throw std::runtime_error("No editor"); }, 3);
    CHECK(output.at("error").at("message") == "No editor");
}

} // namespace
