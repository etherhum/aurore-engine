#include <aurore/shader_system/reflection.hpp>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <fstream>
#include <sstream>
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
