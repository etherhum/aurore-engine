#pragma once

#include <functional>
#include <iosfwd>
#include <nlohmann/json_fwd.hpp>
#include <string_view>

namespace aurore::cli {

// Return the MCP result object. Invalid arguments are a JSON-RPC parameter
// error. Tool execution failures belong in the result's isError field.
using McpHandler =
    std::function<nlohmann::json(std::string_view method, const nlohmann::json& params)>;

// One session per invocation. EOF closes it. Each reply is flushed before the
// next read. A broken transport returns the CLI transport exit code (3).
[[nodiscard]] int serve_mcp(std::istream& input, std::ostream& output, const McpHandler& handle);

} // namespace aurore::cli
