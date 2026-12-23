// The Metal libraries (0047:T007), on a Mac: Apple's compiler takes every shader permutation, and
// each library holds the function its manifest or compile() names, for the right stage. The names
// and stages come from Apple's metal-readobj; no Metal device is needed.

#include <aurore/core/utf8.hpp>
#include <aurore/shader_system/shader_compiler.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <nlohmann/json.hpp>
#include <sstream>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "host_process.hpp"
#include "shader_permutations.hpp"

namespace {

using aurore::rhi::ShaderFormat;
using aurore::rhi::ShaderStage;
using namespace aurore::shader_system;

std::string read_text(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    REQUIRE(file);
    return {std::istreambuf_iterator<char>(file), {}};
}

void write_text(const std::filesystem::path& path, std::string_view text) {
    std::ofstream(path, std::ios::binary) << text;
}

std::string function_type(ShaderStage stage) {
    switch (stage) {
    case ShaderStage::Vertex:
        return "METALLIB_VERTEX_FUNCTION";
    case ShaderStage::Fragment:
        return "METALLIB_FRAGMENT_FUNCTION";
    case ShaderStage::Compute:
        return "METALLIB_COMPUTE_FUNCTION";
    }
    return {};
}

// Per library, its functions as "<name> <type>", one after the other.
std::map<std::string, std::string>
functions_of(const std::vector<std::filesystem::path>& libraries) {
    std::vector<std::string> arguments{"/usr/bin/env",
                                       std::string("DEVELOPER_DIR=") + AURORE_DEVELOPER_DIR,
                                       "/usr/bin/xcrun", "metal-readobj", "--sections"};
    for (const std::filesystem::path& library : libraries) {
        arguments.push_back(aurore::core::to_utf8(library));
    }
    std::filesystem::create_directories(aurore::test::process_scratch_root());
    const std::filesystem::path log = aurore::test::process_scratch_root() / "metal-readobj.log";
    const auto exit_code = run_process(arguments, log, std::stop_token{});
    const std::string text = read_text(log);
    INFO(text.substr(0, 2000));
    REQUIRE(exit_code == 0);

    std::map<std::string, std::string> result;
    std::istringstream lines(text);
    std::string file;
    std::string name;
    bool in_function = false;
    for (std::string line; std::getline(lines, line);) {
        const auto value = [&](std::string_view key) {
            const std::size_t at = line.find(key);
            return at == std::string::npos ? std::string{} : line.substr(at + key.size());
        };
        if (line.starts_with("File: ")) {
            file = value("File: ");
            result[file];
        } else if (line.ends_with(" Function {")) {
            in_function = true;
        } else if (in_function && !value(" Name: ").empty()) {
            name = value(" Name: ");
        } else if (in_function && !value(" Type: ").empty()) {
            const std::string type = value(" Type: ");
            result[file] += name + " " + type.substr(0, type.find(' '));
            in_function = false;
        }
    }
    return result;
}

} // namespace

TEST_CASE("Apple's compiler accepts every shader permutation", "[shader_system][metal_library]") {
    std::vector<aurore::test::Probe> probes =
        aurore::test::every_permutation(ShaderFormat::MetalLibrary);
    REQUIRE(probes.size() > 50);
    aurore::test::compile_all(probes);
    for (const aurore::test::Probe& probe : probes) {
        INFO(probe.name << "\n" << probe.error);
        CHECK(probe.error.empty());
    }
}

TEST_CASE("every built Metal library holds the function its manifest names",
          "[shader_system][metal_library]") {
    std::vector<std::filesystem::path> libraries;
    std::map<std::string, std::string> expected;
    for (const std::filesystem::path& directory :
         std::vector<std::filesystem::path>{AURORE_BUILT_SHADER_DIRS}) {
        ShaderLibrary metal(directory, ShaderFormat::MetalLibrary);
        ShaderLibrary spirv(directory, ShaderFormat::Spirv);
        const auto manifest = nlohmann::json::parse(read_text(directory / "manifest.json"));
        for (const auto& shader : manifest.at("shaders")) {
            const auto name = shader.at("name").get<std::string>();
            ShaderDefines defines;
            for (const auto& [key, value] : shader.at("defines").items()) {
                defines.emplace_back(key, value.get<std::string>());
            }
            CAPTURE(name);
            const aurore::rhi::ShaderModuleDesc library = metal.load(name, defines);
            const auto file = shader.at("formats").at("metallib").at("code").get<std::string>();
            libraries.push_back(directory / file);
            expected[aurore::core::to_utf8(libraries.back())] =
                library.code.entry + " " + function_type(library.stage);

            // The bindings are the same as in SPIR-V.
            const aurore::rhi::ShaderBindings& other = spirv.load(name, defines).bindings;
            CHECK(library.bindings.groups.size() == other.groups.size());
            CHECK(library.bindings.bindless_set.has_value() == other.bindless_set.has_value());
            CHECK(library.bindings.thread_group_size == other.thread_group_size);
        }
    }
    REQUIRE(libraries.size() > 50);
    CHECK(functions_of(libraries) == expected);
}

TEST_CASE("compile() builds a Metal library", "[shader_system][metal_library]") {
    const std::filesystem::path dir = aurore::test::process_scratch_root() / "metal_library";
    std::filesystem::create_directories(dir);
    CompileRequest request;
    request.source_path = std::filesystem::path(AURORE_SHADERS_DIR) / "shadow_alpha.frag.slang";
    request.stage = ShaderStage::Fragment;
    request.format = ShaderFormat::MetalLibrary;
    request.intermediate_dir = dir;
    const CompiledShader result = compile(request);
    CHECK(result.entry_point == "main_0");
    CHECK(result.reflection.bindings.bindless_set.has_value());
    CHECK(aurore::rhi::shader_module_error(result.module_desc(), ShaderStage::Fragment,
                                           ShaderFormat::MetalLibrary) == nullptr);
    const std::filesystem::path library = dir / "shadow_alpha.frag.slang.metallib";
    CHECK(functions_of({library}) ==
          std::map<std::string, std::string>{
              {aurore::core::to_utf8(library), "main_0 METALLIB_FRAGMENT_FUNCTION"}});

    // slangc accepts an unbounded array in a block, Apple's compiler does not (bindless.slang).
    request.source_path = dir / "refused.comp.slang";
    request.stage = ShaderStage::Compute;
    write_text(request.source_path, R"slang(
struct Table { Texture2D<float4> textures[]; };
ParameterBlock<Table> table;
RWStructuredBuffer<float4> values;
[shader("compute")][numthreads(1, 1, 1)]
void main(uint3 id : SV_DispatchThreadID) { values[0] = table.textures[id.x].Load(int3(0)); }
)slang");
    CHECK_THROWS_MATCHES(compile(request), std::runtime_error,
                         Catch::Matchers::MessageMatches(
                             Catch::Matchers::ContainsSubstring("metal failed compiling") &&
                             Catch::Matchers::ContainsSubstring("flexible array")));
}
