#include <aurore/shader_system/shader_compiler.hpp>

#include <catch2/catch_test_macros.hpp>

using namespace aurore::shader_system;

namespace {

std::filesystem::path shader_source(const char* file_name) {
    return std::filesystem::path(AURORE_SHADERS_DIR) / file_name;
}

std::filesystem::path scratch_dir(const char* name) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "aurore_shader_port_tests" / name;
    std::filesystem::create_directories(dir);
    return dir;
}

const ShaderParameter* find_by_name(const ReflectionData& data, const std::string& name) {
    for (const ShaderParameter& p : data.parameters) {
        if (p.name == name) {
            return &p;
        }
    }
    return nullptr;
}

} // namespace

// Regression coverage (T010) for the real, shipped Slang shaders under
// shaders/ - not fixtures. These invoke the real slangc, same rationale
// as test_shader_compiler.cpp (already a repo-wide build requirement,
// not a GPU dependency).

TEST_CASE("triangle.vert.slang compiles with no descriptor resources",
          "[shader_system][shader_ports]") {
    CompileRequest request;
    request.source_path = shader_source("triangle.vert.slang");
    request.stage = ShaderStage::Vertex;
    request.intermediate_dir = scratch_dir("triangle_vert");

    const CompiledShader result = compile(request);
    CHECK_FALSE(result.spirv.empty());
    CHECK(result.reflection.parameters.empty());
}

TEST_CASE("triangle.frag.slang compiles with no descriptor resources",
          "[shader_system][shader_ports]") {
    CompileRequest request;
    request.source_path = shader_source("triangle.frag.slang");
    request.stage = ShaderStage::Fragment;
    request.intermediate_dir = scratch_dir("triangle_frag");

    const CompiledShader result = compile(request);
    CHECK_FALSE(result.spirv.empty());
    CHECK(result.reflection.parameters.empty());
}

TEST_CASE("textured_mesh.vert.slang compiles with the expected push constant layout",
          "[shader_system][shader_ports]") {
    CompileRequest request;
    request.source_path = shader_source("textured_mesh.vert.slang");
    request.stage = ShaderStage::Vertex;
    request.intermediate_dir = scratch_dir("textured_mesh_vert");

    const CompiledShader result = compile(request);
    CHECK_FALSE(result.spirv.empty());

    const ShaderParameter* pc = find_by_name(result.reflection, "pc");
    REQUIRE(pc != nullptr);
    CHECK(pc->kind == ResourceKind::PushConstant);
    CHECK(pc->push_constant_offset == 0);
    // mat4 (64) + bindless_texture_index (4) + material_index (4,
    // spec 0006) + 8 padding + camera_position (12, spec 0007 T002) +
    // 4 padding + camera_forward (12) + screen_width/height (8) +
    // near_plane/far_plane (8, spec 0008 T010) + 4 padding = 128 bytes
    // (the guaranteed Vulkan minimum) - matches sizeof(PushConstants)
    // in engine/rhi/vulkan/src/vulkan_pipeline.cpp and
    // samples/textured_mesh_demo/main.cpp. The vertex shader's own
    // struct only declares the fields it actually reads (a prefix of
    // the full 128-byte range), but slangc's reflection still reports
    // the full pipeline-layout-range size here.
    CHECK(pc->push_constant_size == 128);
}

TEST_CASE("textured_mesh.frag.slang compiles with the expected bindless texture array binding",
          "[shader_system][shader_ports]") {
    CompileRequest request;
    request.source_path = shader_source("textured_mesh.frag.slang");
    request.stage = ShaderStage::Fragment;
    request.intermediate_dir = scratch_dir("textured_mesh_frag");

    const CompiledShader result = compile(request);
    CHECK_FALSE(result.spirv.empty());

    const ShaderParameter* textures = find_by_name(result.reflection, "textures");
    REQUIRE(textures != nullptr);
    CHECK(textures->kind == ResourceKind::CombinedImageSampler);
    CHECK(textures->set == 0);
    CHECK(textures->binding == 0);

    const ShaderParameter* pc = find_by_name(result.reflection, "pc");
    REQUIRE(pc != nullptr);
    CHECK(pc->kind == ResourceKind::PushConstant);
    CHECK(pc->push_constant_size == 128);
}

TEST_CASE("textured_mesh.frag.slang's USE_ALPHA_TEST permutation compiles for both declared values",
          "[shader_system][shader_ports]") {
    // Regression/proof-of-mechanism coverage for T014: USE_ALPHA_TEST is
    // a synthetic permutation key (see shaders/textured_mesh.frag.slang.json)
    // added purely to prove the permutation build mechanism (T005/T009)
    // end-to-end against a real, shipped shader - not because this
    // shader actually needs alpha testing in the sample. Both declared
    // values must compile successfully and produce different SPIR-V
    // (proving the -D flag actually reaches slangc and changes codegen,
    // not just that both compiles happen to succeed).
    CompileRequest request_off;
    request_off.source_path = shader_source("textured_mesh.frag.slang");
    request_off.stage = ShaderStage::Fragment;
    request_off.defines = {{"USE_ALPHA_TEST", "0"}};
    request_off.intermediate_dir = scratch_dir("textured_mesh_frag_alpha_off");
    const CompiledShader off = compile(request_off);
    CHECK_FALSE(off.spirv.empty());

    CompileRequest request_on;
    request_on.source_path = shader_source("textured_mesh.frag.slang");
    request_on.stage = ShaderStage::Fragment;
    request_on.defines = {{"USE_ALPHA_TEST", "1"}};
    request_on.intermediate_dir = scratch_dir("textured_mesh_frag_alpha_on");
    const CompiledShader on = compile(request_on);
    CHECK_FALSE(on.spirv.empty());

    CHECK(off.spirv != on.spirv);
}
