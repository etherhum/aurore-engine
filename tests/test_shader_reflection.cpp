#include <aurore/shader_system/reflection.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

using namespace aurore::shader_system;

namespace {

// Fixtures are frozen, real slangc -reflection-json output (see
// .specify/specs/0005-shader-system/tasks.md T004 and
// engine/shader_system/tests/fixtures/) - not regenerated per test run,
// so these tests are slangc-independent (run in CI without a Vulkan SDK).
std::string read_fixture(const char* file_name) {
    const std::string path = std::string(AURORE_SHADER_SYSTEM_FIXTURES_DIR) + "/" + file_name;
    std::ifstream stream(path);
    REQUIRE(stream.is_open());
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    return buffer.str();
}

const ShaderParameter* find_by_name(const ReflectionData& data, const std::string& name) {
    const auto it = std::ranges::find_if(data.parameters,
                                         [&](const ShaderParameter& p) { return p.name == name; });
    return it == data.parameters.end() ? nullptr : &*it;
}

} // namespace

TEST_CASE("parse_reflection_json extracts a combined image/sampler and a uniform buffer",
          "[shader_system][reflection]") {
    const ReflectionData data =
        parse_reflection_json(read_fixture("combined_sampler_and_cbuffer.json"));

    const ShaderParameter* camera = find_by_name(data, "camera");
    REQUIRE(camera != nullptr);
    CHECK(camera->kind == ResourceKind::UniformBuffer);
    CHECK(camera->set == 0);
    CHECK(camera->binding == 0);

    const ShaderParameter* tex = find_by_name(data, "tex");
    REQUIRE(tex != nullptr);
    CHECK(tex->kind == ResourceKind::CombinedImageSampler);
    CHECK(tex->set == 0);
    CHECK(tex->binding == 1);

    // "tint" is Slang's ordinary/legacy per-entry-point uniform (no
    // constant buffer, no push constant) - deliberately not tracked, per
    // reflection.hpp's documented scope.
    CHECK(find_by_name(data, "tint") == nullptr);

    CHECK(data.parameters.size() == 2);
}

TEST_CASE("parse_reflection_json extracts a non-zero descriptor set/space",
          "[shader_system][reflection]") {
    const ReflectionData data =
        parse_reflection_json(read_fixture("texture_array_binding_space1.json"));

    REQUIRE(data.parameters.size() == 1);
    const ShaderParameter& tex2 = data.parameters.front();
    CHECK(tex2.name == "tex2");
    CHECK(tex2.kind == ResourceKind::CombinedImageSampler);
    CHECK(tex2.set == 1);
    CHECK(tex2.binding == 2);
}

TEST_CASE("parse_reflection_json extracts a push constant block with offset/size",
          "[shader_system][reflection]") {
    const ReflectionData data = parse_reflection_json(read_fixture("push_constant.json"));

    REQUIRE(data.parameters.size() == 1);
    const ShaderParameter& pc = data.parameters.front();
    CHECK(pc.name == "pc");
    CHECK(pc.kind == ResourceKind::PushConstant);
    CHECK(pc.push_constant_offset == 0);
    CHECK(pc.push_constant_size == 64); // one float4x4
}

TEST_CASE("parse_reflection_json throws on malformed JSON", "[shader_system][reflection]") {
    CHECK_THROWS_AS(parse_reflection_json("{ not valid json"), std::runtime_error);
}

TEST_CASE("parse_reflection_json returns empty data for a shader with no resources",
          "[shader_system][reflection]") {
    const ReflectionData data = parse_reflection_json(R"({"parameters": [], "entryPoints": []})");
    CHECK(data.parameters.empty());
}

TEST_CASE("parse_reflection_json unwraps an unbounded/bindless combined image/sampler array",
          "[shader_system][reflection]") {
    // Regression fixture for a bug found while porting textured_mesh's
    // shaders to Slang (T010): an unbounded resource array (Aurore's M3
    // bindless texture array, `Sampler2D textures[]`) reflects as
    // type.kind == "array" wrapping the actual resource type, not as
    // type.kind == "resource" directly.
    const ReflectionData data = parse_reflection_json(read_fixture("bindless_texture_array.json"));

    const ShaderParameter* textures = find_by_name(data, "textures");
    REQUIRE(textures != nullptr);
    CHECK(textures->kind == ResourceKind::CombinedImageSampler);
    CHECK(textures->set == 0);
    CHECK(textures->binding == 0);

    const ShaderParameter* pc = find_by_name(data, "pc");
    REQUIRE(pc != nullptr);
    CHECK(pc->kind == ResourceKind::PushConstant);
}

