#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

namespace aurore::editor {

struct CommandResult;

// One UTF-8 JSON-RPC call per line. The delimiter is handled by the transport.
inline constexpr std::size_t kAutomationLimit = 1024 * 1024;

// Commands that read the images of a submitted frame: they run after it, never before.
[[nodiscard]] constexpr bool is_capture_command(std::string_view name) noexcept {
    return name == "capture_view" || name == "editor.capture";
}

struct AutomationRequest {
    nlohmann::json id;
    std::string method;
    nlohmann::json params;
    bool notification = false;
};

// Errors are already encoded for the wire. An empty string means no reply
// (a notification), including when its named parameters are invalid.
[[nodiscard]] std::expected<AutomationRequest, std::string> parse_automation(std::string_view line,
                                                                             std::uint64_t frame);
[[nodiscard]] std::string automation_reply(const AutomationRequest& request,
                                           const CommandResult& result, std::uint64_t frame);
[[nodiscard]] std::string automation_error(int code, std::string_view message, std::uint64_t frame);

} // namespace aurore::editor
