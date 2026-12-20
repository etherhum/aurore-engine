#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

#include "../editor/automation_rpc.hpp"
#include "../editor/command_registry.hpp"
#include "../editor/session_commands.hpp"
#include "../tools/aurore_cli/mcp_stdio.hpp"
#include "../tools/aurore_cli/mcp_tools.hpp"
#include "fake_rhi.hpp"
#include "mcp_png.hpp"

namespace {

namespace editor = aurore::editor;
using editor::CommandResult;
using nlohmann::json;

// Keep the real registry, argument validation and pipe envelopes. Only the
// transport and the editor actions are simulated.
struct Endpoint {
    aurore::test::NullDevice device;
    aurore::render_graph::TransientPool transients{device};
    editor::CommandRegistry registry;
    aurore::cli::McpTools bridge;
    std::uint64_t frame = 0;
    int actions = 0;
    bool refuse = false;

    Endpoint() {
        editor::register_session_commands(registry, device, transients);
        editor::add_list_command(registry);
        registry.add(editor::Command{.spec = {.name = "sample.echo_value",
                                              .label = "Echo",
                                              .description = "Return the supplied value.",
                                              .arguments = {{.name = "value",
                                                             .type = editor::ArgumentType::Integer,
                                                             .required = true,
                                                             .description = "Value to return."}}},
                                     .disabled_reason = {},
                                     .execute = [this](const json& args) {
                                         ++actions;
                                         return refuse ? CommandResult::refused("Busy")
                                                       : CommandResult::success({}, args);
                                     }});
    }

    json handle(std::string_view method, const json& params) {
        return bridge.handle(method, params, [this](auto, std::string_view line) {
            ++frame;
            const auto request = editor::parse_automation(line, frame);
            if (!request) {
                return request.error();
            }
            const auto result = registry.run(request->method, request->params);
            return editor::automation_reply(*request, result, frame);
        });
    }

    json schema(std::string_view name) {
        const auto listing = handle("tools/list", json::object());
        const auto& tools = listing.at("tools");
        for (const auto& tool : tools) {
            if (tool.at("name").get_ref<const std::string&>() == name) {
                return tool.at("inputSchema");
            }
        }
        throw std::runtime_error("Missing MCP tool " + std::string(name));
    }

