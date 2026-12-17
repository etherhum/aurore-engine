#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

#include "../editor/automation_rpc.hpp"
#include "../editor/command_registry.hpp"

namespace {

using aurore::editor::automation_reply;
using aurore::editor::CommandRegistry;
using aurore::editor::CommandResult;
using aurore::editor::kAutomationLimit;
using aurore::editor::parse_automation;
using nlohmann::json;

void check_rejection(std::string_view input, int code, const json& id = nullptr) {
    const auto request = parse_automation(input, 77);
    REQUIRE_FALSE(request.has_value());
    const auto response = json::parse(request.error());
    CHECK(response.at("jsonrpc") == "2.0");
    CHECK(response.at("frame") == 77);
    CHECK(response.at("id") == id);
    CHECK_FALSE(response.contains("result"));
    CHECK(response.at("error").at("code") == code);
    CHECK_FALSE(response.at("error").at("message").get<std::string>().empty());
}

TEST_CASE("Automation echoes the call id and execution frame with the command result",
          "[editor][automation][rpc]") {
    const auto request = parse_automation(
        R"({"jsonrpc":"2.0","id":"a\nb","method":"entity.get","params":{"guid":"abc"}})", 9);
    REQUIRE(request.has_value());
    CHECK(request->method == "entity.get");
    CHECK(request->params.at("guid") == "abc");
    const auto result = CommandResult::success("line\nbreak", {{"key", 2}});
    const auto line = automation_reply(*request, result, 10);
    CHECK_FALSE(line.contains('\n'));
    const json expected = {{"jsonrpc", "2.0"},
                           {"id", "a\nb"},
                           {"frame", 10},
                           {"result", aurore::editor::to_json(result)}};
    CHECK(json::parse(line) == expected);

    const auto no_args = parse_automation(R"({"jsonrpc":"2.0","id":null,"method":"edit.undo"})", 8);
    REQUIRE(no_args.has_value());
    CHECK(no_args->params == json::object());
    CHECK_FALSE(no_args->notification);
    const auto refused =
        json::parse(automation_reply(*no_args, CommandResult::refused("empty"), 9));
    CHECK(refused.at("id").is_null());
    CHECK(refused.at("result").at("status") == "refused");
}

TEST_CASE("Automation distinguishes notifications and maps registry errors",
          "[editor][automation][rpc]") {
    CommandRegistry registry;
    const auto notice = parse_automation(R"({"jsonrpc":"2.0","method":"missing"})", 1);
    REQUIRE(notice.has_value());
    CHECK(notice->notification);
    CHECK(automation_reply(*notice, CommandResult::success(), 2).empty());
    const auto unknown = registry.run(notice->method);
    CHECK(automation_reply(*notice, unknown, 2).empty());
    const auto invalid = parse_automation(R"({"jsonrpc":"2.0","method":"missing","params":[]})", 1);
    REQUIRE_FALSE(invalid.has_value());
    CHECK(invalid.error().empty());

    const auto request = parse_automation(R"({"jsonrpc":"2.0","id":7,"method":"missing"})", 1);
    REQUIRE(request.has_value());
    const auto response = json::parse(automation_reply(*request, unknown, 2));
    CHECK(response.at("error").at("code") == -32601);
    CHECK(response.at("id") == 7);
    CHECK(response.at("frame") == 2);
    CHECK_FALSE(response.contains("result"));
    const auto bad = CommandResult::invalid_arguments("bad guid");
    CHECK(json::parse(automation_reply(*request, bad, 3)).at("error").at("code") == -32602);
}

TEST_CASE("Automation rejects malformed documents and invalid call shapes before dispatch",
          "[editor][automation][rpc]") {
    check_rejection("{", -32700);
    check_rejection(R"({"jsonrpc":"2.0","method":"undo"})" + std::string(1, '\0') + "suffix",
                    -32700);
    check_rejection("{\"method\":\"\xFF\"}", -32700);
    check_rejection("[]", -32600);
    check_rejection(R"({"jsonrpc":"1.0","method":"edit.undo"})", -32600);
    check_rejection(R"({"jsonrpc":"2.0","method":1})", -32600);
    check_rejection(R"({"jsonrpc":"2.0","method":"x","id":false})", -32600);
    check_rejection(R"({"jsonrpc":"2.0","method":"x","id":42,"params":[]})", -32602, 42);
    check_rejection(R"({"jsonrpc":"2.0","method":"x","id":"a","params":null})", -32602, "a");
}

TEST_CASE("Automation limits nesting and wire sizes without counting delimiters in strings",
          "[editor][automation][rpc]") {
    std::string line = R"({"jsonrpc":"2.0","id":8,"method":"x"})";
    line.resize(kAutomationLimit, ' ');
    const auto request = parse_automation(line, 1);
    REQUIRE(request.has_value());
    line.push_back(' ');
    check_rejection(line, -32000);
    const auto nested = [](std::size_t count) {
        return R"({"jsonrpc":"2.0","method":"x","params":{"a":)" + std::string(count, '[') + "0" +
               std::string(count, ']') + "}}";
    };
    CHECK(parse_automation(nested(62), 1).has_value());
    check_rejection(nested(63), -32000);
    const json quoted = {{"jsonrpc", "2.0"},
                         {"method", "x"},
                         {"params", {{"text", "\\\"" + std::string(200, '{')}}}};
    CHECK(parse_automation(quoted.dump(), 1).has_value());

    const auto large = CommandResult::success(std::string(kAutomationLimit, 'a'));
    const auto line_out = automation_reply(*request, large, 14);
    CHECK(line_out.size() <= kAutomationLimit);
    const auto response = json::parse(line_out);
    CHECK(response.at("frame") == 14);
    CHECK(response.at("id") == 8);
    CHECK(response.at("error").at("code") == -32000);
    CHECK_FALSE(response.contains("result"));
}

} // namespace
