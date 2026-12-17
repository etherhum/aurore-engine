#pragma once

// The engine's logging facade (ADR-0042 Decision 7). No logging library leaks into this header:
// a call site checks a cheap runtime level, formats with std::format (format strings are checked
// at compile time) and hands one string to a non-template writer, which fans it out to the
// console, the in-memory ring (0041:T004) and any log file. Levels below AURORE_LOG_ACTIVE_LEVEL
// are removed at compile time: trace calls cost nothing in Release.

#include <aurore/core/log_ring.hpp>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#define AURORE_LOG_LEVEL_TRACE 0
#define AURORE_LOG_LEVEL_DEBUG 1
#define AURORE_LOG_LEVEL_INFO 2
#define AURORE_LOG_LEVEL_WARN 3
#define AURORE_LOG_LEVEL_ERROR 4
#define AURORE_LOG_LEVEL_FATAL 5
#define AURORE_LOG_LEVEL_OFF 6

// The lowest level compiled in: everything in Debug, info and above in Release. A build may
// define it (for example to AURORE_LOG_LEVEL_OFF) before this header is included.
#ifndef AURORE_LOG_ACTIVE_LEVEL
#ifdef NDEBUG
#define AURORE_LOG_ACTIVE_LEVEL AURORE_LOG_LEVEL_INFO
#else
#define AURORE_LOG_ACTIVE_LEVEL AURORE_LOG_LEVEL_TRACE
#endif
#endif

namespace aurore::core {

enum class LogLevel : std::uint8_t {
    Trace = AURORE_LOG_LEVEL_TRACE,
    Debug = AURORE_LOG_LEVEL_DEBUG,
    Info = AURORE_LOG_LEVEL_INFO,
    Warn = AURORE_LOG_LEVEL_WARN,
    Error = AURORE_LOG_LEVEL_ERROR,
    Fatal = AURORE_LOG_LEVEL_FATAL,
    Off = AURORE_LOG_LEVEL_OFF,
};

// The spelling `--log-level` accepts and the log prints: "trace", "debug", "info", "warning",
// "error", "critical", "off".
[[nodiscard]] std::string_view to_string(LogLevel level) noexcept;
// The level a spelling names; "warn" and "fatal" are accepted too. Case-sensitive.
[[nodiscard]] std::optional<LogLevel> parse_log_level(std::string_view text) noexcept;

// A category ("Platform", "Renderer"): an opaque handle that stays valid for the whole process.
// Call sites cache it on first use (the AURORE_LOG_* macros do).
class LogCategory;

namespace detail {
// The runtime level (Log::set_level); read on every call before anything is formatted.
inline std::atomic<LogLevel> g_log_level{LogLevel::Trace};
} // namespace detail

class Log {
public:
    // Creates the console sink and the ring. Safe to call more than once; the first log call
    // makes it implicitly.
    static void init();

    // The handle of a category, created on first use. The reference stays valid.
    [[nodiscard]] static LogCategory& category(std::string_view name);

    // The runtime level: lines below it are skipped before formatting. Trace at start.
    static void set_level(LogLevel level) noexcept {
        detail::g_log_level.store(level, std::memory_order_relaxed);
    }
    [[nodiscard]] static LogLevel level() noexcept {
        return detail::g_log_level.load(std::memory_order_relaxed);
    }
    [[nodiscard]] static bool enabled(LogLevel level) noexcept {
        return level != LogLevel::Off && level >= Log::level();
    }

    // Writes one already formatted message (the non-template writer behind the macros).
    static void write(LogCategory& category, LogLevel level, std::string_view message);

    template <typename... Args>
    static void log(LogCategory& category, LogLevel level, std::format_string<Args...> format,
                    Args&&... args) {
        if (enabled(level)) {
            write(category, level, std::format(format, std::forward<Args>(args)...));
        }
    }

    // Every category writes to the console and to an in-memory ring of the last lines
    // (0041:T004). add_file_sink also writes every line, from now on, to `path` (replaced, and
    // flushed per line). Throws std::runtime_error when the file cannot be opened.
    static void add_file_sink(const std::filesystem::path& path);
    // Stops writing to every file add_file_sink opened and closes them.
    static void close_file_sinks();

    // The kept lines logged after `sequence` (LogRing::after); the newest sequence so far.
    [[nodiscard]] static std::vector<LogLine>
    lines_after(std::uint64_t sequence, std::size_t max_lines = LogRing::kDefaultCapacity);
    [[nodiscard]] static std::uint64_t last_sequence();
};

} // namespace aurore::core

// One call site: compiled out below AURORE_LOG_ACTIVE_LEVEL; otherwise the category is resolved
// once per call site and nothing is formatted below the runtime level. `cat` must name the same
// category every time the call site runs (a literal or a constant).
#define AURORE_LOG_AT(level_value, level_enum, cat, ...)                                           \
    do {                                                                                           \
        if constexpr ((level_value) >= AURORE_LOG_ACTIVE_LEVEL) {                                  \
            if (::aurore::core::Log::enabled(::aurore::core::LogLevel::level_enum)) {              \
                static ::aurore::core::LogCategory& aurore_log_category_ =                         \
                    ::aurore::core::Log::category(cat);                                            \
                ::aurore::core::Log::log(aurore_log_category_,                                     \
                                         ::aurore::core::LogLevel::level_enum, __VA_ARGS__);       \
            }                                                                                      \
        }                                                                                          \
    } while (false)

#define AURORE_LOG_TRACE(cat, ...) AURORE_LOG_AT(AURORE_LOG_LEVEL_TRACE, Trace, cat, __VA_ARGS__)
#define AURORE_LOG_DEBUG(cat, ...) AURORE_LOG_AT(AURORE_LOG_LEVEL_DEBUG, Debug, cat, __VA_ARGS__)
#define AURORE_LOG_INFO(cat, ...) AURORE_LOG_AT(AURORE_LOG_LEVEL_INFO, Info, cat, __VA_ARGS__)
#define AURORE_LOG_WARN(cat, ...) AURORE_LOG_AT(AURORE_LOG_LEVEL_WARN, Warn, cat, __VA_ARGS__)
#define AURORE_LOG_ERROR(cat, ...) AURORE_LOG_AT(AURORE_LOG_LEVEL_ERROR, Error, cat, __VA_ARGS__)
#define AURORE_LOG_FATAL(cat, ...) AURORE_LOG_AT(AURORE_LOG_LEVEL_FATAL, Fatal, cat, __VA_ARGS__)
