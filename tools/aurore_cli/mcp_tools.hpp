#pragma once

#include <map>

#include "cli.hpp"

namespace aurore::cli {

// Cache the exact registry names advertised in a session. A normalized tool
// name is never converted back to a command by guessing where dots belong.
class McpTools {
public:
    [[nodiscard]] nlohmann::json handle(std::string_view method, const nlohmann::json& params,
                                        const Exchange& exchange);

private:
    [[nodiscard]] nlohmann::json list(const Exchange& exchange);
    std::map<std::string, std::string> names_;
};

} // namespace aurore::cli
