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
#ifdef _WIN32
    CHECK_FALSE(captured.at("isError"));
    CHECK(captured.at("content").at(1).at("data").get<std::string>() == mcp_test::kPngBase64);
#else
    // No editor renders on macOS yet.
    CHECK(captured.at("isError"));
    CHECK(captured.at("content").at(0).at("text").get<std::string>().contains("Windows editor"));
#endif
}

#ifndef _WIN32
TEST_CASE("Scenarios and golden images say that macOS has no editor", "[cli][automation]") {
    const auto scenario = aurore_tool({"scenario", "run", "replay.json"});
    CHECK(scenario.code == 2);
    CHECK(scenario.reply.at("error").get<std::string>().contains("Windows editor"));
    const auto golden = aurore_tool({"golden", "compare", "--scene", "grass"});
    CHECK(golden.code == 2);
    CHECK(golden.reply.at("passed") == false);
    CHECK(aurore_tool({"run", "caf\xE9"}).code == 2);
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