namespace {

// A reflection with one parameter block "pass" at set 2 holding `fields`, as slangc writes it.
std::string block_json(const std::string& fields) {
    return R"({"parameters": [{"name": "pass",
        "binding": {"kind": "subElementRegisterSpace", "index": 2},
        "type": {"kind": "parameterBlock", "elementType": {"kind": "struct", "fields": [)" +
           fields + "]}}}]}";
}

std::string field_json(const std::string& name, int binding, const std::string& type) {
    return R"({"name": ")" + name + R"(", "type": )" + type +
           R"(, "binding": {"kind": "descriptorTableSlot", "index": )" + std::to_string(binding) +
           "}}";
}

constexpr const char* kSampler = R"({"kind": "samplerState"})";
constexpr const char* kTexture = R"({"kind": "resource", "baseShape": "texture2D"})";
constexpr const char* kTable =
    R"({"kind": "array", "elementCount": 0,
        "elementType": {"kind": "resource", "baseShape": "texture2D"}})";

} // namespace

TEST_CASE("parse_reflection_json reads a parameter block into a bind group layout",
          "[shader_system][reflection]") {
    using aurore::rhi::BindingKind;
    using aurore::rhi::TextureShape;
    const std::string fields =
        field_json("flat", 0, kTexture) + "," +
        field_json("layers", 1,
                   R"({"kind": "resource", "baseShape": "texture2D", "array": true,
                       "access": "readWrite"})") +
        "," + field_json("cube", 2, R"({"kind": "resource", "baseShape": "textureCube"})") + "," +
        field_json("volume", 3,
                   R"({"kind": "resource", "baseShape": "texture3D", "access": "readWrite"})") +
        "," + field_json("read", 4, R"({"kind": "resource", "baseShape": "structuredBuffer"})") +
        "," +
        field_json("write", 5,
                   R"({"kind": "resource", "baseShape": "byteAddressBuffer",
                       "access": "readWrite"})") +
        "," + field_json("clamp", 6, kSampler);
    const ReflectionData data = parse_reflection_json(block_json(fields));
    CHECK(data.parameters.empty());
    CHECK_FALSE(data.bindings.bindless_set.has_value());
    REQUIRE(data.bindings.groups.size() == 1);
    const aurore::rhi::BindGroupLayout expected{
        .name = "pass",
        .set = 2,
        .entries = {{"flat", 0, BindingKind::SampledTexture, TextureShape::Texture2D},
                    {"layers", 1, BindingKind::StorageTexture, TextureShape::Texture2DArray},
                    {"cube", 2, BindingKind::SampledTexture, TextureShape::TextureCube},
                    {"volume", 3, BindingKind::StorageTexture, TextureShape::Texture3D},
                    {"read", 4, BindingKind::ReadOnlyBuffer},
                    {"write", 5, BindingKind::StorageBuffer},
                    {"clamp", 6, BindingKind::Sampler}}};
    CHECK(data.bindings.groups.front() == expected);
}

TEST_CASE("parse_reflection_json recognises the bindless table by its exact layout",
          "[shader_system][reflection]") {
    const ReflectionData data = parse_reflection_json(
        block_json(field_json("repeat", 0, kSampler) + "," + field_json("textures", 1, kTable)));
    CHECK(data.bindings.bindless_set == 2U);
    CHECK(data.bindings.groups.empty());

    // Any other block with an unbounded array is refused: the RHI would bind its own layout.
    for (const std::string& fields :
         {field_json("textures", 0, kTable),
          field_json("textures", 0, kTable) + "," + field_json("repeat", 1, kSampler),
          field_json("repeat", 0, kSampler) + "," + field_json("textures", 2, kTable),
          field_json("repeat", 0, kSampler) + "," + field_json("textures", 1, kTable) + "," +
              field_json("extra", 2, kTexture)}) {
        CAPTURE(fields);
        CHECK_THROWS_AS(parse_reflection_json(block_json(fields)), std::runtime_error);
    }
}

