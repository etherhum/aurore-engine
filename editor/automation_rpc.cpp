#include "automation_rpc.hpp"

#include <memory>
#include <ostream>
#include <streambuf>
#include <utility>

#include "command_registry.hpp"

namespace aurore::editor {
namespace {

using nlohmann::json;

constexpr int kParseError = -32700;
constexpr int kInvalidRequest = -32600;
constexpr int kMethodNotFound = -32601;
constexpr int kInvalidParams = -32602;
constexpr int kInternalError = -32603;
constexpr int kLimitExceeded = -32000;
constexpr std::size_t kMaxDepth = 64;

// Bound nesting before allocating the JSON tree. Syntax and UTF-8 validation
// belong to the JSON parser, so only count delimiters outside quoted strings.
bool too_deep(std::string_view line) {
    std::size_t depth = 0;
    bool quoted = false;
    bool escaped = false;
    for (const char c : line) {
        if (escaped) {
            escaped = false;
        } else if (quoted && c == '\\') {
            escaped = true;
        } else if (c == '"') {
            quoted = !quoted;
        } else if (!quoted && (c == '{' || c == '[')) {
            if (++depth > kMaxDepth) {
                return true;
            }
        } else if (!quoted && (c == '}' || c == ']') && depth > 0) {
            --depth;
        }
    }
    return false;
}

json error_body(int code, std::string_view message) {
    return {{"code", code}, {"message", message}};
}

// A stream into a fixed buffer that fails once it is full. Apple's libc++ has no
// <spanstream>.
class BoundedText : public std::streambuf {
public:
    BoundedText(char* begin, std::size_t size) {
        setp(begin, begin + size);
    }
    [[nodiscard]] std::string_view text() const {
        return {pbase(), pptr()};
    }
};

// Binary component data expands in JSON. Bound the text while writing it
// instead of materialising an arbitrarily large string and then measuring it.
std::string encode(const json& id, std::uint64_t frame, const char* field, json body) {
    json envelope = {{"jsonrpc", "2.0"}, {"id", id}, {"frame", frame}};
    envelope[field] = std::move(body);
    auto storage = std::make_unique_for_overwrite<char[]>(kAutomationLimit);
    BoundedText buffer(storage.get(), kAutomationLimit);
    std::ostream output(&buffer);
    try {
        output << envelope;
        if (output) {
            return std::string(buffer.text());
        }
        envelope.erase(field);
        envelope["error"] = error_body(kLimitExceeded, "Response too large");
    } catch (const json::exception&) {
        envelope.erase(field);
        envelope["error"] = error_body(kInternalError, "Cannot encode response");
    }
    return envelope.dump();
}

} // namespace

std::string automation_error(int code, std::string_view message, std::uint64_t frame) {
    return encode(nullptr, frame, "error", error_body(code, message));
}

std::expected<AutomationRequest, std::string> parse_automation(std::string_view line,
                                                               std::uint64_t frame) {
    if (line.size() > kAutomationLimit || too_deep(line)) {
        return std::unexpected(
            automation_error(kLimitExceeded, "Request too large or deep", frame));
    }
    // The parser accepts a raw NUL as end-of-input. Never execute a prefix.
    if (line.contains('\0')) {
        return std::unexpected(automation_error(kParseError, "Parse error", frame));
    }
    auto call = json::parse(line, nullptr, false);
    if (call.is_discarded()) {
        return std::unexpected(automation_error(kParseError, "Parse error", frame));
    }
    if (!call.is_object() || !call.contains("jsonrpc") || call.at("jsonrpc") != "2.0" ||
        !call.contains("method") || !call.at("method").is_string()) {
        return std::unexpected(automation_error(kInvalidRequest, "Invalid Request", frame));
    }
    const bool notification = !call.contains("id");
    json id = notification ? json(nullptr) : std::move(call.at("id"));
    if (!id.is_null() && !id.is_string() && !id.is_number()) {
        return std::unexpected(automation_error(kInvalidRequest, "Invalid id", frame));
    }
    // An accepted ID must fit even in the fallback error envelope.
    constexpr std::size_t kErrorSpace = 128;
    if (id.is_string() && id.dump().size() > kAutomationLimit - kErrorSpace) {
        return std::unexpected(automation_error(kLimitExceeded, "ID too large", frame));
    }
    auto params = call.contains("params") ? std::move(call.at("params")) : json::object();
    if (!params.is_object()) {
        return std::unexpected(
            notification ? std::string{}
                         : encode(id, frame, "error",
                                  error_body(kInvalidParams, "Expected named parameters")));
    }
    return AutomationRequest{.id = std::move(id),
                             .method = std::move(call.at("method").get_ref<std::string&>()),
                             .params = std::move(params),
                             .notification = notification};
}

std::string automation_reply(const AutomationRequest& request, const CommandResult& result,
                             std::uint64_t frame) {
    if (request.notification) {
        return {};
    }
    if (result.status == CommandStatus::UnknownCommand ||
        result.status == CommandStatus::InvalidArguments) {
        const int code =
            result.status == CommandStatus::UnknownCommand ? kMethodNotFound : kInvalidParams;
        return encode(request.id, frame, "error", error_body(code, result.message));
    }
    return encode(request.id, frame, "result", to_json(result));
}

} // namespace aurore::editor
