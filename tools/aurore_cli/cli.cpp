#include "cli.hpp"

#include <charconv>
#include <filesystem>
#include <limits>
#include <nlohmann/json.hpp>
#include <ostream>
#include <stdexcept>
#include <utility>

#include "../../editor/automation_rpc.hpp"

namespace aurore::cli {
namespace {

using nlohmann::json;
using Args = std::span<const std::string>;

constexpr int kUsage = 2;
constexpr int kTransport = 3;
constexpr int kDepth = 64;

struct Call {
    std::string method;
    json params = json::object();
    std::uint32_t wait = 0;
};

std::uint32_t positive(std::string_view text, std::uint32_t maximum, const char* message) {
    std::uint32_t value = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() || value == 0 ||
        value > maximum) {
        throw std::invalid_argument(message);
    }
    return value;
}

} // namespace

GoldenRequest parse_golden(std::span<const std::string> args) {
    if (args.size() == 2 && args.front() == "golden" &&
        (args[1] == "compare" || args[1] == "update")) {
        return {args[1] == "update", std::nullopt, std::nullopt, std::nullopt};
    }
    GoldenRequest request{false, std::nullopt, std::nullopt, std::nullopt};
    bool valid =
        args.size() > 2 && args.size() % 2 == 0 && args.front() == "golden" && args[1] == "compare";
    for (std::size_t i = 2; valid && i < args.size(); i += 2) {
        const std::string& flag = args[i];
        const std::string& value = args[i + 1];
        if (flag == "--scene" && !value.empty() && !request.scene) {
            request.scene = value;
        } else if (flag == "--transient-memory" && !request.transient_memory &&
                   (value == "aliased" || value == "pooled" || value == "clobbered")) {
            request.transient_memory = value;
        } else if (flag == "--async-compute" && !request.async_compute &&
                   (value == "on" || value == "off")) {
            request.async_compute = value;
        } else {
            valid = false;
        }
    }
    if (valid) {
        return request;
    }
    throw std::invalid_argument("usage: aurore golden compare [--scene <name>] "
                                "[--transient-memory aliased|pooled|clobbered] [--async-compute "
                                "on|off] | aurore golden update");
}

std::uint32_t parse_pid(std::string_view text) {
    return positive(text, std::numeric_limits<std::uint32_t>::max(), "Invalid editor PID");
}

namespace {
// Reserve the request's enclosing objects when parsing JSON arguments. Limit
// replies too, before they can reach the recursive JSON serializer.
// Classify failures at the source, without throwing again during unwinding.
template <typename Error> json decode_as(std::string_view text, int enclosing) {
    if (text.size() > editor::kAutomationLimit || text.contains('\0')) {
        throw Error("Invalid JSON size or embedded NUL");
    }
    const auto check_depth = [enclosing](int depth, json::parse_event_t event, json&) {
        if (depth + enclosing >= kDepth && (event == json::parse_event_t::object_start ||
                                            event == json::parse_event_t::array_start)) {
            throw Error("JSON nesting exceeds 64 levels");
        }
        return true;
    };
    json decoded = json::parse(text, check_depth, false);
    if (decoded.is_discarded()) {
        throw Error("Invalid JSON");
    }
    return decoded;
}
} // namespace

json decode(std::string_view text, int enclosing) {
    return decode_as<std::invalid_argument>(text, enclosing);
}

