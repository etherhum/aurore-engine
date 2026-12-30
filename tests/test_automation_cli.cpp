// The real `aurore` tool against the fixture, two processes over the endpoint of the host.

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "../editor/automation_rpc.hpp"
#include "../tools/aurore_cli/dispatch.hpp"
#include "../tools/aurore_cli/golden.hpp"
#include "../tools/aurore_cli/pipe_client.hpp"
#include "host_process.hpp"
#include "mcp_png.hpp"
#include "test_scratch.hpp"

namespace {

using aurore::shader_system::run_process;
using nlohmann::json;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

fs::path scratch(const std::string& name) {
    const auto folder = aurore::test::process_scratch_root() / "automation";
    fs::create_directories(folder);
    return folder / name;
}

// Without the line of an earlier fixture.
fs::path fresh(const std::string& name) {
    const auto path = scratch(name);
    fs::remove(path);
    return path;
}

std::string utf8(const fs::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

std::string content(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

struct Outcome {
    std::optional<int> code;
    json reply;
};

Outcome aurore_tool(std::vector<std::string> arguments) {
    arguments.insert(arguments.begin(), AURORE_CLI);
    const auto log = scratch("cli.log");
    const auto code = run_process(arguments, log, {});
    return {code, json::parse(content(log))};
}

class Fixture {
public:
    explicit Fixture(const std::string& log = "fixture.log") : log_(fresh(log)) {
        const auto deadline = std::chrono::steady_clock::now() + 20s;
        while (std::chrono::steady_clock::now() < deadline) {
            const auto text = content(log_);
            if (text.ends_with('\n')) {
                const auto line = json::parse(text);
                pid = std::to_string(line.at("pid").get<std::uint32_t>());
                endpoint = line.at("endpoint").get<std::string>();
                return;
            }
            std::this_thread::sleep_for(5ms);
        }
        throw std::runtime_error("The automation fixture did not start: " + content(log_));
    }

    // Its exit code, once it ends by itself.
    std::optional<int> wait() {
        REQUIRE(ended_.wait_for(20s) == std::future_status::ready);
        return ended_.get();
    }
    std::optional<int> kill() {
        stop_.request_stop();
        return wait();
    }

    std::string pid;
    std::string endpoint;

private:
    fs::path log_;
    std::stop_source stop_;
    std::future<std::optional<int>> ended_ = std::async(std::launch::async, [this] {
        return run_process(std::vector<std::string>{AURORE_AUTOMATION_FIXTURE}, log_,
                           stop_.get_token());
    });
    // Destroyed first: ends the process, then removes the endpoint a killed one leaves in the
    // user's own folder.
    struct Cleanup {
        Fixture& fixture;
        ~Cleanup() {
            fixture.stop_.request_stop();
            if (fixture.ended_.valid()) {
                fixture.ended_.wait();
            }
#ifndef _WIN32
            std::error_code ignored;
            fs::remove(fixture.endpoint, ignored);
#endif
        }
    } cleanup_{*this};
};

} // namespace

TEST_CASE("The aurore tool drives another process through its endpoint and frame thread",
          "[cli][automation]") {
    Fixture fixture;
    // Quotes, spaces, dollars and accents reach the command as they are: no shell expands them.
    const std::string text = "a \"b\" $HOME `id` *; \xC3\xA9";
    const auto echo =
        aurore_tool({"--pid", fixture.pid, "run", "fixture.echo", json{{"text", text}}.dump()});
    CHECK(echo.code == 0);
    CHECK(echo.reply.at("result").at("data").at("text") == text);
    CHECK(echo.reply.at("frame") > 0);

    const auto waited = aurore_tool({"--pid", fixture.pid, "wait-frames", "5"});
    CHECK(waited.code == 0);
    CHECK(waited.reply.at("id") > 1);

    const auto path = scratch("") / fs::path(u8"captur\u00e9 image.png");
    const auto captured = aurore_tool({"--pid", fixture.pid, "capture", utf8(path)});
    CHECK(captured.code == 0);
    CHECK(content(path) == mcp_test::kPngBytes);

    const auto quit = aurore_tool({"--pid", fixture.pid, "run", "fixture.quit"});
    CHECK(quit.code == 0);
    CHECK(quit.reply.at("result").at("message") == "Quitting");
    CHECK(fixture.wait() == 0);
#ifndef _WIN32
    CHECK_FALSE(fs::exists(fixture.endpoint));
#endif
}

TEST_CASE("The aurore tool reports what the other process cannot do and never a success",
          "[cli][automation]") {
    Fixture fixture;
    const auto scene = aurore_tool({"--pid", fixture.pid, "scene", "new"});
    CHECK(scene.code == 1);
    CHECK(scene.reply.at("error").at("code") == -32601);

    const auto invalid = aurore_tool({"--pid", fixture.pid, "run", "fixture.echo", "{}"});
    CHECK(invalid.code == 1);
    CHECK(invalid.reply.at("error").at("code") == -32602);

    CHECK(aurore_tool({"--pid", fixture.pid, "scene"}).code == 2);
    CHECK(aurore_tool({"scenario", "run"}).code == 2);
    CHECK(aurore_tool({"golden", "compare", "--scene"}).code == 2);
}

TEST_CASE("Golden runs started together never share a folder", "[cli][golden]") {
    const fs::path parent = aurore::test::process_scratch_root() / "golden runs";
    constexpr std::size_t kRuns = 8;
    constexpr std::size_t kFolders = 25;
    std::vector<std::future<std::vector<fs::path>>> runs;
    runs.reserve(kRuns);
    for (std::size_t run = 0; run < kRuns; ++run) {
        runs.push_back(std::async(std::launch::async, [&parent] {
            std::vector<fs::path> mine;
            mine.reserve(kFolders);
            for (std::size_t i = 0; i < kFolders; ++i) {
                mine.push_back(aurore::cli::create_run_folder(parent, 1000)); // the same instant
            }
            return mine;
        }));
    }
    std::set<fs::path> all;
    for (auto& run : runs) {
        for (const auto& folder : run.get()) {
            CHECK(fs::is_directory(folder));
            all.insert(folder);
        }
    }
    CHECK(all.size() == kRuns * kFolders);
    CHECK(all.contains(parent / "golden-1000"));
}

TEST_CASE("Two endpoints serve their own clients at the same time", "[cli][automation]") {
    Fixture first("first.log");
    Fixture second("second.log");
    REQUIRE(first.pid != second.pid);
    REQUIRE(first.endpoint != second.endpoint);
    for (const Fixture* fixture : {&first, &second}) {
        aurore::cli::PipeClient client(static_cast<std::uint32_t>(std::stoul(fixture->pid)));
        CHECK(std::to_string(client.pid()) == fixture->pid);
        const auto reply = json::parse(client.exchange(json{
            {"jsonrpc", "2.0"},
            {"id", 1},
            {"method", "fixture.echo"},
            {"params", {{"text", fixture->pid}}}}.dump()));
        CHECK(reply.at("result").at("data").at("text") == fixture->pid);
    }
    CHECK(aurore_tool({"--pid", first.pid, "run", "fixture.quit"}).code == 0);
    CHECK(first.wait() == 0);
    CHECK(aurore_tool({"--pid", second.pid, "run", "editor.frame"}).code == 0);
}

TEST_CASE("The MCP bridge lists and calls the commands of another process", "[cli][automation]") {
    Fixture fixture;
    const auto call = [](int id, std::string_view tool, json arguments) {
        return json{{"jsonrpc", "2.0"},
                    {"id", id},
                    {"method", "tools/call"},
                    {"params", {{"name", tool}, {"arguments", std::move(arguments)}}}}
                   .dump() +
               "\n";
    };
    std::istringstream input(
        R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"test","version":"1"}}})"
        "\n"
        R"({"jsonrpc":"2.0","method":"notifications/initialized"})"
        "\n"
        R"({"jsonrpc":"2.0","id":2,"method":"tools/list"})"
        "\n" +
        call(3, "fixture_echo", {{"text", "through MCP"}}) +
        call(4, "wait_frames", {{"count", 3}}) + call(5, "capture_view", json::object()));
    std::ostringstream output;
    REQUIRE(aurore::cli::bridge(static_cast<std::uint32_t>(std::stoul(fixture.pid)), input,
                                output) == 0);
    std::vector<json> replies;
    std::istringstream lines(output.str());
    for (std::string line; std::getline(lines, line);) {
        replies.push_back(json::parse(line));
    }
    REQUIRE(replies.size() == 5);
    CHECK(replies[1].at("result").at("tools").size() == 6);
    const auto& echoed = replies[2].at("result");
    CHECK_FALSE(echoed.at("isError"));
    CHECK(echoed.at("content").at(0).at("text").get<std::string>().contains("through MCP"));
    CHECK_FALSE(replies[3].at("result").at("isError"));
    const auto& captured = replies[4].at("result");
    CHECK_FALSE(captured.at("isError"));
    CHECK(captured.at("content").at(1).at("data").get<std::string>() == mcp_test::kPngBase64);
}

