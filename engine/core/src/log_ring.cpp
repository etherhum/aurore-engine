#include <aurore/core/log_ring.hpp>

#include <algorithm>
#include <utility>

namespace aurore::core {

LogRing::LogRing(std::size_t capacity) : capacity_(std::max<std::size_t>(capacity, 1)) {}

std::uint64_t LogRing::push(std::string level, std::string category, std::string message,
                            std::string formatted) {
    const std::scoped_lock lock(mutex_);
    ++last_sequence_;
    if (lines_.size() == capacity_) {
        lines_.pop_front();
    }
    lines_.push_back(LogLine{.sequence = last_sequence_,
                             .level = std::move(level),
                             .category = std::move(category),
                             .message = std::move(message),
                             .formatted = std::move(formatted)});
    return last_sequence_;
}

std::vector<LogLine> LogRing::after(std::uint64_t sequence, std::size_t max_lines) const {
    const std::scoped_lock lock(mutex_);
    std::vector<LogLine> found;
    // Sequences are consecutive, so the first line after `sequence` is found by offset.
    if (lines_.empty() || sequence >= last_sequence_) {
        return found;
    }
    const std::uint64_t first = lines_.front().sequence;
    const std::size_t start = sequence < first ? 0 : static_cast<std::size_t>(sequence - first + 1);
    const std::size_t count = std::min(max_lines, lines_.size() - start);
    found.reserve(count);
    for (std::size_t i = start; i < start + count; ++i) {
        found.push_back(lines_[i]);
    }
    return found;
}

std::uint64_t LogRing::last_sequence() const {
    const std::scoped_lock lock(mutex_);
    return last_sequence_;
}

} // namespace aurore::core