TEST_CASE("parse_reflection_json gives a block the same slots on Metal",
          "[shader_system][reflection]") {
    // As slangc 2026.13.1 writes them for -target metal: argument buffers of 8-byte handles.
    const ReflectionData data = parse_reflection_json(R"({"parameters": [
        {"name": "pass", "binding": {"kind": "constantBuffer", "index": 6},
         "type": {"kind": "parameterBlock", "elementType": {"kind": "struct", "fields": [
            {"name": "history", "type": {"kind": "resource", "baseShape": "texture3D"},
             "binding": {"kind": "uniform", "offset": 0, "size": 8}},
            {"name": "clamp", "type": {"kind": "samplerState"},
             "binding": {"kind": "uniform", "offset": 8, "size": 8}}]}}},
        {"name": "bindless", "bindings": [{"kind": "constantBuffer", "index": 1},
                                          {"kind": "subElementRegisterSpace", "index": 1}],
         "type": {"kind": "parameterBlock", "elementType": {"kind": "struct", "fields": [
            {"name": "repeat", "type": {"kind": "samplerState"},
             "binding": {"kind": "uniform", "offset": 0, "size": 8}},
            {"name": "textures",
             "type": {"kind": "array", "elementCount": 0,
                      "elementType": {"kind": "resource", "baseShape": "texture2D"}},
             "binding": {"kind": "uniform", "offset": 8, "size": 16}}]}}}]})");
    CHECK(data.bindings.bindless_set == 1U);
    REQUIRE(data.bindings.groups.size() == 1);
    const aurore::rhi::BindGroupLayout expected{
        .name = "pass",
        .set = 6,
        .entries = {{"history", 0, aurore::rhi::BindingKind::SampledTexture,
                     aurore::rhi::TextureShape::Texture3D},
                    {"clamp", 1, aurore::rhi::BindingKind::Sampler}}};
    CHECK(data.bindings.groups.front() == expected);
}

TEST_CASE("parse_reflection_json reads the push constants' slot and the thread-group size",
          "[shader_system][reflection]") {
    const auto push_constants = [](const std::string& binding) {
        return R"({"name": "pc", "binding": {"kind": ")" + binding + R"(", "index": 2},
            "type": {"kind": "constantBuffer", "elementVarLayout":
                {"binding": {"kind": "uniform", "offset": 0, "size": 96}}}})";
    };
    const auto shader = [](const std::string& parameters) {
        return R"({"parameters": [)" + parameters +
               R"(], "entryPoints": [{"name": "main", "threadGroupSize": [8, 4, 1]}]})";
    };
    const ReflectionData metal = parse_reflection_json(shader(push_constants("constantBuffer")));
    CHECK(metal.bindings.push_constant_slot == 2U);
    CHECK(metal.bindings.thread_group_size == std::array<std::uint32_t, 3>{8, 4, 1});
    const ShaderParameter* pc = find_by_name(metal, "pc");
    REQUIRE(pc != nullptr);
    CHECK(pc->kind == ResourceKind::PushConstant);
    CHECK(pc->push_constant_size == 96);

    // The index of SPIR-V is not a slot.
    const ReflectionData spirv =
        parse_reflection_json(shader(push_constants("pushConstantBuffer")));
    CHECK_FALSE(spirv.bindings.push_constant_slot.has_value());
    CHECK(spirv.bindings.thread_group_size == metal.bindings.thread_group_size);

    // Metal cannot tell a second constant buffer from the push constants.
    CHECK_THROWS_WITH(parse_reflection_json(shader(push_constants("constantBuffer") + "," +
                                                   push_constants("constantBuffer"))),
                      Catch::Matchers::ContainsSubstring("'pc'"));
    CHECK(parse_reflection_json(block_json(field_json("clamp", 0, kSampler)))
              .bindings.thread_group_size == std::array<std::uint32_t, 3>{});
}

TEST_CASE("parse_reflection_json refuses a block field the RHI cannot bind and names it",
          "[shader_system][reflection]") {
    const std::string refused[] = {
        // Ordinary data would need a constant buffer of its own.
        R"({"name": "odd", "type": {"kind": "scalar", "scalarType": "float32"},
            "binding": {"kind": "uniform", "offset": 0, "size": 4}})",
        field_json("odd", 0, R"({"kind": "resource", "baseShape": "texture2D", "combined": true})"),
        field_json("odd", 0,
                   R"({"kind": "resource", "baseShape": "textureCube", "access": "readWrite"})"),
        field_json("odd", 0, R"({"kind": "resource", "baseShape": "texture1D"})"),
        field_json("odd", 0,
                   R"({"kind": "array", "elementCount": 4,
                       "elementType": {"kind": "resource", "baseShape": "texture2D"}})"),
        field_json("odd", 0, R"({"kind": "parameterBlock"})"),
    };
    for (const std::string& field : refused) {
        CAPTURE(field);
        CHECK_THROWS_WITH(parse_reflection_json(block_json(field)),
                          Catch::Matchers::ContainsSubstring("'pass.odd'"));
    }
}
