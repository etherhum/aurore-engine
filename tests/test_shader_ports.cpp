#include <aurore/lighting/light_data.hpp>
#include <aurore/shader_system/shader_compiler.hpp>
#include <aurore/shadows/cascade_data.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>
#include <vector>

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

namespace {

CompiledShader compile_with(const char* file_name, ShaderStage stage, const char* scratch,
                            std::vector<std::pair<std::string, std::string>> defines) {
    CompileRequest request;
    request.source_path = shader_source(file_name);
    request.stage = stage;
    request.defines = std::move(defines);
    request.intermediate_dir = scratch_dir(scratch);
    return compile(request);
}

} // namespace

TEST_CASE("scene renderer permutation keys default to the pre-existing shaders",
          "[shader_system][shader_ports][scene_renderer]") {
    // INSTANCED_TRANSFORM / ENTITY_ID_OUTPUT (0021:T001a) must not change any pre-existing
    // permutation: leaving them undefined compiles exactly like defining them as 0.
    const auto vert_default =
        compile_with("textured_mesh.vert.slang", ShaderStage::Vertex, "tm_vert_default", {});
    const auto vert_zero = compile_with("textured_mesh.vert.slang", ShaderStage::Vertex,
                                        "tm_vert_zero", {{"INSTANCED_TRANSFORM", "0"}});
    REQUIRE_FALSE(vert_default.spirv.empty());
    CHECK(vert_default.spirv == vert_zero.spirv);

    const auto frag_default =
        compile_with("textured_mesh.frag.slang", ShaderStage::Fragment, "tm_frag_default", {});
    const auto frag_zero =
        compile_with("textured_mesh.frag.slang", ShaderStage::Fragment, "tm_frag_zero",
                     {{"INSTANCED_TRANSFORM", "0"}, {"ENTITY_ID_OUTPUT", "0"}});
    REQUIRE_FALSE(frag_default.spirv.empty());
    CHECK(frag_default.spirv == frag_zero.spirv);

    const auto shadow_default =
        compile_with("shadow_depth.vert.slang", ShaderStage::Vertex, "sd_default", {});
    const auto shadow_zero = compile_with("shadow_depth.vert.slang", ShaderStage::Vertex, "sd_zero",
                                          {{"INSTANCED_TRANSFORM", "0"}});
    REQUIRE_FALSE(shadow_default.spirv.empty());
    CHECK(shadow_default.spirv == shadow_zero.spirv);
}

TEST_CASE("scene renderer permutations compile and keep the pipeline-layout contract",
          "[shader_system][shader_ports][scene_renderer]") {
    const auto vert_base =
        compile_with("textured_mesh.vert.slang", ShaderStage::Vertex, "tm_vert_default", {});
    const auto vert_inst = compile_with("textured_mesh.vert.slang", ShaderStage::Vertex,
                                        "tm_vert_inst", {{"INSTANCED_TRANSFORM", "1"}});
    REQUIRE_FALSE(vert_inst.spirv.empty());
    CHECK(vert_inst.spirv != vert_base.spirv);
    const ShaderParameter* vert_pc = find_by_name(vert_inst.reflection, "pc");
    REQUIRE(vert_pc != nullptr);
    CHECK(vert_pc->push_constant_size == 128); // the instance stream adds no push constants

    const auto frag_base =
        compile_with("textured_mesh.frag.slang", ShaderStage::Fragment, "tm_frag_default", {});
    const auto frag_inst = compile_with("textured_mesh.frag.slang", ShaderStage::Fragment,
                                        "tm_frag_inst", {{"INSTANCED_TRANSFORM", "1"}});
    const auto frag_id =
        compile_with("textured_mesh.frag.slang", ShaderStage::Fragment, "tm_frag_inst_id",
                     {{"INSTANCED_TRANSFORM", "1"}, {"ENTITY_ID_OUTPUT", "1"}});
    const auto frag_id_only = compile_with("textured_mesh.frag.slang", ShaderStage::Fragment,
                                           "tm_frag_id", {{"ENTITY_ID_OUTPUT", "1"}});
    for (const CompiledShader* shader : {&frag_inst, &frag_id, &frag_id_only}) {
        REQUIRE_FALSE(shader->spirv.empty());
        CHECK(shader->spirv != frag_base.spirv);
        const ShaderParameter* textures = find_by_name(shader->reflection, "textures");
        REQUIRE(textures != nullptr);
        CHECK(textures->set == 0);
        CHECK(textures->binding == 0);
        const ShaderParameter* pc = find_by_name(shader->reflection, "pc");
        REQUIRE(pc != nullptr);
        CHECK(pc->push_constant_size == 128);
    }
    CHECK(frag_id.spirv != frag_inst.spirv);
    CHECK(frag_id.spirv != frag_id_only.spirv);

    const auto shadow_base =
        compile_with("shadow_depth.vert.slang", ShaderStage::Vertex, "sd_default", {});
    const auto shadow_inst = compile_with("shadow_depth.vert.slang", ShaderStage::Vertex, "sd_inst",
                                          {{"INSTANCED_TRANSFORM", "1"}});
    REQUIRE_FALSE(shadow_inst.spirv.empty());
    CHECK(shadow_inst.spirv != shadow_base.spirv);
    const ShaderParameter* shadow_pc = find_by_name(shadow_inst.reflection, "pc");
    REQUIRE(shadow_pc != nullptr);
    CHECK(shadow_pc->push_constant_size == 64); // the light view-projection stays the only constant
}

