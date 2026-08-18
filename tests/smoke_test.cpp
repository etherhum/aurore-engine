// Milestone M0 smoke test, updated for M1: verifies the build/test
// pipeline still works end to end now that real engine code exists.

#include <aurore/core/logging.hpp>

#include <catch2/catch_test_macros.hpp>

TEST_CASE("Logging category can be created and used", "[smoke]") {
    auto logger = aurore::core::Log::category("SmokeTest");
    REQUIRE(logger != nullptr);
    AURORE_LOG_INFO("SmokeTest", "smoke test log line");
}
