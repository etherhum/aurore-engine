#include <aurore/core/utf8.hpp>
#include <aurore/shader_system/shader_compiler.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <vector>

#include "test_scratch.hpp"

using namespace aurore::shader_system;

namespace {

std::filesystem::path fixture(const char* file_name) {
    return std::filesystem::path(AURORE_SHADER_SYSTEM_FIXTURES_DIR) / file_name;
}

// Each test gets its own subdirectory so parallel/repeated test runs
// never race on the same intermediate files.
std::filesystem::path scratch_dir(const char* name) {
    const std::filesystem::path dir =
        aurore::test::process_scratch_root() / "shader_compiler" / name;
    std::filesystem::create_directories(dir);
    return dir;
}

} // namespace

// These tests invoke the real `slangc` (docs/setup/toolchain.md) as a
// subprocess - unlike the reflection-JSON
// parser tests (test_shader_reflection.cpp), which only parse frozen
// fixtures. This is acceptable here because slangc is already a
// repo-wide build requirement (CI installs it explicitly - see
// .github/workflows/ci.yml), not a GPU/device dependency (KI-0001
// is about GPU-dependent code, not CLI-tool availability).

TEST_CASE("compile() succeeds for a valid Slang compute shader",
          "[shader_system][shader_compiler]") {
    CompileRequest request;
    request.format = aurore::rhi::ShaderFormat::Spirv;
    request.source_path = fixture("valid_compute.slang");
    request.stage = ShaderStage::Compute;
    request.entry_point = "main";
    request.intermediate_dir = scratch_dir("valid_compute");

    const CompiledShader result = compile(request);

    CHECK(result.stage == ShaderStage::Compute);
    CHECK(result.entry_point == "main");
    CHECK(result.format == aurore::rhi::ShaderFormat::Spirv);
    // A valid SPIR-V module always starts with the magic number 0x07230203.
    REQUIRE(result.bytes.size() >= 4);
    CHECK(std::vector(result.bytes.begin(), result.bytes.begin() + 4) ==
          std::vector<std::uint8_t>{0x03, 0x02, 0x23, 0x07});
    const aurore::rhi::ShaderModuleDesc module_desc = result.module_desc();
    CHECK(module_desc.code.bytes.data() == result.bytes.data());
    CHECK(aurore::rhi::shader_module_error(module_desc, ShaderStage::Compute, result.format) ==
          nullptr);
}

TEST_CASE("compile() produces the requested format and refuses a request without one",
          "[shader_system][shader_compiler]") {
    CompileRequest request;
    request.source_path = fixture("valid_compute.slang");
    request.stage = ShaderStage::Compute;
    request.intermediate_dir = scratch_dir("metal_source");
    CHECK_THROWS_AS(compile(request), std::invalid_argument);

    request.format = aurore::rhi::ShaderFormat::MetalSource;
    const CompiledShader result = compile(request);
    CHECK(result.format == aurore::rhi::ShaderFormat::MetalSource);
    const std::string source(result.bytes.begin(), result.bytes.end());
    CHECK(source.find("[[kernel]]") != std::string::npos);
}

TEST_CASE("compile() throws std::runtime_error for invalid Slang source",
          "[shader_system][shader_compiler]") {
    CompileRequest request;
    request.format = aurore::rhi::ShaderFormat::Spirv;
    request.source_path = fixture("invalid_syntax.slang");
    request.stage = ShaderStage::Compute;
    request.entry_point = "main";
    request.intermediate_dir = scratch_dir("invalid_syntax");

    CHECK_THROWS_AS(compile(request), std::runtime_error);
}

TEST_CASE("compile() passes permutation defines through to slangc",
          "[shader_system][shader_compiler]") {
    CompileRequest request;
    request.format = aurore::rhi::ShaderFormat::Spirv;
    request.source_path = fixture("requires_define.slang");
    request.stage = ShaderStage::Compute;
    request.entry_point = "main";
    request.intermediate_dir = scratch_dir("requires_define_without_flag");

    // Without the define, the shader's own #error directive fails
    // compilation - proving defines are not accidentally always passed.
    CHECK_THROWS_AS(compile(request), std::runtime_error);

    request.defines = {{"MY_FLAG", "1"}};
    request.intermediate_dir = scratch_dir("requires_define_with_flag");

    const CompiledShader result = compile(request);
    CHECK_FALSE(result.bytes.empty());
}

TEST_CASE("compile() reads and writes paths with spaces and non-ASCII letters",
          "[shader_system][shader_compiler]") {
    const std::filesystem::path dir =
        scratch_dir("utf8") / aurore::core::path_from_utf8("dossier été 木 a");
    // A real shader, with the modules it imports.
    std::filesystem::copy(AURORE_SHADERS_DIR, dir, std::filesystem::copy_options::recursive);
    const std::filesystem::path source = dir / aurore::core::path_from_utf8("maillé 木.frag.slang");
    std::filesystem::rename(dir / "textured_mesh.frag.slang", source);

    CompileRequest request;
    request.format = aurore::rhi::ShaderFormat::Spirv;
    request.source_path = source;
    request.stage = ShaderStage::Fragment;
    request.defines = {{"DEBUG_HEATMAP", "0"}};
    request.intermediate_dir = dir / aurore::core::path_from_utf8("sortie é");
    const CompiledShader result = compile(request);
    CHECK_FALSE(result.bytes.empty());

    // The same shader as under its own name.
    request.source_path = std::filesystem::path(AURORE_SHADERS_DIR) / "textured_mesh.frag.slang";
    request.intermediate_dir = scratch_dir("utf8_reference");
    const CompiledShader reference = compile(request);
    CHECK(result.bytes == reference.bytes);
    CHECK(result.reflection.bindings.groups.size() == reference.reflection.bindings.groups.size());
    CHECK_FALSE(result.reflection.bindings.groups.empty());

    // A failure names the file.
    std::filesystem::copy_file(fixture("invalid_syntax.slang"), source,
                               std::filesystem::copy_options::overwrite_existing);
    request.source_path = source;
    CHECK_THROWS_AS(compile(request), std::runtime_error);
}

TEST_CASE("compile() stops on request", "[shader_system][shader_compiler]") {
    CompileRequest request;
    request.format = aurore::rhi::ShaderFormat::Spirv;
    request.source_path = fixture("valid_compute.slang");
    request.stage = ShaderStage::Compute;
    request.intermediate_dir = scratch_dir("stopped");
    std::stop_source stop;
    stop.request_stop();
    CHECK_THROWS_AS(compile(request, stop.get_token()), std::runtime_error);
}
