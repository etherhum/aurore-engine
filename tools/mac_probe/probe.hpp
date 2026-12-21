#pragma once

#include <format>
#include <source_location>
#include <stdexcept>
#include <string_view>

namespace probe {

// A failed check names its line and stops the probe with a nonzero exit.
inline void require(bool condition, std::string_view what,
                    std::source_location where = std::source_location::current()) {
    if (!condition) {
        throw std::runtime_error(std::format("{}:{}: {}", where.file_name(), where.line(), what));
    }
}

void language();
void jobs();
void physics();
void libraries();

} // namespace probe
