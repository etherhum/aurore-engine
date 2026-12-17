#include "mcp_stdio.hpp"

#include <istream>
#include <limits>
#include <nlohmann/json.hpp>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <utility>
#include <vector>

#include "../../editor/automation_rpc.hpp"
#include "cli.hpp"

namespace aurore::cli {
namespace {

using nlohmann::json;

enum class Phase { Start, AwaitInitialized, Ready };

json error(const json& id, int code, std::string_view message) {
    return {{"jsonrpc", "2.0"}, {"id", id}, {"error", {{"code", code}, {"message", message}}}};
}

json success(const json& id, json result) {
    json reply = {{"jsonrpc", "2.0"}, {"id", id}};
    reply["result"] = std::move(result);
    return reply;
}

json initialize(const json& id, const json& params, Phase& phase) {
    if (phase != Phase::Start) {
        return error(id, -32600, "Already initialized");
    }
    if (!params.contains("protocolVersion") || !params.at("protocolVersion").is_string() ||
        !params.contains("capabilities") || !params.at("capabilities").is_object() ||
        !params.contains("clientInfo")) {
        return error(id, -32602, "Expected protocolVersion, capabilities and clientInfo");
    }
    const auto& client = params.at("clientInfo");
    if (!client.contains("name") || !client.at("name").is_string() || !client.contains("version") ||
        !client.at("version").is_string()) {
        return error(id, -32602, "Expected client name and version");
    }
    // Offer our newest version if the client's version is unsupported. The
    // client may disconnect instead of completing the handshake.
    const auto* version =
        params.at("protocolVersion") == "2025-06-18" ? "2025-06-18" : "2025-11-25";
    phase = Phase::AwaitInitialized;
    return success(id, {{"protocolVersion", version},
                        {"capabilities", {{"tools", json::object()}}},
                        {"serverInfo", {{"name", "aurore"}, {"version", "1.0.0"}}}});
}

std::optional<json> dispatch(const json& call, Phase& phase, const McpHandler& handle) {
    if (!call.is_object() || !call.contains("jsonrpc") || call.at("jsonrpc") != "2.0" ||
        !call.contains("method") || !call.at("method").is_string() || call.contains("result") ||
        call.contains("error")) {
        return error(nullptr, -32600, "Invalid Request");
    }
    const auto& method = call.at("method").get_ref<const std::string&>();
    const json empty = json::object();
    const auto& params = call.contains("params") ? call.at("params") : empty;
    if (!call.contains("id")) {
        // Never dispatch an id-less tools/call. Notifications have no reply.
        if (phase == Phase::AwaitInitialized && method == "notifications/initialized" &&
            params.is_object()) {
            phase = Phase::Ready;
        }
        return std::nullopt;
    }
    const auto& id = call.at("id");
    if (!id.is_string() && !id.is_number_integer()) {
        return error(nullptr, -32600, "Expected an integer or string request ID");
    }
    if (!params.is_object()) {
        return error(id, -32602, "Expected named parameters");
    }
    if (method == "ping") {
        return success(id, json::object());
    }
    if (method == "initialize") {
        return initialize(id, params, phase);
    }
    if (method != "tools/list" && method != "tools/call") {
        return error(id, -32601, "Method not found");
    }
    if (phase != Phase::Ready) {
        return error(id, -32002, "Complete MCP initialization first");
    }
    try {
        return success(id, handle(method, params));
    } catch (const std::invalid_argument& problem) {
        return error(id, -32602, problem.what());
    } catch (const std::exception& problem) {
        return error(id, -32603, problem.what());
    }
}

std::optional<json> process(std::string_view line, Phase& phase, const McpHandler& handle) {
    try {
        return dispatch(decode(line, 0), phase, handle);
    } catch (const std::invalid_argument&) {
        return error(nullptr, -32700, "Parse error");
    }
}

} // namespace

int serve_mcp(std::istream& input, std::ostream& output, const McpHandler& handle) {
    Phase phase = Phase::Start;
    // Leave room for CR and the string terminator. Discard excess bytes
    // through LF so no suffix of an oversized call becomes a second request.
    std::vector<char> buffer(editor::kAutomationLimit + 2);
    while (true) {
        input.getline(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        if (input.bad()) {
            return 3;
        }
        if (input.eof() && input.gcount() == 0) {
            return 0;
        }
        std::optional<json> reply;
        if (input.eof()) {
            // The writer closed mid-frame. Never execute an unterminated edit.
            reply = error(nullptr, -32700, "Missing line delimiter");
        } else if (input.fail()) {
            input.clear();
            input.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
            reply = error(nullptr, -32600, "Request exceeds 1 MiB");
        } else {
            // getline counts the consumed delimiter but does not store it.
            std::string_view line(buffer.data(), static_cast<std::size_t>(input.gcount() - 1));
            if (line.ends_with('\r')) {
                line.remove_suffix(1);
            }
            if (line.size() > editor::kAutomationLimit) {
                reply = error(nullptr, -32600, "Request exceeds 1 MiB");
            } else {
                reply = process(line, phase, handle);
            }
        }
        if (reply) {
            output << reply->dump(-1, ' ', false, json::error_handler_t::replace) << '\n'
                   << std::flush;
            if (!output) {
                return 3;
            }
        }
        if (input.eof()) {
            return input.bad() ? 3 : 0;
        }
    }
}

} // namespace aurore::cli
