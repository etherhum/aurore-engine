#pragma once

#include <cstdint>
#include <iosfwd>
#include <optional>
#include <span>
#include <string>

namespace aurore::cli {

// The whole tool behind main: editor commands, the MCP bridge, scenarios and golden
// images. UTF-8 arguments excluding the executable. Returns the exit code.
[[nodiscard]] int dispatch(std::span<const std::string> args, std::istream& in, std::ostream& out);

// The MCP session of `aurore mcp`, bound to the first editor it reaches.
[[nodiscard]] int bridge(std::optional<std::uint32_t> pid, std::istream& in, std::ostream& out);

} // namespace aurore::cli
