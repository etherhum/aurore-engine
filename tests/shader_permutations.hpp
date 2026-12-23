#pragma once

// Every shader permutation of the repository, compiled in parallel (the Metal tests).

#include <aurore/core/utf8.hpp>
#include <aurore/rhi/shader.hpp>
#include <aurore/shader_system/permutation.hpp>
#include <aurore/shader_system/shader_compiler.hpp>

#include <algorithm>
#include <atomic>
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

namespace aurore::test {

struct Probe {
    std::string name; // "textured_mesh.frag DEBUG_HEATMAP=0,..."
    shader_system::CompileRequest request;
    std::string error; // empty = it compiled
    shader_system::ReflectionData reflection;

    // The reflection slangc wrote, beside the code.
    [[nodiscard]] std::filesystem::path reflection_path() const {
        const std::string suffix =
            shader_system::PermutationCombination{.defines = request.defines}.suffix();
        return request.intermediate_dir /
               core::path_from_utf8(core::to_utf8(request.source_path.filename()) +
                                    (suffix.empty() ? "" : "." + suffix) + ".json");
    }
};

inline shader_system::ShaderStage stage_of(const std::string& name) {
    if (name.ends_with(".vert")) {
        return shader_system::ShaderStage::Vertex;
    }
    return name.ends_with(".frag") ? shader_system::ShaderStage::Fragment
                                   : shader_system::ShaderStage::Compute;
}

// Every permutation of every shader in shaders/, to compile to `format`.
inline std::vector<Probe> every_permutation(rhi::ShaderFormat format) {
    const std::filesystem::path dir =
        process_scratch_root() / "every_permutation" / rhi::shader_format_name(format);
    std::vector<Probe> probes;
    for (const auto& file : std::filesystem::directory_iterator(AURORE_SHADERS_DIR)) {
        const std::string name = core::to_utf8(file.path().stem());
        if (file.path().extension() != ".slang" ||
            !(name.ends_with(".vert") || name.ends_with(".frag") || name.ends_with(".comp"))) {
            continue;
        }
        std::vector<shader_system::PermutationKey> keys;
        std::filesystem::path metadata_path = file.path();
        metadata_path += ".json";
        if (std::ifstream metadata(metadata_path); metadata.is_open()) {
            const auto json = nlohmann::json::parse(metadata);
            for (const auto& [key, values] : json.at("permutations").items()) {
                keys.push_back({.name = key, .values = values.get<std::vector<std::string>>()});
            }
        }
        for (const shader_system::PermutationCombination& combination :
             shader_system::enumerate_permutations(keys)) {
            std::string probe_name = name;
            if (!combination.defines.empty()) {
                probe_name.append(" ").append(combination.suffix());
            }
            probes.push_back({.name = std::move(probe_name),
                              .request = {.source_path = file.path(),
                                          .format = format,
                                          .stage = stage_of(name),
                                          .entry_point = "main",
                                          .defines = combination.defines,
                                          .intermediate_dir = dir},
                              .error = {},
                              .reflection = {}});
        }
    }
    return probes;
}

// Compiles them on up to 8 threads and fills their `error` and `reflection`.
inline void compile_all(std::vector<Probe>& probes) {
    std::atomic<std::size_t> next{0};
    std::vector<std::jthread> workers;
    const unsigned count = std::clamp(std::thread::hardware_concurrency(), 1U, 8U);
    workers.reserve(count);
    for (unsigned i = 0; i < count; ++i) {
        workers.emplace_back([&] {
            for (std::size_t at = next++; at < probes.size(); at = next++) {
                try {
                    probes[at].reflection = shader_system::compile(probes[at].request).reflection;
                } catch (const std::exception& error) {
                    probes[at].error = error.what();
                }
            }
        });
    }
}

} // namespace aurore::test
