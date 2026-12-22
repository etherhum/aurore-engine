// The Metal portability probe (0044:T003, ADR-0043 Decision 4): every shader permutation is
// compiled to Metal source with slangc. It proves only that slangc emits a source;
// test_metal_library.cpp gives it to Apple's compiler on a Mac. The shaders that fail are listed in
// metal-probe-failures.txt, which may only shrink: the test fails for a failure not listed and for
// a listed shader that compiles.

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <fstream>
#include <string>
#include <vector>

#include "shader_permutations.hpp"

using aurore::test::compile_all;
using aurore::test::every_permutation;
using aurore::test::Probe;

TEST_CASE("every shader compiles to Metal source except the listed ones",
          "[shader_system][metal_probe]") {
    std::vector<Probe> probes = every_permutation(aurore::rhi::ShaderFormat::MetalSource);
    REQUIRE(probes.size() > 50);
    compile_all(probes);

    std::vector<std::string> listed;
    std::ifstream list(AURORE_METAL_PROBE_LIST);
    REQUIRE(list.is_open());
    for (std::string line; std::getline(list, line);) {
        if (!line.empty() && line.front() != '#') {
            listed.push_back(line);
        }
    }

    std::size_t failures = 0;
    for (const Probe& probe : probes) {
        const bool expected = std::ranges::find(listed, probe.name) != listed.end();
        if (!probe.error.empty()) {
            ++failures;
        }
        INFO(probe.name << "\n" << probe.error);
        if (expected) {
            // It compiles now: remove it from metal-probe-failures.txt.
            CHECK_FALSE(probe.error.empty());
        } else {
            CHECK(probe.error.empty());
        }
    }
    // No stale entry either (a renamed or deleted shader).
    CHECK(failures == listed.size());
}