#ifndef _WIN32
// A copy of the tool with a shell script for an editor, in a repository of its own.
class FakeRepository {
public:
    FakeRepository() {
        fs::remove_all(root);
        fs::create_directories(root / "tests/golden/metal");
        fs::create_directories(root / "projects/Sandbox/Assets/Scenes");
        fs::copy_file(golden / "suite.json", root / "tests/golden/suite.json");
        fs::copy_file(AURORE_CLI, root / "aurore");
        const auto editor = root / "aurore_editor";
        std::ofstream(editor) << R"sh(#!/bin/sh
echo "a line that must not reach the JSON"
[ -n "$FAKE_SIGNAL" ] && kill -"$FAKE_SIGNAL" $$
printf '%s\n' "$@" > arguments.txt
while [ $# -gt 0 ]; do
    [ "$1" = --out ] && [ -n "$FAKE_IMAGE" ] &&
        cp "$FAKE_IMAGE" "$2/$(printf 'frame-%05d.png' \
            "$(sed -n 's/.*"frame": \([0-9]*\).*/\1/p' "$2/scenario.json" | tail -n 1)")"
    shift
done
exit "${FAKE_EXIT:-0}"
)sh";
        fs::permissions(editor, fs::perms::owner_all);
    }

    // The two references of the case `noon`.
    void references(const std::string& windows, const std::string& mac) const {
        constexpr auto kOverwrite = fs::copy_options::overwrite_existing;
        fs::copy_file(image(windows), root / "tests/golden/noon.png", kOverwrite);
        fs::copy_file(image(mac), root / "tests/golden/metal/noon.png", kOverwrite);
    }

