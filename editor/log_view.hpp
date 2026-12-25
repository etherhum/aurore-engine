#pragma once

#include <aurore/core/log_ring.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace aurore::editor {

enum class LogSeverity : std::uint8_t { Detail, Info, Warning, Error };

// By the level's name in a LogLine; an unknown one is Info.
[[nodiscard]] LogSeverity log_severity(std::string_view level) noexcept;

// The lines of the Log tab (0051:T004): the last ones, those the user cleared left out, and which
// of them the filter and the search show. No interface code.
class LogView {
public:
    explicit LogView(std::size_t capacity = core::LogRing::kDefaultCapacity)
        : capacity_(capacity) {}

    // The sequence of the last line added: ask the log for what came after it.
    [[nodiscard]] std::uint64_t cursor() const noexcept {
        return cursor_;
    }
    // Newer lines, in order. The oldest ones beyond the capacity go.
    void add(std::vector<core::LogLine> lines);
    void clear() noexcept;

    // Shows the lines of `least` and above whose category or message contains `search`, in any
    // case.
    void set_filter(LogSeverity least, std::string_view search);

    [[nodiscard]] std::size_t shown() const noexcept {
        return shown_.size();
    }
    [[nodiscard]] const core::LogLine& line(std::size_t shown_index) const {
        return lines_[shown_[shown_index]];
    }
    [[nodiscard]] std::size_t total() const noexcept {
        return lines_.size();
    }

private:
    void refresh();

    std::size_t capacity_;
    std::vector<core::LogLine> lines_;
    std::vector<std::size_t> shown_;
    std::uint64_t cursor_ = 0;
    LogSeverity least_ = LogSeverity::Detail;
    std::string search_; // lower case
};

} // namespace aurore::editor
