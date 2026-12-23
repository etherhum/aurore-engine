// The Metal portability probe (0044:T003, ADR-0043 Decision 4): every shader permutation is
// compiled to Metal source with slangc. It proves only that slangc emits a source;
// test_metal_library.cpp gives it to Apple's compiler on a Mac. The shaders that fail are listed in
// metal-probe-failures.txt, which may only shrink: the test fails for a failure not listed and for
// a listed shader that compiles.

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "shader_permutations.hpp"

using aurore::test::compile_all;
using aurore::test::every_permutation;
using aurore::test::Probe;

namespace {

// Name to slot, from the entry point's own list in slangc's reflection. parse_reflection_json reads
// the parameters instead, so the two are independent. A block of SPIR-V has its set, and the push
// constants have no slot there.
std::map<std::string, std::uint32_t> written_slots(const nlohmann::json& entry_point) {
    std::map<std::string, std::uint32_t> slots;
    for (const nlohmann::json& parameter : entry_point.at("bindings")) {
        const nlohmann::json& binding = parameter.contains("bindings")
                                            ? parameter.at("bindings").at(0)
                                            : parameter.at("binding");
        const auto kind = binding.at("kind").get<std::string>();
        if (kind == "subElementRegisterSpace" || kind == "constantBuffer") {
            slots.emplace(parameter.at("name").get<std::string>(),
                          binding.at("index").get<std::uint32_t>());
        }
    }
    return slots;
}

std::map<std::string, std::uint32_t> parsed_slots(const aurore::rhi::ShaderBindings& bindings) {
    std::map<std::string, std::uint32_t> slots;
    for (const aurore::rhi::BindGroupLayout& group : bindings.groups) {
        slots.emplace(group.name, group.set);
    }
    if (bindings.bindless_set) {
        slots.emplace("bindless", *bindings.bindless_set);
    }
    if (bindings.push_constant_slot) {
        slots.emplace("pc", *bindings.push_constant_slot);
    }
    return slots;
}

} // namespace

TEST_CASE("every shader's slots and thread-group size are those slangc gives",
          "[shader_system][metal_probe]") {
    using aurore::rhi::ShaderFormat;
    using aurore::shader_system::ShaderStage;
    for (const ShaderFormat format : {ShaderFormat::Spirv, ShaderFormat::MetalSource}) {
        std::vector<Probe> probes = every_permutation(format);
        compile_all(probes);
        std::size_t push_constants = 0;
        for (const Probe& probe : probes) {
            INFO(aurore::rhi::shader_format_name(format) << " " << probe.name << "\n"
                                                         << probe.error);
            REQUIRE(probe.error.empty());
            std::ifstream file(probe.reflection_path());
            REQUIRE(file.is_open());
            const nlohmann::json entry_point = nlohmann::json::parse(file).at("entryPoints").at(0);
            const aurore::rhi::ShaderBindings& bindings = probe.reflection.bindings;
            CHECK(parsed_slots(bindings) == written_slots(entry_point));
            CHECK(entry_point.contains("threadGroupSize") ==
                  (probe.request.stage == ShaderStage::Compute));
            CHECK(nlohmann::json(bindings.thread_group_size) ==
                  entry_point.value("threadGroupSize", nlohmann::json{0, 0, 0}));
            push_constants += bindings.push_constant_slot ? 1 : 0;
            if (format == ShaderFormat::MetalSource) {
                CHECK(stage_slots_error(bindings).empty());
            }
        }
        CHECK((push_constants > 0) == (format == ShaderFormat::MetalSource));

        // The engine's graphics pipelines: each device's rule accepts every permutation.
        for (const auto& [vertex_name, fragment_name] : std::map<std::string, std::string>{
                 {"textured_mesh.vert", "textured_mesh.frag"},
                 {"foliage_mesh.vert", "textured_mesh.frag"},
                 {"grass.vert", "textured_mesh.frag"},
                 {"terrain.vert SHADOW_DEPTH=0", "terrain.frag"},
                 {"shadow_alpha.vert", "shadow_alpha.frag"},
                 {"foliage_shadow_alpha.vert", "shadow_alpha.frag"},
                 {"environment_background.vert", "environment_background.frag"},
                 {"environment_background.vert", "post_process.frag"},
                 {"ui.vert", "ui.frag"}}) {
            CAPTURE(vertex_name, fragment_name);
            const auto vertex = std::ranges::find(probes, vertex_name, &Probe::name);
            REQUIRE(vertex != probes.end());
            std::size_t pairs = 0;
            for (const Probe& fragment : probes) {
                if (fragment.name.starts_with(fragment_name)) {
                    ++pairs;
                    aurore::rhi::ShaderBindings pipeline = vertex->reflection.bindings;
                    CHECK((format == ShaderFormat::MetalSource
                               ? stage_slots_error(pipeline, fragment.reflection.bindings)
                               : add_stage_bindings(pipeline, fragment.reflection.bindings))
                              .empty());
                }
            }
            CHECK(pairs > 0);
        }
    }
}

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
