#include <aurore/core/logging.hpp>

#include <mutex>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

namespace aurore::core {

namespace {

std::once_flag g_init_flag;

void do_init() {
    spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] [%n] %v");
    spdlog::set_level(spdlog::level::trace);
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

    auto logger = spdlog::stdout_color_mt(name);
    logger->set_level(spdlog::level::trace);
    return logger;
}

} // namespace aurore::core