    // The tool in this repository with more variables, then its arguments.
    Outcome run(const std::vector<std::string>& variables,
                const std::vector<std::string>& arguments) const {
        std::vector<std::string> line{"/bin/sh",  "-c", R"(cd "$0" && exec env "$@")",
                                      utf8(root), "-u", "MTL_SHADER_VALIDATION"};
        line.insert(line.end(), variables.begin(), variables.end());
        line.push_back(utf8(root / "aurore"));
        line.insert(line.end(), arguments.begin(), arguments.end());
        const auto log = scratch("fake.log");
        const auto code = run_process(line, log, {});
        const auto text = content(log);
        const auto last = text.rfind('\n', text.size() - 2);
        return {code, json::parse(last == std::string::npos ? text : text.substr(last + 1))};
    }

    Outcome noon(const std::string& rendered, const std::string& variable = "A=1") const {
        return run({"FAKE_IMAGE=" + utf8(image(rendered)), variable},
                   {"golden", "compare", "--scene", "noon"});
    }

    static fs::path image(const std::string& name) {
        return golden / (name + ".png");
    }

    static inline const fs::path golden = AURORE_GOLDEN_DIR;
    const fs::path root = scratch("d\xC3\xA9p\xC3\xB4t \"a\" $b");
};

TEST_CASE("Scenarios launch the editor beside the tool and never take a crash for a pass",
          "[cli][automation]") {
    const FakeRepository repository;
    const std::string file = "sc\xC3\xA8ne 'x' $HOME.json";
    const auto passed = repository.run({"A=1"}, {"scenario", "run", file});
    CHECK(passed.code == 0);
    CHECK(passed.reply.at("exit_code") == 0);
    CHECK(content(repository.root / "arguments.txt") ==
          "--scenario\n" + file + "\n--out\n" + file + ".out\n");

    const auto failed = repository.run({"FAKE_EXIT=7"}, {"scenario", "run", file});
    CHECK(failed.code == 1);
    CHECK(failed.reply.at("exit_code") == 7);
    const auto crashed = repository.run({"FAKE_SIGNAL=SEGV"}, {"scenario", "run", file});
    CHECK(crashed.code == 2);
    CHECK(crashed.reply.at("error").get<std::string>().contains("Segmentation fault"));

    fs::remove(repository.root / "aurore_editor");
    const auto missing = repository.run({"A=1"}, {"scenario", "run", file});
    CHECK(missing.code == 2);
    CHECK(missing.reply.at("error").get<std::string>().contains("cannot find aurore_editor"));
    CHECK(aurore_tool({"run", "caf\xE9"}).code == 2);
}