namespace {
json parameters(std::string_view text) {
    auto params = decode(text, 1);
    if (!params.is_object()) {
        throw std::invalid_argument("Expected a JSON object of named parameters");
    }
    return params;
}

std::string absolute_path(std::string_view text) {
    if (text.empty() || text.contains('\0')) {
        throw std::invalid_argument("Expected a nonempty file path");
    }
    const std::filesystem::path path(std::u8string(text.begin(), text.end()));
    const auto utf8 = std::filesystem::absolute(path).u8string();
    return {utf8.begin(), utf8.end()};
}

const std::string& guid(const std::string& text) {
    if (text.size() != 16 || text.find_first_not_of("0123456789abcdef") != std::string::npos ||
        text == "0000000000000000") {
        throw std::invalid_argument("Expected a nonzero GUID of 16 lowercase hex digits");
    }
    return text;
}

Call entity_call(Args args) {
    if (args.size() == 2 && args[1] == "query") {
        return {"entity.query"};
    }
    if (args.size() == 3 && (args[1] == "get" || args[1] == "delete")) {
        return {"entity." + args[1], {{"guid", guid(args[2])}}};
    }
    if (args.size() == 5 && args[1] == "set" && !args[3].empty()) {
        return {"entity.set",
                {{"guid", guid(args[2])}, {"component", args[3]}, {"value", decode(args[4], 2)}}};
    }
    if ((args.size() == 2 || args.size() == 3) && args[1] == "create") {
        if (args.size() == 2 || args[2] == "empty") {
            return {"create.empty_entity"};
        }
        const auto& kind = args[2];
        if (kind == "directional_light" || kind == "point_light" || kind == "spot_light" ||
            kind == "terrain" || kind == "vegetation") {
            return {"create." + kind};
        }
        throw std::invalid_argument(
            "Expected empty, directional_light, point_light, spot_light, terrain or vegetation");
    }
    throw std::invalid_argument(
        "Expected entity query, get GUID, set GUID COMPONENT JSON, create [TYPE] or delete GUID");
}

Call parse(Args args) {
    if (args.empty()) {
        throw std::invalid_argument(
            "Expected scene, entity, camera, play, capture, logs, wait-frames or run");
    }
    const auto& group = args.front();
    if (group == "scene") {
        if (args.size() == 2 && args[1] == "new") {
            return {"file.new_scene"};
        }
        if (args.size() == 2 && args[1] == "save") {
            return {"file.save_scene"};
        }
        if (args.size() == 3 && (args[1] == "load" || args[1] == "save")) {
            return {args[1] == "load" ? "file.load_scene" : "file.save_scene_as",
                    {{"path", absolute_path(args[2])}}};
        }
        throw std::invalid_argument("Expected scene new, load PATH or save [PATH]");
    }
    if (group == "entity") {
        return entity_call(args);
    }
    if (group == "camera") {
        if (args.size() == 2 && args[1] == "frame") {
            return {"edit.frame_selected"};
        }
        if (args.size() == 3 && args[1] == "frame") {
            return {"camera.frame", {{"guid", guid(args[2])}}};
        }
        if (args.size() == 3 && args[1] == "set") {
            return {"camera.set", parameters(args[2])};
        }
        throw std::invalid_argument("Expected camera frame [GUID] or set JSON");
    }
    if (group == "play" && args.size() == 2) {
        if (args[1] == "start") {
            return {"play.play"};
        }
        if (args[1] == "pause" || args[1] == "step" || args[1] == "stop") {
            return {"play." + args[1]};
        }
    }
    if (group == "capture" && args.size() >= 2 && args[1] == "--window" && args.size() <= 3) {
        return {"editor.capture",
                {{"path", absolute_path(args.size() == 3 ? args[2] : "window.png")}}};
    }
    if (group == "capture" && args.size() <= 2) {
        return {"capture_view",
                {{"path", absolute_path(args.size() == 2 ? args[1] : "capture.png")}}};
    }
    if (group == "logs" && args.size() == 1) {
        return {"editor.logs"};
    }
    if (group == "wait-frames" && args.size() == 2) {
        return {"editor.frame", json::object(),
                positive(args[1], kMaxWait, "Expected wait-frames N (1..1000000)")};
    }
    if (group == "run" && (args.size() == 2 || args.size() == 3) && !args[1].empty()) {
        return {args[1], args.size() == 3 ? parameters(args[2]) : json::object()};
    }
    throw std::invalid_argument("Invalid command or arguments");
}

bool successful(const json& reply, std::uint32_t id) {
    if (!reply.is_object() || !reply.contains("jsonrpc") || reply.at("jsonrpc") != "2.0" ||
        !reply.contains("id") || !reply.at("id").is_number_unsigned() || reply.at("id") != id ||
        !reply.contains("frame") || !reply.at("frame").is_number_unsigned() ||
        reply.contains("error") == reply.contains("result")) {
        throw std::runtime_error("Invalid or mismatched editor reply");
    }
    if (reply.contains("error")) {
        const auto& error = reply.at("error");
        if (!error.contains("code") || !error.at("code").is_number_integer() ||
            !error.contains("message") || !error.at("message").is_string()) {
            throw std::runtime_error("Malformed editor error");
        }
        return false;
    }
    const auto& result = reply.at("result");
    if (!result.contains("status") || !result.contains("message") ||
        !result.at("message").is_string() || !result.contains("data") ||
        !result.at("data").is_object()) {
        throw std::runtime_error("Malformed command result");
    }
    const auto& status = result.at("status");
    if (status == "ok") {
        return true;
    }
    if (status == "cancelled" || status == "refused" || status == "invalid_arguments" ||
        status == "unknown_command" || status == "failed") {
        return false;
    }
    throw std::runtime_error("Unknown command status");
}

} // namespace

EditorReply invoke_editor(const Exchange& exchange, std::optional<std::uint32_t> pid,
                          std::string_view method, const json& params, std::uint32_t wait) {
    json request = {{"jsonrpc", "2.0"}, {"method", method}, {"params", params}};
    std::uint64_t first = 0;
    std::uint64_t previous = 0;
    for (std::uint32_t id = 1;; ++id) {
        request["id"] = id;
        const auto line = request.dump();
        if (line.size() > editor::kAutomationLimit) {
            throw std::invalid_argument("Request exceeds 1 MiB");
        }
        auto reply = decode_as<std::runtime_error>(exchange(pid, line), 0);
        const bool ok = successful(reply, id);
        const auto frame = reply.at("frame").get<std::uint64_t>();
        if (id == 1) {
            first = frame;
        } else if (ok && frame <= previous) {
            throw std::runtime_error("Editor frame did not advance");
        }
        if (!ok || frame - first >= wait) {
            return {std::move(reply), ok};
        }
        previous = frame;
    }
}

int run(Args args, const Exchange& exchange, std::ostream& out) {
    const auto fail = [&out](int code, std::string_view message) {
        const json envelope = {
            {"jsonrpc", "2.0"},
            {"id", nullptr},
            {"error", {{"code", code == kUsage ? -32602 : -32001}, {"message", message}}}};
        out << envelope.dump(-1, ' ', false, json::error_handler_t::replace) << '\n';
        return code;
    };
    int failure = kUsage;
    try {
        std::optional<std::uint32_t> pid;
        if (args.size() >= 2 && args.front() == "--pid") {
            pid = parse_pid(args[1]);
            args = args.subspan(2);
        }
        auto call = parse(args);
        failure = kTransport;
        const auto reply = invoke_editor(exchange, pid, call.method, call.params, call.wait);
        out << reply.envelope.dump() << '\n';
        return reply.ok ? 0 : 1;
    } catch (const std::invalid_argument& error) {
        return fail(kUsage, error.what());
    } catch (const std::exception& error) {
        return fail(failure, error.what());
    }
}

} // namespace aurore::cli
