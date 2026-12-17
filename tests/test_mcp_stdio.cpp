#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "../editor/automation_rpc.hpp"
#include "../tools/aurore_cli/mcp_stdio.hpp"

namespace {

using nlohmann::json;

std::string initialize(std::string_view version = "2025-11-25") {
    const json request = {{"jsonrpc", "2.0"},
                          {"method", "initialize"},
                          {"id", "start"},
                          {"params",
                           {{"protocolVersion", version},
                            {"capabilities", json::object()},
                            {"clientInfo", {{"name", "fixture"}, {"version", "1"}}}}}};
    return request.dump() + "\r\n";
}

const std::string kReady = R"({"jsonrpc":"2.0","method":"notifications/initialized"})"
                           "\n";
const std::string kList = R"({"jsonrpc":"2.0","method":"tools/list","id":9})"
                          "\n";
const std::string kPing = R"({"jsonrpc":"2.0","method":"ping","id":0})"
                          "\n";

struct Output : std::stringbuf {
    int flushes = 0;
    int sync() override {
        ++flushes;
        return std::stringbuf::sync();
    }
};

struct Session {
    std::vector<std::string> calls;
    std::vector<json> replies;

    void run(const std::string& input) {
        std::istringstream reader(input);
        Output buffer;
        std::ostream writer(&buffer);
        const auto handler = [this](std::string_view method, const json& params) -> json {
            calls.emplace_back(method);
            if (method == "tools/list") {
                CHECK(params.empty());
                return {{"tools", json::array()}};
            }
            if (!params.contains("name")) {
                throw std::invalid_argument("Missing name");
            }
            if (params.at("name") != "probe") {
                throw std::runtime_error("Unavailable");
            }
            return {{"content", json::array({{{"type", "text"},
                                              {"text", params.at("arguments").at("value")}}})}};
        };
        REQUIRE(aurore::cli::serve_mcp(reader, writer, handler) == 0);
        std::istringstream lines(buffer.str());
        std::string line;
        while (std::getline(lines, line)) {
            REQUIRE_FALSE(lines.eof());
            replies.push_back(json::parse(line));
            CHECK(replies.back().at("jsonrpc") == "2.0");
            CHECK(replies.back().contains("error") != replies.back().contains("result"));
        }
        CHECK(buffer.flushes == static_cast<int>(replies.size()));
    }
};

} // namespace

TEST_CASE("MCP negotiates tools, ignores notifications and flushes each compact reply",
          "[editor][mcp]") {
    Session s;
    s.run(
        initialize() + kReady + kList +
        R"({"jsonrpc":"2.0","method":"tools/call","params":{"name":"probe"}})"
        "\n"
        R"({"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":9}})"
        "\n"
        R"({"jsonrpc":"2.0","id":"abc","method":"tools/call","params":{"name":"probe","arguments":{"value":"line\nbreak"}}})"
        "\n");
    REQUIRE(s.replies.size() == 3);
    CHECK(s.calls == std::vector<std::string>{"tools/list", "tools/call"});
    CHECK(s.replies[0].at("id") == "start");
    const auto& init = s.replies[0].at("result");
    CHECK(init.at("protocolVersion") == "2025-11-25");
    CHECK(init.at("serverInfo").at("name") == "aurore");
    CHECK(init.at("capabilities").at("tools").is_object());
    CHECK(s.replies[1].at("id") == 9);
    CHECK(s.replies[1].at("result").at("tools").empty());
    CHECK(s.replies[2].at("id") == "abc");
    CHECK(s.replies[2].at("result").at("content").at(0).at("text") == "line\nbreak");
}

TEST_CASE("MCP does not dispatch until a valid handshake completes", "[editor][mcp]") {
    Session s;
    s.run(kReady + kList + kPing +
          R"({"jsonrpc":"2.0","method":"initialize","id":7,"params":{}})"
          "\n" +
          initialize("2025-06-18") + kList + kReady + initialize() + kList);
    REQUIRE(s.replies.size() == 7);
    CHECK(s.calls == std::vector<std::string>{"tools/list"});
    CHECK(s.replies[0].at("error").at("code") == -32002);
    CHECK(s.replies[1].at("result") == json::object());
    CHECK(s.replies[2].at("error").at("code") == -32602);
    CHECK(s.replies[3].at("result").at("protocolVersion") == "2025-06-18");
    CHECK(s.replies[4].at("error").at("code") == -32002);
    CHECK(s.replies[5].at("error").at("code") == -32600);
    CHECK(s.replies[6].contains("result"));
}

TEST_CASE("MCP validates envelopes and reports handler errors on the original ID",
          "[editor][mcp]") {
    Session s;
    s.run(initialize("unsupported") + kReady +
          R"({"jsonrpc":"2.0","method":"tools/list","id":null})"
          "\n"
          R"({"jsonrpc":"2.0","method":"tools/list","id":1.5})"
          "\n"
          R"({"jsonrpc":"2.0","method":"other","id":3})"
          "\n"
          R"({"jsonrpc":"2.0","method":"tools/list","params":[],"id":4})"
          "\n"
          R"({"jsonrpc":"2.0","method":"tools/call","id":5})"
          "\n"
          R"({"jsonrpc":"2.0","method":"tools/call","id":6,"params":{"name":"failing"}})"
          "\n");
    REQUIRE(s.replies.size() == 7);
    CHECK(s.calls.size() == 2);
    CHECK(s.replies[0].at("result").at("protocolVersion") == "2025-11-25");
    CHECK(s.replies[1].at("error").at("code") == -32600);
    CHECK(s.replies[2].at("error").at("code") == -32600);
    CHECK(s.replies[3].at("error").at("code") == -32601);
    CHECK(s.replies[4].at("error").at("code") == -32602);
    CHECK(s.replies[5].at("error").at("code") == -32602);
    CHECK(s.replies[6].at("error").at("code") == -32603);
    CHECK(s.replies[6].at("id") == 6);
}

TEST_CASE("MCP recovers at LF after malformed or oversized input and ignores incomplete edits",
          "[editor][mcp]") {
    Session s;
    auto exact = kList;
    exact.pop_back();
    exact.resize(aurore::editor::kAutomationLimit, ' ');
    s.run(initialize() + kReady + "{\n\"\xFF\"\n" + std::string(1, '\0') + kList + exact + "  " +
          kList + exact + "\r\n" + kList.substr(0, kList.size() - 1));
    REQUIRE(s.replies.size() == 7);
    CHECK(s.calls == std::vector<std::string>{"tools/list"});
    CHECK(s.replies[1].at("error").at("code") == -32700);
    CHECK(s.replies[2].at("error").at("code") == -32700);
    CHECK(s.replies[3].at("error").at("code") == -32700);
    CHECK(s.replies[4].at("error").at("code") == -32600);
    CHECK(s.replies[5].at("id") == 9);
    CHECK(s.replies[6].at("error").at("code") == -32700);
}
