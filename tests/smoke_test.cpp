// Milestone M0 smoke test: verifies the build/test pipeline works end to
// end (CMake configure -> build -> ctest run -> Catch2 discovery).
// Real engine tests begin with Milestone M1.

#include <aurore/placeholder.hpp>

#include <catch2/catch_test_macros.hpp>

TEST_CASE("Build pipeline smoke test", "[smoke]") {
    REQUIRE(aurore::placeholder_marker() == 0);
}
