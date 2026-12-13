#pragma once

#include <aurore/core/log_ring.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <spdlog/spdlog.h>
#include <string>
#include <vector>

namespace aurore::core {

// Thin wrapper around spdlog providing per-category loggers with a
// consistent console pattern. See ADR/spec 0001-platform-layer (Q2):
// spdlog was chosen over an in-house logger.
class Log {
public:
    // Initializes the default console sink and pattern. Must be called
    // once before any category() call. Safe to call more than once
    // (subsequent calls are no-ops).
    static void init();

    // Returns (creating if necessary) the logger for the given category,
    // e.g. "Platform", "Renderer".
    static std::shared_ptr<spdlog::logger> category(const std::string& name);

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

#define AURORE_LOG_TRACE(cat, ...) ::aurore::core::Log::category(cat)->trace(__VA_ARGS__)
#define AURORE_LOG_DEBUG(cat, ...) ::aurore::core::Log::category(cat)->debug(__VA_ARGS__)
#define AURORE_LOG_INFO(cat, ...) ::aurore::core::Log::category(cat)->info(__VA_ARGS__)
#define AURORE_LOG_WARN(cat, ...) ::aurore::core::Log::category(cat)->warn(__VA_ARGS__)
#define AURORE_LOG_ERROR(cat, ...) ::aurore::core::Log::category(cat)->error(__VA_ARGS__)
#define AURORE_LOG_FATAL(cat, ...) ::aurore::core::Log::category(cat)->critical(__VA_ARGS__)
