#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace aurore::core {

// One log line kept in memory (0041:T004, spec 0041 R4): a sequence number that grows by one per
// line from 1, the level name ("info", "warning"...), the category and the message, plus the line
// as the console prints it.
struct LogLine {
    std::uint64_t sequence = 0;
    std::string level;
    std::string category;
    std::string message;
    std::string formatted;
};

// The last `capacity` log lines, so a caller can ask for what was logged after a line it has
// already seen (the automation endpoint, M41). Thread-safe: any thread may log.
class LogRing {
public:
    static constexpr std::size_t kDefaultCapacity = 4096;

    explicit LogRing(std::size_t capacity = kDefaultCapacity);

    // Appends a line and returns its sequence number. The oldest line is dropped when full.
    std::uint64_t push(std::string level, std::string category, std::string message,
                       std::string formatted);

    // The lines whose sequence is greater than `sequence`, oldest first, at most `max_lines`
    // (the oldest ones when more are kept). Lines already dropped are not returned: compare the
    // first sequence with `sequence + 1` to see a gap.
    [[nodiscard]] std::vector<LogLine> after(std::uint64_t sequence,
                                             std::size_t max_lines = kDefaultCapacity) const;

    // The sequence of the last line pushed; 0 before the first.
    [[nodiscard]] std::uint64_t last_sequence() const;
    [[nodiscard]] std::size_t capacity() const noexcept {
        return capacity_;
    }

private:
    mutable std::mutex mutex_;
    std::deque<LogLine> lines_;
    std::size_t capacity_;
    std::uint64_t last_sequence_ = 0;
};

} // namespace aurore::core
