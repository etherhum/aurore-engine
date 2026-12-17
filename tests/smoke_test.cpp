// Milestone M0 smoke test, updated for M1: verifies the build/test
// pipeline still works end to end now that real engine code exists.

#include <aurore/core/logging.hpp>

#include <catch2/catch_test_macros.hpp>
#include <optional>

TEST_CASE("Logging category can be created and used", "[smoke]") {
    aurore::core::LogCategory& first = aurore::core::Log::category("SmokeTest");
    CHECK(&first == &aurore::core::Log::category("SmokeTest")); // one stable handle
    const auto before = aurore::core::Log::last_sequence();
    AURORE_LOG_INFO("SmokeTest", "smoke test log line {}", 42);
    const auto lines = aurore::core::Log::lines_after(before);
    REQUIRE(lines.size() == 1);
    CHECK(lines[0].category == "SmokeTest");
    CHECK(lines[0].level == "info");
    CHECK(lines[0].message == "smoke test log line 42");
}

TEST_CASE("The runtime log level skips lower lines before formatting", "[smoke][log]") {
    using aurore::core::Log;
    using aurore::core::LogLevel;
    const LogLevel saved = Log::level();
    int formatted = 0;
    const auto before = Log::last_sequence();
    Log::set_level(LogLevel::Warn);
    AURORE_LOG_INFO("SmokeTest", "skipped {}", ++formatted);
    AURORE_LOG_WARN("SmokeTest", "kept {}", ++formatted);
    Log::set_level(saved);
    CHECK(formatted == 1); // the skipped call never evaluated its arguments
    const auto lines = Log::lines_after(before);
    REQUIRE(lines.size() == 1);
    CHECK(lines[0].message == "kept 1");
    CHECK(lines[0].level == "warning");

    CHECK(aurore::core::parse_log_level("debug") == LogLevel::Debug);
    CHECK(aurore::core::parse_log_level("warn") == LogLevel::Warn);
    CHECK(aurore::core::parse_log_level("warning") == LogLevel::Warn);
    CHECK(aurore::core::parse_log_level("off") == LogLevel::Off);
    CHECK_FALSE(aurore::core::parse_log_level("loud").has_value());
}

TEST_CASE("Trace calls are compiled out below AURORE_LOG_ACTIVE_LEVEL", "[smoke][log]") {
    int evaluated = 0;
    AURORE_LOG_TRACE("SmokeTest", "trace {}", ++evaluated);
#ifdef NDEBUG
    STATIC_REQUIRE(AURORE_LOG_ACTIVE_LEVEL == AURORE_LOG_LEVEL_INFO);
    CHECK(evaluated == 0);
#else
    STATIC_REQUIRE(AURORE_LOG_ACTIVE_LEVEL == AURORE_LOG_LEVEL_TRACE);
    CHECK(evaluated == 1);
#endif
}