TEST_CASE("Golden images on a Mac match their own set and look like the Windows set",
          "[cli][golden]") {
    const FakeRepository repository;
    const auto noon = [](const Outcome& outcome) { return outcome.reply.at("scenes").at("noon"); };
    repository.references("noon", "noon");
    const auto same = repository.noon("noon");
    CHECK(same.code == 0);
    CHECK(noon(same).at("changed") == 0);
    CHECK_FALSE(same.reply.contains("exact"));

    const auto different = repository.noon("sunset");
    CHECK(different.code == 1);
    CHECK(fs::is_regular_file(repository.root / noon(different).at("map").get<std::string>()));
    CHECK(noon(different).contains("windows_map"));

    // Its own reference followed a fault that is visible against Windows.
    repository.references("sunset", "noon");
    const auto drifted = repository.noon("noon");
    CHECK(drifted.code == 1);
    CHECK(noon(drifted).at("changed") == 0);
    CHECK(noon(drifted).at("flip_worst_tile").at("value") > drifted.reply.at("max_flip_tile"));

    // A known issue may name why the hosts differ: the value is reported, the Mac set decides.
    const auto file = repository.root / "tests/golden/suite.json";
    auto suite = json::parse(content(file));
    suite["noon"]["hosts_differ"] = "KI-0032";
    std::ofstream(file) << suite.dump();
    const auto known = repository.noon("noon");
    CHECK(known.code == 0);
    CHECK(noon(known).at("windows") == "does not decide: KI-0032");
    CHECK(noon(known).at("flip_worst_tile").at("value") > known.reply.at("max_flip_tile"));
    CHECK(repository.noon("sunset").code == 1);
    suite["noon"].erase("hosts_differ");
    std::ofstream(file) << suite.dump();

    // Shader validation changes pixels, so only what is visible counts.
    repository.references("noon", "sunset");
    CHECK(repository.noon("noon").code == 1);
    const auto validated = repository.noon("noon", "MTL_SHADER_VALIDATION=1");
    CHECK(validated.code == 0);
    CHECK(validated.reply.at("exact").get<std::string>().contains("not compared"));
    CHECK_FALSE(noon(validated).contains("changed"));
    CHECK(repository.noon("sunset", "MTL_SHADER_VALIDATION=1").code == 1);

    // A case may allow its Mac set more than the Windows set (KI-0029).
    suite["noon"]["metal"] = {{"max_changed", 1920 * 1080}, {"max_error", 255}};
    std::ofstream(file) << suite.dump();
    const auto allowed = repository.noon("noon");
    CHECK(allowed.code == 0);
    CHECK(noon(allowed).at("changed") > 0);
    suite["noon"]["metal"]["max_changed"] = 0;
    std::ofstream(file) << suite.dump();
    CHECK(repository.noon("noon").code == 1);

    // A new case has no Windows image until its task adds one, which it must name.
    std::filesystem::remove(repository.root / "tests/golden/noon.png");
    suite["noon"]["metal"]["max_changed"] = 1920 * 1080;
    std::ofstream(file) << suite.dump();
    CHECK(repository.noon("noon").code == 2);
    suite["noon"]["windows_pending"] = "0052:T011";
    std::ofstream(file) << suite.dump();
    const auto pending = repository.noon("noon");
    CHECK(pending.code == 0);
    CHECK(noon(pending).at("windows") == "not compared: pending 0052:T011");
    CHECK_FALSE(noon(pending).contains("flip_mean"));

    const auto crashed = repository.noon("noon", "FAKE_SIGNAL=ABRT");
    CHECK(crashed.code == 2);
    CHECK(crashed.reply.at("passed") == false);
}

