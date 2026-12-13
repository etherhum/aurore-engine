#include <aurore/core/logging.hpp>

#include <filesystem>
#include <fstream>
#include <mutex>
#include <spdlog/details/log_msg.h>
#include <spdlog/sinks/base_sink.h>
#include <spdlog/sinks/dist_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace aurore::core {

namespace {

constexpr const char* kPattern = "[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] [%n] %v";

// Keeps every line in the ring (0041:T004).
class RingSink final : public spdlog::sinks::base_sink<std::mutex> {
public:
    explicit RingSink(LogRing& ring) : ring_(ring) {}

protected:
    void sink_it_(const spdlog::details::log_msg& msg) override {
        spdlog::memory_buf_t formatted;
        formatter_->format(msg, formatted);
        std::string line(formatted.data(), formatted.size());
        while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) {
            line.pop_back();
        }
        const spdlog::string_view_t level = spdlog::level::to_string_view(msg.level);
        static_cast<void>(ring_.push(std::string(level.data(), level.size()),
                                     std::string(msg.logger_name.data(), msg.logger_name.size()),
                                     std::string(msg.payload.data(), msg.payload.size()),
                                     std::move(line)));
    }
    void flush_() override {}

private:
    LogRing& ring_;
};

// A log file opened from a std::filesystem::path (so a non-ASCII Windows path works), replaced
// at start and flushed after every line so a reader sees each line as it is logged.
class PathFileSink final : public spdlog::sinks::base_sink<std::mutex> {
public:
    explicit PathFileSink(const std::filesystem::path& path)
        : file_(path, std::ios::binary | std::ios::trunc) {
        if (!file_) {
            throw std::runtime_error("cannot open the log file " + path.string());
        }
    }

protected:
    void sink_it_(const spdlog::details::log_msg& msg) override {
        spdlog::memory_buf_t formatted;
        formatter_->format(msg, formatted);
        file_.write(formatted.data(), static_cast<std::streamsize>(formatted.size()));
        file_.flush();
    }
    void flush_() override {
        file_.flush();
    }

private:
    std::ofstream file_;
};

// Every category logger writes to this one sink, which fans out to the console, the ring and
// the optional file.
struct LogState {
    std::shared_ptr<spdlog::sinks::dist_sink_mt> sinks;
    LogRing ring;
    std::mutex category_mutex;
    std::mutex file_mutex;
    std::vector<std::shared_ptr<spdlog::sinks::sink>> files;
};

LogState& state() {
    static LogState instance;
    return instance;
}

std::once_flag g_init_flag;

void do_init() {
    spdlog::set_pattern(kPattern);
    spdlog::set_level(spdlog::level::trace);
    LogState& log = state();
    log.sinks = std::make_shared<spdlog::sinks::dist_sink_mt>();
    auto console = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    console->set_pattern(kPattern);
    log.sinks->add_sink(console);
    auto ring = std::make_shared<RingSink>(log.ring);
    ring->set_pattern(kPattern);
    log.sinks->add_sink(ring);
}

} // namespace

void Log::init() {
    std::call_once(g_init_flag, do_init);
}

std::shared_ptr<spdlog::logger> Log::category(const std::string& name) {
    init();

    if (auto existing = spdlog::get(name)) {
        return existing;
    }
    LogState& log = state();
    const std::scoped_lock lock(log.category_mutex);
    if (auto existing = spdlog::get(name)) {
        return existing;
    }
    auto logger = std::make_shared<spdlog::logger>(name, log.sinks);
    logger->set_level(spdlog::level::trace);
    spdlog::register_logger(logger);
    return logger;
}

void Log::add_file_sink(const std::filesystem::path& path) {
    init();
    auto file = std::make_shared<PathFileSink>(path);
    file->set_pattern(kPattern);
    LogState& log = state();
    const std::scoped_lock lock(log.file_mutex);
    log.sinks->add_sink(file);
    log.files.push_back(std::move(file));
}

void Log::close_file_sinks() {
    init();
    LogState& log = state();
    const std::scoped_lock lock(log.file_mutex);
    for (const std::shared_ptr<spdlog::sinks::sink>& file : log.files) {
        log.sinks->remove_sink(file);
    }
    log.files.clear();
}

std::vector<LogLine> Log::lines_after(std::uint64_t sequence, std::size_t max_lines) {
    init();
    return state().ring.after(sequence, max_lines);
}

std::uint64_t Log::last_sequence() {
    init();
    return state().ring.last_sequence();
}

} // namespace aurore::core
