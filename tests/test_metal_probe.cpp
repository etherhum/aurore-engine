// The Metal portability probe (0044:T003, ADR-0043 Decision 4): every shader permutation is
// compiled to Metal source with slangc. It proves only that slangc emits a source, not that
// Apple's compiler accepts it. The shaders that fail are listed in metal-probe-failures.txt, which
// may only shrink: the test fails for a failure not listed and for a listed shader that compiles.

#include <aurore/core/utf8.hpp>
#include <aurore/shader_system/permutation.hpp>
#include <aurore/shader_system/shader_compiler.hpp>

#include <algorithm>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "test_scratch.hpp"

using namespace aurore::shader_system;

namespace {

struct Probe {
    std::string name; // "textured_mesh.frag DEBUG_HEATMAP=0,..."
    CompileRequest request;
    std::string error; // empty = slangc emitted a source
};

ShaderStage stage_of(const std::string& name) {
    if (name.ends_with(".vert")) {
        return ShaderStage::Vertex;
    }
    return name.ends_with(".frag") ? ShaderStage::Fragment : ShaderStage::Compute;
}

std::vector<Probe> every_permutation() {
    std::vector<Probe> probes;
    for (const auto& file : std::filesystem::directory_iterator(AURORE_SHADERS_DIR)) {
        const std::string name = aurore::core::to_utf8(file.path().stem());
        if (file.path().extension() != ".slang" ||
            !(name.ends_with(".vert") || name.ends_with(".frag") || name.ends_with(".comp"))) {
            continue;
        }
        std::vector<PermutationKey> keys;
        std::filesystem::path metadata_path = file.path();
        metadata_path += ".json";
        if (std::ifstream metadata(metadata_path); metadata.is_open()) {
            const auto json = nlohmann::json::parse(metadata);
            for (const auto& [key, values] : json.at("permutations").items()) {
                keys.push_back({.name = key, .values = values.get<std::vector<std::string>>()});
            }
        }
        for (const PermutationCombination& combination : enumerate_permutations(keys)) {
            std::string probe_name = name;
            if (!combination.defines.empty()) {
                probe_name.append(" ").append(combination.suffix());
            }
            probes.push_back({.name = std::move(probe_name),
                              .request = {.source_path = file.path(),
                                          .format = aurore::rhi::ShaderFormat::MetalSource,
                                          .stage = stage_of(name),
                                          .entry_point = "main",
                                          .defines = combination.defines,
                                          .intermediate_dir =
                                              aurore::test::process_scratch_root() / "metal_probe"},
                              .error = {}});
        }
    }
    return probes;
}

} // namespace

TEST_CASE("every shader compiles to Metal source except the listed ones",
          "[shader_system][metal_probe]") {
    std::vector<Probe> probes = every_permutation();
    REQUIRE(probes.size() > 50);
    {
        std::atomic<std::size_t> next{0};
        std::vector<std::jthread> workers;
        const unsigned count = std::clamp(std::thread::hardware_concurrency(), 1U, 8U);
        workers.reserve(count);
        for (unsigned i = 0; i < count; ++i) {
            workers.emplace_back([&] {
                for (std::size_t at = next++; at < probes.size(); at = next++) {
                    try {
                        static_cast<void>(compile(probes[at].request));
                    } catch (const std::exception& error) {
                        probes[at].error = error.what();
                    }
                }
            });
        }
    }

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
