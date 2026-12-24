#include "mcp_tools.hpp"

#include <algorithm>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <utility>

#include "../../editor/automation_rpc.hpp"
#include "mcp_capture.hpp"

namespace aurore::cli {
namespace {

using nlohmann::json;

json text_result(std::string_view text, bool error) {
    return {{"isError", error}, {"content", json::array({{{"type", "text"}, {"text", text}}})}};
}

json no_arguments() {
    return {{"type", "object"}, {"properties", json::object()}, {"additionalProperties", false}};
}

constexpr std::string_view kWait = "wait_frames";

} // namespace

json McpTools::list(const Exchange& exchange) {
    const auto reply = invoke_editor(exchange, std::nullopt, "commands.list", json::object());
    if (!reply.ok) {
        throw std::runtime_error(reply.envelope.dump());
    }
    const auto& commands = reply.envelope.at("result").at("data").at("commands");
    if (!commands.is_array()) {
        throw std::runtime_error("Expected a list of editor commands");
    }
    decltype(names_) names;
    auto tools = json::array();
    for (const auto& command : commands) {
        const auto method = command.at("name").get<std::string>();
        auto name = method;
        std::ranges::replace(name, '.', '_');
        if (name.empty() || name.size() > 128 ||
            name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") != std::string::npos ||
            name == kWait || !names.emplace(name, method).second) {
            throw std::runtime_error("Invalid or ambiguous MCP tool name: " + name);
        }
        auto schema = command.at("arguments");
        if (!schema.is_object() || schema.value("type", "") != "object") {
            throw std::runtime_error("Invalid editor argument schema");
        }
        if (editor::is_capture_command(method)) {
            schema = no_arguments();
        }
        tools.push_back({{"name", name},
                         {"description", command.at("description").get<std::string>()},
                         {"inputSchema", std::move(schema)}});
        if (method == "editor.frame") {
            auto wait = no_arguments();
            wait["properties"]["count"] = {
                {"type", "integer"}, {"minimum", 1}, {"maximum", kMaxWait}};
            wait["required"] = json::array({"count"});
            tools.push_back({{"name", kWait},
                             {"description", "Wait for this many editor frames."},
                             {"inputSchema", std::move(wait)}});
            names.emplace(kWait, method);
        }
    }
    names_ = std::move(names);
    return {{"tools", std::move(tools)}};
}

json McpTools::handle(std::string_view method, const json& params, const Exchange& exchange) {
    if (method == "tools/list") {
        if (params.contains("cursor") && !params.at("cursor").is_null()) {
            throw std::invalid_argument("No further tools page");
        }
        return list(exchange);
    }
    if (method != "tools/call" || !params.contains("name") || !params.at("name").is_string() ||
        (params.contains("arguments") && !params.at("arguments").is_object())) {
        throw std::invalid_argument("Expected a tool name and named arguments");
    }
    const auto& name = params.at("name").get_ref<const std::string&>();
    auto args = params.value("arguments", json::object());
    try {
        if (names_.empty()) {
            static_cast<void>(list(exchange));
        }
        const auto found = names_.find(name);
        if (found == names_.end()) {
            throw std::invalid_argument("Unknown MCP tool: " + name);
        }
        std::uint32_t wait = 0;
        std::optional<McpCapture> capture;
        if (name == kWait) {
            if (args.size() != 1 || !args.contains("count") ||
                !args.at("count").is_number_integer() || args.at("count") < 1 ||
                args.at("count") > kMaxWait) {
                throw std::invalid_argument("Expected an integer count from 1 to 1000000");
            }
            wait = args.at("count").get<std::uint32_t>();
            args.clear();
        } else if (editor::is_capture_command(found->second)) {
            if (!args.empty()) {
                throw std::invalid_argument("The bridge supplies the capture path");
            }
            args["path"] = capture.emplace().path();
        }
        const auto reply = invoke_editor(exchange, std::nullopt, found->second, args, wait);
        auto result = text_result(reply.envelope.dump(), !reply.ok);
        if (capture && reply.ok) {
            result["content"].push_back(capture->image());
        }
        return result;
    } catch (const std::runtime_error& error) {
        return text_result(error.what(), true);
    }
}

} // namespace aurore::cli