    json call(std::string_view name, const json& args = json::object()) {
        return handle("tools/call", {{"name", name}, {"arguments", args}});
    }
};

json text_reply(const json& result) {
    const auto& content = result.at("content").at(0);
    CHECK(content.at("type") == "text");
    return json::parse(content.at("text").get_ref<const std::string&>());
}

TEST_CASE("MCP derives tool names and argument schemas from the live registry", "[editor][mcp]") {
    Endpoint endpoint;
    const auto* spec = endpoint.registry.find("sample.echo_value");
    REQUIRE(spec != nullptr);
    CHECK(endpoint.schema("sample_echo_value") == editor::argument_schema(*spec));
    CHECK(endpoint.actions == 0);
    const auto result = endpoint.call("sample_echo_value", {{"value", 42}});
    CHECK(result.at("isError") == false);
    CHECK(endpoint.actions == 1);
    const auto reply = text_reply(result);
    CHECK(reply.at("frame") == endpoint.frame);
    CHECK(reply.at("result").at("data").at("value") == 42);
    endpoint.refuse = true;
    const auto refused = endpoint.call("sample_echo_value", {{"value", 3}});
    CHECK(refused.at("isError") == true);
    CHECK(text_reply(refused).at("result").at("message") == "Busy");
    CHECK(endpoint.actions == 2);
}

TEST_CASE("MCP rejects unknown tools and malformed calls before execution", "[editor][mcp]") {
    Endpoint endpoint;
    static_cast<void>(endpoint.schema("sample_echo_value"));
    CHECK_THROWS_AS(endpoint.call("missing"), std::invalid_argument);
    CHECK_THROWS_AS(endpoint.handle("tools/call", json::object()), std::invalid_argument);
    CHECK_THROWS_AS(endpoint.call("sample_echo_value", json::array()), std::invalid_argument);
    CHECK(endpoint.actions == 0);
}

TEST_CASE("MCP wait_frames measures frame advances with the CLI probe", "[editor][mcp]") {
    Endpoint endpoint;
    CHECK(endpoint.schema("wait_frames").at("properties").contains("count"));
    CHECK_THROWS_AS(endpoint.call("wait_frames", {{"count", -1}}), std::invalid_argument);
    CHECK_THROWS_AS(endpoint.call("wait_frames", {{"count", 1.5}}), std::invalid_argument);
    const auto before = endpoint.frame;
    const auto result = endpoint.call("wait_frames", {{"count", 3}});
    CHECK(result.at("isError") == false);
    CHECK(endpoint.frame >= before + 4);
    CHECK(text_reply(result).at("frame") == endpoint.frame);
}

TEST_CASE("MCP refuses ambiguous tool names instead of dispatching a different command",
          "[editor][mcp]") {
    Endpoint endpoint;
    endpoint.registry.add(
        editor::Command{.spec = {.name = "sample_echo_value",
                                 .label = "Duplicate",
                                 .description = "Conflicting name",
                                 .arguments = {}},
                        .disabled_reason = {},
                        .execute = [](const json&) { return CommandResult::success(); }});
    CHECK_THROWS_AS(endpoint.handle("tools/list", json::object()), std::runtime_error);
    CHECK(endpoint.actions == 0);
}

#ifdef _WIN32
TEST_CASE("MCP capture uses a bridge-owned file and returns PNG image content", "[editor][mcp]") {
    Endpoint endpoint;
    std::filesystem::path destination;
    endpoint.registry.add(editor::Command{
        .spec = {.name = "capture_view",
                 .label = "Capture",
                 .description = "Capture the viewport.",
                 .arguments = {{.name = "path",
                                .type = editor::ArgumentType::Path,
                                .required = true,
                                .description = "Output PNG."}}},
        .disabled_reason = {},
        .execute = [&](const json& args) {
            ++endpoint.actions;
            const auto& text = args.at("path").get_ref<const std::string&>();
            destination = std::filesystem::path(std::u8string(text.begin(), text.end()));
            if (endpoint.refuse || !destination.is_absolute()) {
                return CommandResult::failed("Viewport unavailable");
            }
            std::ofstream file(destination, std::ios::binary);
            file.write(mcp_test::kPngBytes.data(),
                       static_cast<std::streamsize>(mcp_test::kPngBytes.size()));
            file.close();
            return file ? CommandResult::success() : CommandResult::failed("Cannot write fixture");
        }});
    const auto schema = endpoint.schema("capture_view");
    CHECK_FALSE(schema.at("properties").contains("path"));
    CHECK_THROWS_AS(endpoint.call("capture_view", {{"path", "caller.png"}}), std::invalid_argument);
    CHECK(endpoint.actions == 0);

    SECTION("successful capture") {
        std::istringstream input(
            R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"fixture","version":"1"}}})"
            "\n"
            R"({"jsonrpc":"2.0","method":"notifications/initialized"})"
            "\n"
            R"({"jsonrpc":"2.0","id":"shot","method":"tools/call","params":{"name":"capture_view"}})"
            "\n");
        std::ostringstream output;
        REQUIRE(
            aurore::cli::serve_mcp(input, output, [&](std::string_view method, const json& params) {
                return endpoint.handle(method, params);
            }) == 0);
        std::istringstream replies(output.str());
        std::string line;
        REQUIRE(std::getline(replies, line));
        REQUIRE(std::getline(replies, line));
        const auto envelope = json::parse(line);
        REQUIRE(envelope.at("id") == "shot");
        const auto& result = envelope.at("result");
        REQUIRE(result.at("isError") == false);
        const auto& content = result.at("content");
        const auto image = std::ranges::find_if(
            content, [](const json& item) { return item.at("type") == "image"; });
        REQUIRE(image != content.end());
        CHECK(image->at("mimeType") == "image/png");
        CHECK(image->at("data").get_ref<const std::string&>() == mcp_test::kPngBase64);
    }
    SECTION("failed capture") {
        endpoint.refuse = true;
        const auto result = endpoint.call("capture_view");
        REQUIRE(result.at("isError") == true);
        for (const auto& item : result.at("content")) {
            CHECK(item.at("type") == "text");
        }
    }
    CHECK(endpoint.actions == 1);
    REQUIRE(destination.is_absolute());
    CHECK_FALSE(std::filesystem::exists(destination));
}
#endif

} // namespace
