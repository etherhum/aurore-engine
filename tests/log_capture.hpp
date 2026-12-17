#pragma once

#include <aurore/core/logging.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

namespace aurore::test {

// What one category logs while this object lives, read back from the log ring (0041:T004)
// rather than from a sink attached to the logging library (ADR-0042 Decision 7).
class LogCapture {
public:
    explicit LogCapture(std::string category)
        : category_(std::move(category)), start_(core::Log::last_sequence()) {}

    // How many times `needle` occurs in the category's formatted lines since construction.
    [[nodiscard]] std::size_t count(const std::string& needle) const {
        std::size_t found = 0;
        for (const core::LogLine& line : core::Log::lines_after(start_)) {
            if (line.category != category_) {
                continue;
            }
            for (std::size_t at = line.formatted.find(needle); at != std::string::npos;
                 at = line.formatted.find(needle, at + needle.size())) {
                ++found;
            }
        }
        return found;
    }

private:
    std::string category_;
    std::uint64_t start_;
};

} // namespace aurore::test