namespace {

// The slangc reflection JSON that compile_with left in `scratch`.
nlohmann::json reflection_json_in(const char* scratch) {
    for (const auto& entry : std::filesystem::directory_iterator(scratch_dir(scratch))) {
        if (entry.path().extension() == ".json") {
            std::ifstream file(entry.path());
            return nlohmann::json::parse(file);
        }
    }
    return {};
}

// The byte offset slangc gave field `field` of the struct behind storage buffer `buffer`
// (-1 when absent).
long field_offset(const nlohmann::json& reflection, const std::string& buffer,
                  const std::string& field) {
    for (const auto& parameter : reflection.at("parameters")) {
        if (parameter.value("name", "") != buffer || !parameter.contains("type")) {
            continue;
        }
        for (const auto& f : parameter.at("type").at("resultType").at("fields")) {
            if (f.value("name", "") == field) {
                return f.at("binding").at("offset").get<long>();
            }
        }
    }
    return -1;
}

} // namespace

TEST_CASE("every shader that reads the light array lays LightData out like the C++ struct",
          "[shader_system][shader_ports][scene_renderer]") {
    // GPU element stride is the struct's last field end rounded up to its largest alignment, so
    // matching every field offset (the pad included: a float3 pad is aligned to 16 and moved to
    // 48, making the stride 64 instead of 48 and corrupting every light after the first) proves
    // lights[i] is read from the offset update_lights wrote it to.
    using aurore::lighting::LightData;
    const auto frag =
        compile_with("textured_mesh.frag.slang", ShaderStage::Fragment, "ld_frag", {});
    const auto culling =
        compile_with("light_culling.comp.slang", ShaderStage::Compute, "ld_comp", {});
    REQUIRE_FALSE(frag.spirv.empty());
    REQUIRE_FALSE(culling.spirv.empty());

    for (const char* scratch : {"ld_frag", "ld_comp"}) {
        CAPTURE(scratch);
        const nlohmann::json reflection = reflection_json_in(scratch);
        CHECK(field_offset(reflection, "lights", "position_or_direction") ==
              static_cast<long>(offsetof(LightData, position_or_direction)));
        CHECK(field_offset(reflection, "lights", "range") ==
              static_cast<long>(offsetof(LightData, range)));
        CHECK(field_offset(reflection, "lights", "color") ==
              static_cast<long>(offsetof(LightData, color)));
        CHECK(field_offset(reflection, "lights", "intensity") ==
              static_cast<long>(offsetof(LightData, intensity)));
        CHECK(field_offset(reflection, "lights", "type") ==
              static_cast<long>(offsetof(LightData, type)));
        CHECK(field_offset(reflection, "lights", "_pad2") ==
              static_cast<long>(offsetof(LightData, _pad) + 2 * sizeof(float)));
    }
}

TEST_CASE("the shadow-enabled fragment shader lays ShadowCascadeData out like the C++ struct",
          "[shader_system][shader_ports][scene_renderer]") {
    // Same stride argument as LightData: a float3 pad is aligned to 16 and moved to offset 80,
    // making the element stride 96 instead of 80, so every cascade after the first was read from
    // the wrong offset (found live by 0021:T005). The last pad scalar ends the struct.
    using aurore::shadows::ShadowCascadeData;
    const auto frag = compile_with("textured_mesh.frag.slang", ShaderStage::Fragment, "sc_frag",
                                   {{"ENABLE_SHADOWS", "1"}});
    REQUIRE_FALSE(frag.spirv.empty());
    const nlohmann::json reflection = reflection_json_in("sc_frag");
    CHECK(field_offset(reflection, "shadowCascades", "view_projection") ==
          static_cast<long>(offsetof(ShadowCascadeData, view_projection)));
    CHECK(field_offset(reflection, "shadowCascades", "far_split_depth") ==
          static_cast<long>(offsetof(ShadowCascadeData, far_split_depth)));
    CHECK(field_offset(reflection, "shadowCascades", "_pad2") ==
          static_cast<long>(offsetof(ShadowCascadeData, _pad) + 2 * sizeof(float)));
}
