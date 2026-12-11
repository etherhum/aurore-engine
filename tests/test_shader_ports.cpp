#include <aurore/lighting/atmosphere.hpp>
#include <aurore/lighting/environment.hpp>
#include <aurore/lighting/fog.hpp>
#include <aurore/lighting/light_data.hpp>
#include <aurore/materials/material_params.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
#include <aurore/scene_renderer/vegetation_logic.hpp>
#include <aurore/shader_system/shader_compiler.hpp>
#include <aurore/shadows/cascade_data.hpp>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "test_scratch.hpp"

using namespace aurore::shader_system;

namespace {

std::filesystem::path shader_source(const char* file_name) {
    return std::filesystem::path(AURORE_SHADERS_DIR) / file_name;
}

std::filesystem::path scratch_dir(const char* name) {
    const std::filesystem::path dir = aurore::test::process_scratch_root() / "shader_ports" / name;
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
    CHECK(field_offset(reflection, "shadowCascades", "texel_world_size") ==
          static_cast<long>(offsetof(ShadowCascadeData, texel_world_size)));
    CHECK(field_offset(reflection, "shadowCascades", "_pad2") ==
          static_cast<long>(offsetof(ShadowCascadeData, _pad) + sizeof(float)));
}

TEST_CASE("every fragment permutation lays MaterialParams out like the C++ struct",
          "[shader_system][shader_ports][materials]") {
    // The element stride is the last field's end rounded up to the largest alignment, so matching
    // every field offset (the second pad included: a float3 or a misplaced member moves the
    // stride and every material after the first is read from the wrong offset, the failure
    // LightData and ShadowCascadeData had) proves materials[i] is read where update_material
    // wrote it. A mutation of the Slang struct fails here.
    using aurore::materials::MaterialParams;
    struct Field {
        const char* name;
        std::size_t offset;
    };
    const std::vector<Field> fields = {
        {"albedo", offsetof(MaterialParams, albedo)},
        {"roughness", offsetof(MaterialParams, roughness)},
        {"metallic", offsetof(MaterialParams, metallic)},
        {"normal_scale", offsetof(MaterialParams, normal_scale)},
        {"occlusion_strength", offsetof(MaterialParams, occlusion_strength)},
        {"base_color_texture", offsetof(MaterialParams, base_color_texture)},
        {"normal_texture", offsetof(MaterialParams, normal_texture)},
        {"roughness_texture", offsetof(MaterialParams, roughness_texture)},
        {"metallic_texture", offsetof(MaterialParams, metallic_texture)},
        {"occlusion_texture", offsetof(MaterialParams, occlusion_texture)},
        {"flags", offsetof(MaterialParams, flags)},
        {"alpha_cutoff", offsetof(MaterialParams, alpha_cutoff)},
        {"translucency", offsetof(MaterialParams, translucency)},
    };
    // The lit stage with and without the instance stream and the alpha test, and the alpha-tested
    // shadow caster (0038:T001), all read the same record.
    struct Variant {
        const char* source;
        const char* scratch;
        std::vector<std::pair<std::string, std::string>> defines;
    };
    const std::vector<Variant> variants = {
        {"textured_mesh.frag.slang", "mp_frag_0", {{"INSTANCED_TRANSFORM", "0"}}},
        {"textured_mesh.frag.slang", "mp_frag_1", {{"INSTANCED_TRANSFORM", "1"}}},
        {"textured_mesh.frag.slang",
         "mp_frag_alpha",
         {{"INSTANCED_TRANSFORM", "1"}, {"USE_ALPHA_TEST", "1"}}},
        {"shadow_alpha.frag.slang", "mp_shadow_alpha", {}},
    };
    for (const Variant& variant : variants) {
        const auto frag =
            compile_with(variant.source, ShaderStage::Fragment, variant.scratch, variant.defines);
        REQUIRE_FALSE(frag.spirv.empty());
        const nlohmann::json reflection = reflection_json_in(variant.scratch);
        for (const Field& field : fields) {
            CAPTURE(variant.scratch, field.name);
            CHECK(field_offset(reflection, "materials", field.name) ==
                  static_cast<long>(field.offset));
        }
        // The last field ends the record, so the array stride is the struct size.
        const long record_end = field_offset(reflection, "materials", "translucency") +
                                static_cast<long>(sizeof(float));
        CHECK(record_end == static_cast<long>(sizeof(MaterialParams)));
    }
}

namespace {

// The sorted `Location` decorations of the module-scope variables of one storage class (Input = 1,
// Output = 3), read straight from the SPIR-V words: the stage interface the pipeline sees.
std::vector<std::uint32_t> interface_locations(const std::vector<std::uint32_t>& spirv,
                                               std::uint32_t storage_class) {
    constexpr std::uint32_t kOpVariable = 59;
    constexpr std::uint32_t kOpDecorate = 71;
    constexpr std::uint32_t kDecorationLocation = 30;
    std::set<std::uint32_t> variables;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> locations; // (target id, location)
    for (std::size_t at = 5; at < spirv.size();) {                  // 5-word header
        const std::uint32_t opcode = spirv[at] & 0xFFFFU;
        const std::size_t words = spirv[at] >> 16U;
        if (words == 0 || at + words > spirv.size()) {
            break;
        }
        if (opcode == kOpVariable && words >= 4 && spirv[at + 3] == storage_class) {
            variables.insert(spirv[at + 2]);
        } else if (opcode == kOpDecorate && words >= 4 && spirv[at + 2] == kDecorationLocation) {
            locations.emplace_back(spirv[at + 1], spirv[at + 3]);
        }
        at += words;
    }
    std::vector<std::uint32_t> result;
    for (const auto& [target, location] : locations) {
        if (variables.contains(target)) {
            result.push_back(location);
        }
    }
    std::ranges::sort(result);
    return result;
}

} // namespace

TEST_CASE("the instanced vertex shader reads the tangent at location 10 and passes it on",
          "[shader_system][shader_ports][scene_renderer][tangent]") {
    const auto vert_inst = compile_with("textured_mesh.vert.slang", ShaderStage::Vertex,
                                        "tg_vert_inst", {{"INSTANCED_TRANSFORM", "1"}});
    const auto frag_inst = compile_with("textured_mesh.frag.slang", ShaderStage::Fragment,
                                        "tg_frag_inst", {{"INSTANCED_TRANSFORM", "1"}});
    REQUIRE_FALSE(vert_inst.spirv.empty());
    REQUIRE_FALSE(frag_inst.spirv.empty());

    // Stream 1 (normal, uv, tangent) and the per-instance stream: locations 0-10.
    const std::vector<std::uint32_t> inputs = interface_locations(vert_inst.spirv, 1);
    CHECK(inputs == std::vector<std::uint32_t>{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10});

    // The vertex stage writes seven varyings (uv, world position, normal, colour, entity, flags
    // and the world tangent at the last location); the tangent shifts no other varying. Slang
    // keeps only the inputs a fragment permutation reads (the entity varying is unused here), and
    // every one it declares is written by the vertex stage at that location.
    const std::vector<std::uint32_t> vertex_outputs = interface_locations(vert_inst.spirv, 3);
    const std::vector<std::uint32_t> fragment_inputs = interface_locations(frag_inst.spirv, 1);
    CHECK(vertex_outputs == std::vector<std::uint32_t>{0, 1, 2, 3, 4, 5, 6});
    CHECK_FALSE(fragment_inputs.empty());
    for (const std::uint32_t location : fragment_inputs) {
        CHECK(std::ranges::find(vertex_outputs, location) != vertex_outputs.end());
    }
    // The fragment stage now consumes the world tangent (location 6, the last varying).
    CHECK(std::ranges::find(fragment_inputs, 6U) != fragment_inputs.end());
}

TEST_CASE("the world-space vertex permutation has no tangent",
          "[shader_system][shader_ports][tangent]") {
    const auto vert = compile_with("textured_mesh.vert.slang", ShaderStage::Vertex, "tg_vert_world",
                                   {{"INSTANCED_TRANSFORM", "0"}});
    const auto frag = compile_with("textured_mesh.frag.slang", ShaderStage::Fragment,
                                   "tg_frag_world", {{"INSTANCED_TRANSFORM", "0"}});
    REQUIRE_FALSE(vert.spirv.empty());
    CHECK(interface_locations(vert.spirv, 1) == std::vector<std::uint32_t>{0, 1, 2});
    const std::vector<std::uint32_t> outputs = interface_locations(vert.spirv, 3);
    CHECK(outputs.size() == 3);
    CHECK(outputs == interface_locations(frag.spirv, 1));
}

TEST_CASE("the alpha-tested shadow caster reads the UV stream and passes it to its fragment stage",
          "[shader_system][shader_ports][scene_renderer][foliage]") {
    // 0038:T001: stream 0 position (location 0), stream 1's UV (location 1) and the model columns
    // of the instance stream (3-6), as SceneRenderer's shadow_alpha pipeline declares them; one
    // varying (the UV) that the fragment stage reads at the same location.
    const auto vert = compile_with("shadow_alpha.vert.slang", ShaderStage::Vertex, "sa_vert", {});
    const auto frag = compile_with("shadow_alpha.frag.slang", ShaderStage::Fragment, "sa_frag", {});
    REQUIRE_FALSE(vert.spirv.empty());
    REQUIRE_FALSE(frag.spirv.empty());
    CHECK(interface_locations(vert.spirv, 1) == std::vector<std::uint32_t>{0, 1, 3, 4, 5, 6});
    CHECK(interface_locations(vert.spirv, 3) == std::vector<std::uint32_t>{0});
    CHECK(interface_locations(frag.spirv, 1) == std::vector<std::uint32_t>{0});
    // A depth-only caster writes no colour.
    CHECK(interface_locations(frag.spirv, 3).empty());
}

TEST_CASE("every environment build shader compiles and binds the compute job set",
          "[shader_system][shader_ports][environment]") {
    // The job's images live in set 1 (rhi::kComputeJobDescriptorSet), never set 0: the sampled
    // 2D-array slot 0, the sampled cube slot 1 and the storage image slot 2.
    struct Expected {
        const char* file;
        const char* scratch;
        const char* sampled; // nullptr = none
        std::uint32_t sampled_binding;
        std::uint32_t push_constant_size;
    };
    const Expected shaders[] = {
        {"environment_equirect_to_cube.comp.slang", "env_equirect", "equirect",
         aurore::rhi::kComputeJobSampledArrayBinding, 16},
        {"environment_cube_downsample.comp.slang", "env_downsample", "source",
         aurore::rhi::kComputeJobSampledArrayBinding, 16},
        {"environment_prefilter.comp.slang", "env_prefilter", "source",
         aurore::rhi::kComputeJobSampledCubeBinding, 32},
        {"environment_brdf_lookup.comp.slang", "env_brdf", nullptr, 0, 16},
    };
    for (const Expected& expected : shaders) {
        CAPTURE(expected.file);
        const auto compiled =
            compile_with(expected.file, ShaderStage::Compute, expected.scratch, {});
        REQUIRE_FALSE(compiled.spirv.empty());
        const ShaderParameter* storage = find_by_name(compiled.reflection, "destination");
        REQUIRE(storage != nullptr);
        CHECK(storage->set == aurore::rhi::kComputeJobDescriptorSet);
        CHECK(storage->binding == aurore::rhi::kComputeJobStorageBinding);
        if (expected.sampled != nullptr) {
            const ShaderParameter* sampled = find_by_name(compiled.reflection, expected.sampled);
            REQUIRE(sampled != nullptr);
            CHECK(sampled->set == aurore::rhi::kComputeJobDescriptorSet);
            CHECK(sampled->binding == expected.sampled_binding);
        }
        const ShaderParameter* pc = find_by_name(compiled.reflection, "pc");
        REQUIRE(pc != nullptr);
        CHECK(pc->push_constant_size == expected.push_constant_size);
    }
}

TEST_CASE("environment_params.slang lays EnvironmentParams out like the C++ struct",
          "[shader_system][shader_ports][environment]") {
    // A probe that includes the shipped header and reads the record as a storage buffer, like the
    // fragment shader does (0024:T003a). The element stride is the last field's end rounded up to
    // the largest alignment, so matching every offset (the last pad included) proves the record
    // update_environment writes is read where it was written; a mutation of either side fails.
    using aurore::lighting::EnvironmentParams;
    const std::filesystem::path probe = scratch_dir("env_params_probe") / "probe.comp.slang";
    {
        std::ofstream file(probe);
        file << "#include \"" << shader_source("environment_params.slang").generic_string()
             << "\"\n"
             << "StructuredBuffer<EnvironmentParams> environment;\n"
             << "RWStructuredBuffer<float4> output;\n"
             << "[shader(\"compute\")][numthreads(1, 1, 1)] void main() {\n"
             << "    output[0] = float4(evaluate_environment_diffuse_sh(environment[0], "
                "float3(0.0, 1.0, 0.0)), environment[0].intensity + environment[0].yaw_cos + "
                "environment[0].yaw_sin + environment[0].mip_count + "
                "environment[0].ev100_offset + "
                "float(environment[0].flags + environment[0]._pad1 + environment[0]._pad2));\n"
             << "}\n";
    }
    CompileRequest request;
    request.source_path = probe;
    request.stage = ShaderStage::Compute;
    request.intermediate_dir = scratch_dir("env_params_probe");
    REQUIRE_FALSE(compile(request).spirv.empty());
    const nlohmann::json reflection = reflection_json_in("env_params_probe");
    const std::pair<const char*, std::size_t> fields[] = {
        {"diffuse_sh", offsetof(EnvironmentParams, diffuse_sh)},
        {"intensity", offsetof(EnvironmentParams, intensity)},
        {"yaw_cos", offsetof(EnvironmentParams, yaw_cos)},
        {"yaw_sin", offsetof(EnvironmentParams, yaw_sin)},
        {"mip_count", offsetof(EnvironmentParams, mip_count)},
        {"flags", offsetof(EnvironmentParams, flags)},
        {"ev100_offset", offsetof(EnvironmentParams, ev100_offset)},
        {"_pad1", offsetof(EnvironmentParams, _pad)},
        {"_pad2", offsetof(EnvironmentParams, _pad) + sizeof(std::uint32_t)},
    };
    for (const auto& [name, offset] : fields) {
        CAPTURE(name);
        CHECK(field_offset(reflection, "environment", name) == static_cast<long>(offset));
    }
    CHECK(sizeof(EnvironmentParams) == 176);
}

TEST_CASE("atmosphere_params.slang lays AtmosphereParams out like the C++ struct",
          "[shader_system][shader_ports][atmosphere]") {
    // 0035:T001a: the seventh hand-kept layout (KI-0004). A probe reads every field of the record
    // as a storage buffer, like the lookup passes; matching every offset, the last pad included,
    // proves the record update_atmosphere writes is read where it was written.
    using aurore::lighting::AtmosphereParams;
    const std::filesystem::path probe = scratch_dir("atmo_params_probe") / "probe.comp.slang";
    {
        std::ofstream file(probe);
        file << "#include \"" << shader_source("atmosphere_params.slang").generic_string() << "\"\n"
             << "StructuredBuffer<AtmosphereParams> atmosphere;\n"
             << "RWStructuredBuffer<float4> output;\n"
             << "[shader(\"compute\")][numthreads(1, 1, 1)] void main() {\n"
             << "    const AtmosphereParams p = atmosphere[0];\n"
             << "    output[0] = float4(p.rayleigh_scattering + p.mie_scattering + p.mie_extinction"
                " + p.ozone_absorption + p.ground_albedo + p.sun_direction + p.sun_illuminance + "
                "p.camera_position, p.bottom_radius + p.top_radius + p.rayleigh_exp_scale + "
                "p.mie_exp_scale + p.mie_phase_g + p.ozone_center + p.ozone_half_width + "
                "p.sun_angular_radius + float(p.flags) + p._pad0 + p._pad1 + p._pad2);\n"
             << "}\n";
    }
    CompileRequest request;
    request.source_path = probe;
    request.stage = ShaderStage::Compute;
    request.intermediate_dir = scratch_dir("atmo_params_probe");
    REQUIRE_FALSE(compile(request).spirv.empty());
    const nlohmann::json reflection = reflection_json_in("atmo_params_probe");
    const std::pair<const char*, std::size_t> fields[] = {
        {"bottom_radius", offsetof(AtmosphereParams, bottom_radius)},
        {"top_radius", offsetof(AtmosphereParams, top_radius)},
        {"rayleigh_exp_scale", offsetof(AtmosphereParams, rayleigh_exp_scale)},
        {"mie_exp_scale", offsetof(AtmosphereParams, mie_exp_scale)},
        {"rayleigh_scattering", offsetof(AtmosphereParams, rayleigh_scattering)},
        {"mie_phase_g", offsetof(AtmosphereParams, mie_phase_g)},
        {"mie_scattering", offsetof(AtmosphereParams, mie_scattering)},
        {"ozone_center", offsetof(AtmosphereParams, ozone_center)},
        {"mie_extinction", offsetof(AtmosphereParams, mie_extinction)},
        {"ozone_half_width", offsetof(AtmosphereParams, ozone_half_width)},
        {"ozone_absorption", offsetof(AtmosphereParams, ozone_absorption)},
        {"sun_angular_radius", offsetof(AtmosphereParams, sun_angular_radius)},
        {"ground_albedo", offsetof(AtmosphereParams, ground_albedo)},
        {"flags", offsetof(AtmosphereParams, flags)},
        {"sun_direction", offsetof(AtmosphereParams, sun_direction)},
        {"_pad0", offsetof(AtmosphereParams, _pad0)},
        {"sun_illuminance", offsetof(AtmosphereParams, sun_illuminance)},
        {"_pad1", offsetof(AtmosphereParams, _pad1)},
        {"camera_position", offsetof(AtmosphereParams, camera_position)},
        {"_pad2", offsetof(AtmosphereParams, _pad2)},
    };
    for (const auto& [name, offset] : fields) {
        CAPTURE(name);
        CHECK(field_offset(reflection, "atmosphere", name) == static_cast<long>(offset));
    }
    CHECK(sizeof(AtmosphereParams) == aurore::rhi::kAtmosphereParamsSize);
}

TEST_CASE("fog_params.slang lays FogParams out like the C++ struct",
          "[shader_system][shader_ports][fog]") {
    // 0036:T001a (ADR-0034 section 6): the fog record follows the hand-kept layout rule. A probe
    // reads every field as a storage buffer, as the fog passes will; matching every offset, the
    // last field included, proves the record is read where it is written.
    using aurore::lighting::FogParams;
    const std::filesystem::path probe = scratch_dir("fog_params_probe") / "probe.comp.slang";
    {
        std::ofstream file(probe);
        file << "#include \"" << shader_source("fog_params.slang").generic_string() << "\"\n"
             << "StructuredBuffer<FogParams> fog;\n"
             << "RWStructuredBuffer<float4> output;\n"
             << "[shader(\"compute\")][numthreads(1, 1, 1)] void main() {\n"
             << "    const FogParams p = fog[0];\n"
             << "    output[0] = float4(p.albedo + p.wind, p.density + p.base_height + "
                "p.height_falloff + p.anisotropy + p.volumetric_distance + p.noise_strength + "
                "p.noise_scale + p.near_distance + float(p.slice_count) + float(p.flags));\n"
             << "}\n";
    }
    CompileRequest request;
    request.source_path = probe;
    request.stage = ShaderStage::Compute;
    request.intermediate_dir = scratch_dir("fog_params_probe");
    REQUIRE_FALSE(compile(request).spirv.empty());
    const nlohmann::json reflection = reflection_json_in("fog_params_probe");
    const std::pair<const char*, std::size_t> fields[] = {
        {"albedo", offsetof(FogParams, albedo)},
        {"density", offsetof(FogParams, density)},
        {"base_height", offsetof(FogParams, base_height)},
        {"height_falloff", offsetof(FogParams, height_falloff)},
        {"anisotropy", offsetof(FogParams, anisotropy)},
        {"volumetric_distance", offsetof(FogParams, volumetric_distance)},
        {"wind", offsetof(FogParams, wind)},
        {"noise_strength", offsetof(FogParams, noise_strength)},
        {"noise_scale", offsetof(FogParams, noise_scale)},
        {"near_distance", offsetof(FogParams, near_distance)},
        {"slice_count", offsetof(FogParams, slice_count)},
        {"flags", offsetof(FogParams, flags)},
    };
    for (const auto& [name, offset] : fields) {
        CAPTURE(name);
        CHECK(field_offset(reflection, "fog", name) == static_cast<long>(offset));
    }
    CHECK(sizeof(FogParams) == aurore::lighting::kFogParamsSize);
}

TEST_CASE("terrain_params.slang lays TerrainParams out like the C++ struct",
          "[shader_system][shader_ports][terrain]") {
    // 0037:T002a (ADR-0035 sections 2 and 6): the terrain layer record follows the hand-kept
    // layout rule. A probe reads every field as a storage buffer, as the terrain fragment stage
    // does; matching every offset, the last field included, proves the record is read where it is
    // written.
    using aurore::scene_renderer::TerrainParams;
    const std::filesystem::path probe = scratch_dir("terrain_params_probe") / "probe.comp.slang";
    {
        std::ofstream file(probe);
        file << "#include \"" << shader_source("terrain_params.slang").generic_string() << "\"\n"
             << "StructuredBuffer<TerrainParams> terrain;\n"
             << "RWStructuredBuffer<float4> output;\n"
             << "[shader(\"compute\")][numthreads(1, 1, 1)] void main() {\n"
             << "    const TerrainParams p = terrain[0];\n"
             << "    output[0] = float4(p.base_color_textures + p.normal_textures + "
                "p.roughness_textures + p.height_textures + p.triplanar) + p.tiling + "
                "p.blend_contrast + p.fallback_colors[0] + p.fallback_colors[3] + "
                "float4(float(p.weight_texture + p.sample_count + p.flags), p.macro_scale + "
                "p.macro_strength + p.far_tiling_scale, p.far_blend_start + p.far_blend_end + "
                "p.triplanar_begin, p.triplanar_full + p.height_blend_depth + p._pad0);\n"
             << "}\n";
    }
    CompileRequest request;
    request.source_path = probe;
    request.stage = ShaderStage::Compute;
    request.intermediate_dir = scratch_dir("terrain_params_probe");
    REQUIRE_FALSE(compile(request).spirv.empty());
    const nlohmann::json reflection = reflection_json_in("terrain_params_probe");
    const std::pair<const char*, std::size_t> fields[] = {
        {"base_color_textures", offsetof(TerrainParams, base_color_textures)},
        {"normal_textures", offsetof(TerrainParams, normal_textures)},
        {"roughness_textures", offsetof(TerrainParams, roughness_textures)},
        {"height_textures", offsetof(TerrainParams, height_textures)},
        {"tiling", offsetof(TerrainParams, tiling)},
        {"blend_contrast", offsetof(TerrainParams, blend_contrast)},
        {"triplanar", offsetof(TerrainParams, triplanar)},
        {"fallback_colors", offsetof(TerrainParams, fallback_colors)},
        {"weight_texture", offsetof(TerrainParams, weight_texture)},
        {"sample_count", offsetof(TerrainParams, sample_count)},
        {"flags", offsetof(TerrainParams, flags)},
        {"macro_scale", offsetof(TerrainParams, macro_scale)},
        {"macro_strength", offsetof(TerrainParams, macro_strength)},
        {"far_tiling_scale", offsetof(TerrainParams, far_tiling_scale)},
        {"far_blend_start", offsetof(TerrainParams, far_blend_start)},
        {"far_blend_end", offsetof(TerrainParams, far_blend_end)},
        {"triplanar_begin", offsetof(TerrainParams, triplanar_begin)},
        {"triplanar_full", offsetof(TerrainParams, triplanar_full)},
        {"height_blend_depth", offsetof(TerrainParams, height_blend_depth)},
        {"_pad0", offsetof(TerrainParams, _pad0)},
    };
    for (const auto& [name, offset] : fields) {
        CAPTURE(name);
        CHECK(field_offset(reflection, "terrain", name) == static_cast<long>(offset));
    }
    CHECK(sizeof(TerrainParams) == aurore::rhi::kTerrainParamsSize);
}

TEST_CASE("the terrain fragment stage reads its record at set 0 binding 17 and shares the lit "
          "bindings",
          "[shader_system][shader_ports][terrain]") {
    // 0037:T002a: the layered terrain stage includes lit_common.slang, so it reads the lights,
    // shadows and environment where the mesh stage does, and the layer record where the RHI
    // writes it.
    const auto frag = compile_with("terrain.frag.slang", ShaderStage::Fragment, "terrain_frag",
                                   {{"ENTITY_ID_OUTPUT", "1"}});
    REQUIRE_FALSE(frag.spirv.empty());
    const ShaderParameter* pc = find_by_name(frag.reflection, "pc");
    REQUIRE(pc != nullptr);
    CHECK(pc->push_constant_size == 128);
    const std::pair<const char*, std::uint32_t> bindings[] = {
        {"textures", aurore::rhi::kBindlessDescriptorBinding},
        {"lights", aurore::rhi::kLightBufferDescriptorBinding},
        {"clusterRanges", aurore::rhi::kClusterRangeBufferDescriptorBinding},
        {"lightIndexList", aurore::rhi::kLightIndexListBufferDescriptorBinding},
        {"shadowCascades", aurore::rhi::kShadowCascadeBufferDescriptorBinding},
        {"shadowMap", aurore::rhi::kShadowMapArrayDescriptorBinding},
        {"environmentParams", aurore::rhi::kEnvironmentParamsDescriptorBinding},
        {"terrain", aurore::rhi::kTerrainParamsDescriptorBinding},
    };
    for (const auto& [name, binding] : bindings) {
        CAPTURE(name);
        const ShaderParameter* parameter = find_by_name(frag.reflection, name);
        REQUIRE(parameter != nullptr);
        CHECK(parameter->set == 0);
        CHECK(parameter->binding == binding);
    }
}

TEST_CASE("vegetation_params.slang lays VegetationParams out like the C++ struct",
          "[shader_system][shader_ports][vegetation]") {
    // 0038:T003 (ADR-0037 sections 3 and 8): the vegetation record follows the hand-kept layout
    // rule; a probe reads every field as the culling pass does.
    using aurore::scene_renderer::VegetationParams;
    const std::filesystem::path probe = scratch_dir("vegetation_params_probe") / "probe.comp.slang";
    {
        std::ofstream file(probe);
        file << "#include \"" << shader_source("vegetation_params.slang").generic_string() << "\"\n"
             << "StructuredBuffer<VegetationParams> vegetation;\n"
             << "RWStructuredBuffer<float4> output;\n"
             << "[shader(\"compute\")][numthreads(1, 1, 1)] void main() {\n"
             << "    const VegetationParams p = vegetation[0];\n"
             << "    output[0] = p.view_projection[0].columns[0] + p.view_projection[4].columns[3] "
                "+ p.camera_position + float4(float(p.view_count + p.instance_count), "
                "float(p.draw_count + p.type_count + p.entity_index + p.entity_generation), "
                "float(p.slots_per_view + p.flags + p.types_offset + p.draws_offset), "
                "float(p.instances_offset + p.args_offset + p.output_offset + p.instance_flags) + "
                "p.wind_time + p.grass_shadow_margin) + p.wind + p.grass_density + p.grass_blade + "
                "p.grass_terrain + p.grass_view + float4(p.grass_grid) + "
                "float4(float(p.grass_sample_count + p.grass_heights_offset), "
                "float(p.grass_weights_offset + p.grass_output_offset), "
                "float(p.grass_args_offset + p.grass_capacity + p.grass_pusher_count), "
                "p.grass_max_density) + p.grass_pushers[7];\n"
             << "}\n";
    }
    CompileRequest request;
    request.source_path = probe;
    request.stage = ShaderStage::Compute;
    request.intermediate_dir = scratch_dir("vegetation_params_probe");
    REQUIRE_FALSE(compile(request).spirv.empty());
    const nlohmann::json reflection = reflection_json_in("vegetation_params_probe");
    const std::pair<const char*, std::size_t> fields[] = {
        {"view_projection", offsetof(VegetationParams, view_projection)},
        {"camera_position", offsetof(VegetationParams, camera_position)},
        {"view_count", offsetof(VegetationParams, view_count)},
        {"instance_count", offsetof(VegetationParams, instance_count)},
        {"draw_count", offsetof(VegetationParams, draw_count)},
        {"type_count", offsetof(VegetationParams, type_count)},
        {"entity_index", offsetof(VegetationParams, entity_index)},
        {"entity_generation", offsetof(VegetationParams, entity_generation)},
        {"slots_per_view", offsetof(VegetationParams, slots_per_view)},
        {"flags", offsetof(VegetationParams, flags)},
        {"types_offset", offsetof(VegetationParams, types_offset)},
        {"draws_offset", offsetof(VegetationParams, draws_offset)},
        {"instances_offset", offsetof(VegetationParams, instances_offset)},
        {"args_offset", offsetof(VegetationParams, args_offset)},
        {"output_offset", offsetof(VegetationParams, output_offset)},
        {"instance_flags", offsetof(VegetationParams, instance_flags)},
        {"wind_time", offsetof(VegetationParams, wind_time)},
        {"grass_shadow_margin", offsetof(VegetationParams, grass_shadow_margin)},
        {"wind", offsetof(VegetationParams, wind)},
        {"grass_density", offsetof(VegetationParams, grass_density)},
        {"grass_blade", offsetof(VegetationParams, grass_blade)},
        {"grass_terrain", offsetof(VegetationParams, grass_terrain)},
        {"grass_view", offsetof(VegetationParams, grass_view)},
        {"grass_grid", offsetof(VegetationParams, grass_grid)},
        {"grass_sample_count", offsetof(VegetationParams, grass_sample_count)},
        {"grass_heights_offset", offsetof(VegetationParams, grass_heights_offset)},
        {"grass_weights_offset", offsetof(VegetationParams, grass_weights_offset)},
        {"grass_output_offset", offsetof(VegetationParams, grass_output_offset)},
        {"grass_args_offset", offsetof(VegetationParams, grass_args_offset)},
        {"grass_capacity", offsetof(VegetationParams, grass_capacity)},
        {"grass_pusher_count", offsetof(VegetationParams, grass_pusher_count)},
        {"grass_max_density", offsetof(VegetationParams, grass_max_density)},
        {"grass_pushers", offsetof(VegetationParams, grass_pushers)},
    };
    for (const auto& [name, offset] : fields) {
        CAPTURE(name);
        CHECK(field_offset(reflection, "vegetation", name) == static_cast<long>(offset));
    }
    CHECK(sizeof(VegetationParams) == aurore::rhi::kVegetationParamsSize);
}

TEST_CASE("the vegetation culling pass reads its record at set 0 binding 18 and its buffer at the "
          "compute job's storage-buffer binding",
          "[shader_system][shader_ports][vegetation]") {
    const auto compiled =
        compile_with("vegetation_cull.comp.slang", ShaderStage::Compute, "vegetation_cull", {});
    REQUIRE_FALSE(compiled.spirv.empty());
    const ShaderParameter* record = find_by_name(compiled.reflection, "vegetation_params");
    REQUIRE(record != nullptr);
    CHECK(record->set == aurore::rhi::kVegetationParamsDescriptorSet);
    CHECK(record->binding == aurore::rhi::kVegetationParamsDescriptorBinding);
    const ShaderParameter* buffer = find_by_name(compiled.reflection, "vegetation");
    REQUIRE(buffer != nullptr);
    CHECK(buffer->set == aurore::rhi::kComputeJobDescriptorSet);
    CHECK(buffer->binding == aurore::rhi::kComputeJobStorageBufferBinding);
    const ShaderParameter* pc = find_by_name(compiled.reflection, "pc");
    REQUIRE(pc != nullptr);
    CHECK(pc->push_constant_size == 16);
}

TEST_CASE("the grass passes read the vegetation record at set 0 binding 18, the generation its "
          "buffer at the compute job's storage-buffer binding",
          "[shader_system][shader_ports][vegetation][grass]") {
    // 0038:T003b (ADR-0037 sections 1 and 8).
    const auto generate =
        compile_with("grass_generate.comp.slang", ShaderStage::Compute, "grass_generate", {});
    REQUIRE_FALSE(generate.spirv.empty());
    const ShaderParameter* record = find_by_name(generate.reflection, "vegetation_params");
    REQUIRE(record != nullptr);
    CHECK(record->set == aurore::rhi::kVegetationParamsDescriptorSet);
    CHECK(record->binding == aurore::rhi::kVegetationParamsDescriptorBinding);
    const ShaderParameter* buffer = find_by_name(generate.reflection, "grass");
    REQUIRE(buffer != nullptr);
    CHECK(buffer->set == aurore::rhi::kComputeJobDescriptorSet);
    CHECK(buffer->binding == aurore::rhi::kComputeJobStorageBufferBinding);
    const ShaderParameter* pc = find_by_name(generate.reflection, "pc");
    REQUIRE(pc != nullptr);
    CHECK(pc->push_constant_size == 16);

    // The blades' vertex stage: the strip (0) and the blade record (1-3), as SceneRenderer's grass
    // pipelines declare them; its outputs are the lit vertex stage's, which the fragment stage
    // reads.
    const auto blades = compile_with("grass.vert.slang", ShaderStage::Vertex, "grass_vert", {});
    REQUIRE_FALSE(blades.spirv.empty());
    const ShaderParameter* blade_record = find_by_name(blades.reflection, "vegetation_params");
    REQUIRE(blade_record != nullptr);
    CHECK(blade_record->binding == aurore::rhi::kVegetationParamsDescriptorBinding);
    CHECK(interface_locations(blades.spirv, 1) == std::vector<std::uint32_t>{0, 1, 2, 3});
    const auto lit = compile_with("textured_mesh.vert.slang", ShaderStage::Vertex, "grass_lit_vert",
                                  {{"INSTANCED_TRANSFORM", "1"}});
    REQUIRE_FALSE(lit.spirv.empty());
    CHECK(interface_locations(blades.spirv, 3) == interface_locations(lit.spirv, 3));

    // The blades' caster (0038:T005b): the same inputs and record, the casters' 64 B push
    // constants (the cascade's view-projection) and no other output than the position.
    const auto caster =
        compile_with("grass_shadow.vert.slang", ShaderStage::Vertex, "grass_shadow_vert", {});
    REQUIRE_FALSE(caster.spirv.empty());
    const ShaderParameter* caster_record = find_by_name(caster.reflection, "vegetation_params");
    REQUIRE(caster_record != nullptr);
    CHECK(caster_record->set == aurore::rhi::kVegetationParamsDescriptorSet);
    CHECK(caster_record->binding == aurore::rhi::kVegetationParamsDescriptorBinding);
    CHECK(interface_locations(caster.spirv, 1) == std::vector<std::uint32_t>{0, 1, 2, 3});
    CHECK(interface_locations(caster.spirv, 3).empty());
    const ShaderParameter* caster_pc = find_by_name(caster.reflection, "pc");
    REQUIRE(caster_pc != nullptr);
    CHECK(caster_pc->push_constant_size == 64);
}

TEST_CASE("the foliage vertex stages read the wind record at set 0 binding 18 and the foliage word",
          "[shader_system][shader_ports][vegetation]") {
    // 0038:T003a (ADR-0037 section 5): each reads the record and, besides its non-foliage stage's
    // inputs, the instance stream's location 9 (flags and the foliage word), as SceneRenderer's
    // FOLIAGE pipelines declare them.
    struct Expected {
        const char* file;
        const char* scratch;
        std::vector<std::uint32_t> inputs;
    };
    const Expected stages[] = {
        {"foliage_mesh.vert.slang", "foliage_mesh", {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10}},
        {"foliage_shadow.vert.slang", "foliage_shadow", {0, 3, 4, 5, 6, 9}},
        {"foliage_shadow_alpha.vert.slang", "foliage_shadow_alpha", {0, 1, 3, 4, 5, 6, 9}},
    };
    for (const Expected& stage : stages) {
        CAPTURE(stage.file);
        const auto compiled = compile_with(stage.file, ShaderStage::Vertex, stage.scratch, {});
        REQUIRE_FALSE(compiled.spirv.empty());
        const ShaderParameter* record = find_by_name(compiled.reflection, "vegetation_params");
        REQUIRE(record != nullptr);
        CHECK(record->set == aurore::rhi::kVegetationParamsDescriptorSet);
        CHECK(record->binding == aurore::rhi::kVegetationParamsDescriptorBinding);
        CHECK(find_by_name(compiled.reflection, "pc") != nullptr);
        CHECK(interface_locations(compiled.spirv, 1) == stage.inputs);
    }
}

TEST_CASE("the atmosphere lookup passes read the record at set 0 binding 14 and write the compute "
          "set",
          "[shader_system][shader_ports][atmosphere]") {
    struct Expected {
        const char* file;
        const char* scratch;
        bool samples_transmittance;
        std::uint32_t push_constant_size;
    };
    const Expected shaders[] = {
        {"atmosphere_transmittance.comp.slang", "atmo_transmittance", false, 16},
        {"atmosphere_multi_scattering.comp.slang", "atmo_multi_scattering", true, 32},
    };
    for (const Expected& expected : shaders) {
        CAPTURE(expected.file);
        const auto compiled =
            compile_with(expected.file, ShaderStage::Compute, expected.scratch, {});
        REQUIRE_FALSE(compiled.spirv.empty());
        const ShaderParameter* record = find_by_name(compiled.reflection, "atmosphere");
        REQUIRE(record != nullptr);
        CHECK(record->set == aurore::rhi::kAtmosphereParamsDescriptorSet);
        CHECK(record->binding == aurore::rhi::kAtmosphereParamsDescriptorBinding);
        const ShaderParameter* storage = find_by_name(compiled.reflection, "destination");
        REQUIRE(storage != nullptr);
        CHECK(storage->set == aurore::rhi::kComputeJobDescriptorSet);
        CHECK(storage->binding == aurore::rhi::kComputeJobStorageBinding);
        const ShaderParameter* sampled = find_by_name(compiled.reflection, "transmittance");
        CHECK((sampled != nullptr) == expected.samples_transmittance);
        if (sampled != nullptr) {
            CHECK(sampled->set == aurore::rhi::kComputeJobDescriptorSet);
            CHECK(sampled->binding == aurore::rhi::kComputeJobSampledArrayBinding);
        }
        const ShaderParameter* pc = find_by_name(compiled.reflection, "pc");
        REQUIRE(pc != nullptr);
        CHECK(pc->push_constant_size == expected.push_constant_size);
    }
}

TEST_CASE("the per-frame atmosphere passes read the device-global lookups and write the compute "
          "set",
          "[shader_system][shader_ports][atmosphere]") {
    // 0035:T002 and T002a: the sky-view and aerial-perspective passes sample the transmittance and
    // multiple-scattering lookups where Device::bind_atmosphere binds them (set 0, bindings 10 and
    // 11), not through the compute set, and write their output through the compute set: the sky
    // view through the storage slot, the volume through the storage-volume slot.
    struct Expected {
        const char* file;
        const char* scratch;
        std::uint32_t destination_binding;
        std::uint32_t push_constant_size;
    };
    const Expected passes[] = {
        {"atmosphere_sky_view.comp.slang", "atmo_sky_view", aurore::rhi::kComputeJobStorageBinding,
         32},
        {"atmosphere_aerial_perspective.comp.slang", "atmo_aerial_perspective",
         aurore::rhi::kComputeJobStorageVolumeBinding, 64},
    };
    for (const Expected& pass : passes) {
        CAPTURE(pass.file);
        const auto compiled = compile_with(pass.file, ShaderStage::Compute, pass.scratch, {});
        REQUIRE_FALSE(compiled.spirv.empty());
        const auto expect_binding = [&](const char* name, std::uint32_t set,
                                        std::uint32_t binding) {
            CAPTURE(name);
            const ShaderParameter* parameter = find_by_name(compiled.reflection, name);
            REQUIRE(parameter != nullptr);
            CHECK(parameter->set == set);
            CHECK(parameter->binding == binding);
        };
        expect_binding("atmosphere", aurore::rhi::kAtmosphereParamsDescriptorSet,
                       aurore::rhi::kAtmosphereParamsDescriptorBinding);
        expect_binding("atmosphereTransmittance",
                       aurore::rhi::kAtmosphereTransmittanceDescriptorSet,
                       aurore::rhi::kAtmosphereTransmittanceDescriptorBinding);
        expect_binding("atmosphereMultiScattering",
                       aurore::rhi::kAtmosphereMultiScatteringDescriptorSet,
                       aurore::rhi::kAtmosphereMultiScatteringDescriptorBinding);
        expect_binding("destination", aurore::rhi::kComputeJobDescriptorSet,
                       pass.destination_binding);
        const ShaderParameter* pc = find_by_name(compiled.reflection, "pc");
        REQUIRE(pc != nullptr);
        CHECK(pc->push_constant_size == pass.push_constant_size);
    }
}

TEST_CASE("the sky environment jobs read and write only the compute set",
          "[shader_system][shader_ports][atmosphere][environment]") {
    // 0035:T002b: a blocking job sees no set 0, so the sky cube reads the sky view at the job's
    // 2D-array slot and the diffuse projection reads the cube at the cube slot and writes the
    // coefficients through the storage-buffer slot.
    const auto check = [](const char* file, const char* scratch, const char* input,
                          std::uint32_t input_binding, const char* output,
                          std::uint32_t output_binding, std::uint32_t push_constant_size) {
        CAPTURE(file);
        const auto compiled = compile_with(file, ShaderStage::Compute, scratch, {});
        REQUIRE_FALSE(compiled.spirv.empty());
        for (const auto& [name, binding] :
             {std::pair{input, input_binding}, std::pair{output, output_binding}}) {
            CAPTURE(name);
            const ShaderParameter* parameter = find_by_name(compiled.reflection, name);
            REQUIRE(parameter != nullptr);
            CHECK(parameter->set == aurore::rhi::kComputeJobDescriptorSet);
            CHECK(parameter->binding == binding);
        }
        for (const ShaderParameter& parameter : compiled.reflection.parameters) {
            if (parameter.name != "pc") {
                CHECK(parameter.set == aurore::rhi::kComputeJobDescriptorSet);
            }
        }
        const ShaderParameter* pc = find_by_name(compiled.reflection, "pc");
        REQUIRE(pc != nullptr);
        CHECK(pc->push_constant_size == push_constant_size);
    };
    check("atmosphere_sky_cube.comp.slang", "atmo_sky_cube", "skyView",
          aurore::rhi::kComputeJobSampledArrayBinding, "destination",
          aurore::rhi::kComputeJobStorageBinding, 48);
    check("environment_diffuse_projection.comp.slang", "env_diffuse_projection", "source",
          aurore::rhi::kComputeJobSampledCubeBinding, "coefficients",
          aurore::rhi::kComputeJobStorageBufferBinding, 16);
}

TEST_CASE("every fragment permutation binds the environment at the RHI's set 0 slots and reads the "
          "record laid out like the C++ struct",
          "[shader_system][shader_ports][environment]") {
    using aurore::lighting::EnvironmentParams;
    struct Permutation {
        const char* scratch;
        std::vector<std::pair<std::string, std::string>> defines;
        bool aerial_perspective; // the heatmap returns before the aerial perspective
    };
    const Permutation permutations[] = {
        {"envfrag_default", {}, true},
        {"envfrag_instanced", {{"INSTANCED_TRANSFORM", "1"}, {"ENABLE_SHADOWS", "1"}}, true},
        {"envfrag_sample", {{"INSTANCED_TRANSFORM", "0"}, {"ENABLE_SHADOWS", "0"}}, true},
        {"envfrag_heatmap", {{"INSTANCED_TRANSFORM", "1"}, {"DEBUG_HEATMAP", "1"}}, false},
    };
    for (const Permutation& permutation : permutations) {
        CAPTURE(permutation.scratch);
        const auto frag = compile_with("textured_mesh.frag.slang", ShaderStage::Fragment,
                                       permutation.scratch, permutation.defines);
        REQUIRE_FALSE(frag.spirv.empty());
        const struct {
            const char* name;
            std::uint32_t binding;
        } expected[] = {
            {"environmentSpecular", aurore::rhi::kEnvironmentSpecularDescriptorBinding},
            {"environmentBrdf", aurore::rhi::kEnvironmentBrdfLookupDescriptorBinding},
            {"environmentParams", aurore::rhi::kEnvironmentParamsDescriptorBinding},
        };
        for (const auto& binding : expected) {
            CAPTURE(binding.name);
            const ShaderParameter* parameter = find_by_name(frag.reflection, binding.name);
            REQUIRE(parameter != nullptr);
            CHECK(parameter->set == 0);
            CHECK(parameter->binding == binding.binding);
        }
        // The aerial perspective (0035:T002a): the froxel volume and the atmosphere record.
        if (permutation.aerial_perspective) {
            const std::pair<const char*, std::uint32_t> aerial[] = {
                {"atmosphereAerialPerspective",
                 aurore::rhi::kAtmosphereAerialPerspectiveDescriptorBinding},
                {"atmosphere", aurore::rhi::kAtmosphereParamsDescriptorBinding},
            };
            for (const auto& [name, binding] : aerial) {
                CAPTURE(name);
                const ShaderParameter* parameter = find_by_name(frag.reflection, name);
                REQUIRE(parameter != nullptr);
                CHECK(parameter->set == 0);
                CHECK(parameter->binding == binding);
            }
        }
        const nlohmann::json reflection = reflection_json_in(permutation.scratch);
        CHECK(field_offset(reflection, "environmentParams", "diffuse_sh") ==
              static_cast<long>(offsetof(EnvironmentParams, diffuse_sh)));
        CHECK(field_offset(reflection, "environmentParams", "intensity") ==
              static_cast<long>(offsetof(EnvironmentParams, intensity)));
        CHECK(field_offset(reflection, "environmentParams", "yaw_cos") ==
              static_cast<long>(offsetof(EnvironmentParams, yaw_cos)));
        CHECK(field_offset(reflection, "environmentParams", "yaw_sin") ==
              static_cast<long>(offsetof(EnvironmentParams, yaw_sin)));
        CHECK(field_offset(reflection, "environmentParams", "mip_count") ==
              static_cast<long>(offsetof(EnvironmentParams, mip_count)));
        CHECK(field_offset(reflection, "environmentParams", "flags") ==
              static_cast<long>(offsetof(EnvironmentParams, flags)));
        CHECK(field_offset(reflection, "environmentParams", "ev100_offset") ==
              static_cast<long>(offsetof(EnvironmentParams, ev100_offset)));
        CHECK(field_offset(reflection, "environmentParams", "_pad2") ==
              static_cast<long>(offsetof(EnvironmentParams, _pad) + sizeof(std::uint32_t)));
    }
}

TEST_CASE("the environment background shaders compile with the lit set-0 bindings and a 48 byte "
          "ray basis",
          "[shader_system][shader_ports][environment]") {
    using aurore::lighting::EnvironmentParams;
    const auto vert =
        compile_with("environment_background.vert.slang", ShaderStage::Vertex, "envbg_vert", {});
    REQUIRE_FALSE(vert.spirv.empty());
    CHECK(vert.reflection.parameters.empty()); // no resources: the positions come from the index
    const auto plain = compile_with("environment_background.frag.slang", ShaderStage::Fragment,
                                    "envbg_frag0", {{"ENTITY_ID_OUTPUT", "0"}});
    const auto with_id = compile_with("environment_background.frag.slang", ShaderStage::Fragment,
                                      "envbg_frag1", {{"ENTITY_ID_OUTPUT", "1"}});
    REQUIRE_FALSE(plain.spirv.empty());
    REQUIRE_FALSE(with_id.spirv.empty());
    CHECK(plain.spirv != with_id.spirv);
    for (const auto* frag : {&plain, &with_id}) {
        const ShaderParameter* specular = find_by_name(frag->reflection, "environmentSpecular");
        REQUIRE(specular != nullptr);
        CHECK(specular->set == aurore::rhi::kEnvironmentSpecularDescriptorSet);
        CHECK(specular->binding == aurore::rhi::kEnvironmentSpecularDescriptorBinding);
        const ShaderParameter* params = find_by_name(frag->reflection, "environmentParams");
        REQUIRE(params != nullptr);
        CHECK(params->set == aurore::rhi::kEnvironmentParamsDescriptorSet);
        CHECK(params->binding == aurore::rhi::kEnvironmentParamsDescriptorBinding);
        const ShaderParameter* pc = find_by_name(frag->reflection, "pc");
        REQUIRE(pc != nullptr);
        CHECK(pc->push_constant_size == 48);
        // The sky (0035:T002): the record, the transmittance and the sky-view lookups.
        const std::pair<const char*, std::uint32_t> sky_bindings[] = {
            {"atmosphere", aurore::rhi::kAtmosphereParamsDescriptorBinding},
            {"atmosphereTransmittance", aurore::rhi::kAtmosphereTransmittanceDescriptorBinding},
            {"atmosphereSkyView", aurore::rhi::kAtmosphereSkyViewDescriptorBinding},
        };
        for (const auto& [name, binding] : sky_bindings) {
            CAPTURE(name);
            const ShaderParameter* parameter = find_by_name(frag->reflection, name);
            REQUIRE(parameter != nullptr);
            CHECK(parameter->set == 0);
            CHECK(parameter->binding == binding);
        }
    }
    const nlohmann::json reflection = reflection_json_in("envbg_frag1");
    CHECK(field_offset(reflection, "environmentParams", "yaw_cos") ==
          static_cast<long>(offsetof(EnvironmentParams, yaw_cos)));
    CHECK(field_offset(reflection, "environmentParams", "intensity") ==
          static_cast<long>(offsetof(EnvironmentParams, intensity)));
    // The exposure (ADR-0033 section 5, 0035:T001b) is read where the scene renderer writes it.
    CHECK(field_offset(reflection, "environmentParams", "ev100_offset") ==
          static_cast<long>(offsetof(EnvironmentParams, ev100_offset)));
}
