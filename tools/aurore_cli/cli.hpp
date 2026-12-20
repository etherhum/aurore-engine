#pragma once

#include <cstdint>
#include <functional>
#include <iosfwd>
#include <nlohmann/json.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace aurore::cli {

// One request and one reply per exchange, both without their line delimiters.
// Reuse the connection for successive frame probes. Throw on transport errors.
using Exchange = std::function<std::string(std::optional<std::uint32_t>, std::string_view)>;

struct GoldenRequest {
    bool update;
    std::optional<std::string> scene;
    // The editor's --transient-memory, so the suite can prove that it changes no pixel.
    std::optional<std::string> transient_memory;
    std::optional<std::string> async_compute; // the same for --async-compute
};

// Accept a manifest case name only for comparison. An update always covers the suite.
[[nodiscard]] GoldenRequest parse_golden(std::span<const std::string> args);

// Bound parsing and validate the editor envelope for both entry points.
[[nodiscard]] nlohmann::json decode(std::string_view text, int enclosing);
[[nodiscard]] std::uint32_t parse_pid(std::string_view text);

inline constexpr std::uint32_t kMaxWait = 1'000'000;
struct EditorReply {
    nlohmann::json envelope;
    bool ok;
};
[[nodiscard]] EditorReply invoke_editor(const Exchange& exchange, std::optional<std::uint32_t> pid,
                                        std::string_view method, const nlohmann::json& params,
                                        std::uint32_t wait = 0);

// UTF-8 arguments excluding the executable. Writes one compact JSON line.
// Exit 0 on success, 1 for an editor error, 2 for usage, 3 for transport/protocol.
[[nodiscard]] int run(std::span<const std::string> args, const Exchange& exchange,
                      std::ostream& out);

} // namespace aurore::cli