TEST_CASE("A golden update on a Mac writes its own set only", "[cli][golden]") {
    const FakeRepository repository;
    repository.references("sunset", "sunset");
    const auto image = "FAKE_IMAGE=" + utf8(FakeRepository::image("noon"));
    const auto golden = repository.root / "tests/golden";
    const auto refused = repository.run({image, "MTL_SHADER_VALIDATION=1"}, {"golden", "update"});
    CHECK(refused.code == 2);
    CHECK(content(golden / "metal/noon.png") == content(FakeRepository::image("sunset")));

    const auto updated = repository.run({image}, {"golden", "update"});
    CHECK(updated.code == 0);
    CHECK(updated.reply.at("updated").size() == 24);
    CHECK(content(golden / "metal/noon.png") == content(FakeRepository::image("noon")));
    CHECK(content(golden / "metal/fog.png") == content(FakeRepository::image("noon")));
    CHECK(content(golden / "noon.png") == content(FakeRepository::image("sunset")));
    CHECK_FALSE(fs::exists(golden / "fog.png"));
}

TEST_CASE("A golden case with Play holds its input and captures the frame after it",
          "[cli][golden]") {
    const FakeRepository repository;
    const auto file = repository.root / "tests/golden/suite.json";
    auto suite = json::parse(content(file));
    const json jump = {{"jump", true}};
    suite["noon"]["windows_pending"] = "a task";
    suite["noon"]["play"] = {{{"frames", 2}}, {{"frames", 3}, {"input", jump}}};
    std::ofstream(file) << suite.dump();
    repository.references("noon", "noon");
    const auto played = repository.noon("noon");
    CHECK(played.code == 0);
    const auto scenario = json::parse(content(
        repository.root / played.reply.at("output").get<std::string>() / "noon/scenario.json"));
    REQUIRE(scenario.size() == 8);
    CHECK(scenario.at(1).at("commands") == json::array({{{"name", "play.play"}}}));
    CHECK(scenario.at(3).at("input").empty());
    CHECK(scenario.at(4).at("input") == jump);
    CHECK(scenario.at(6).at("input") == jump);
    CHECK(scenario.at(7) == json{{"frame", 7}, {"capture", true}, {"heatmap", false}});

    suite["noon"]["play"] = {{{"frames", -1}}};
    std::ofstream(file) << suite.dump();
    CHECK(repository.noon("noon").code == 2);
}

TEST_CASE("A golden case without Play captures frame 8 or its own", "[cli][golden]") {
    const FakeRepository repository;
    const auto file = repository.root / "tests/golden/suite.json";
    auto suite = json::parse(content(file));
    repository.references("noon", "noon");
    const auto captured = [&] {
        const auto shown = repository.noon("noon");
        CHECK(shown.code == 0);
        const auto scenario = json::parse(content(
            repository.root / shown.reply.at("output").get<std::string>() / "noon/scenario.json"));
        CHECK(scenario.size() == 2);
        return scenario.back().at("frame").get<int>();
    };
    CHECK(captured() == 8);
    suite["noon"]["frame"] = 120;
    std::ofstream(file) << suite.dump();
    CHECK(captured() == 120);
    suite["noon"]["frame"] = 0;
    std::ofstream(file) << suite.dump();
    CHECK(repository.noon("noon").code == 2);
}

TEST_CASE("A killed process leaves an endpoint that is reported as unavailable",
          "[cli][automation]") {
    Fixture fixture;
    CHECK_FALSE(fixture.kill().has_value());
    REQUIRE(fs::exists(fixture.endpoint));
    const auto refused = aurore_tool({"--pid", fixture.pid, "run", "editor.frame"});
    CHECK(refused.code == 3);
    CHECK(refused.reply.at("error").at("message").get<std::string>().contains("unavailable"));
    // The client removes nothing.
    CHECK(fs::exists(fixture.endpoint));
}
#endif
