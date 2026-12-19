#include <aurore/scene_renderer/scene_renderer.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

#include "test_scratch.hpp"

using namespace aurore;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::MessageMatches;
using shader_system::ShaderLibrary;

namespace {

void write(const std::filesystem::path& path, const std::string& text) {
    std::ofstream(path, std::ios::binary) << text;
}

std::filesystem::path manifest_dir(const char* name, const std::string& manifest) {
    const std::filesystem::path dir = test::process_scratch_root() / "shader_library" / name;
    std::filesystem::create_directories(dir);
    write(dir / "manifest.json", manifest);
    return dir;
}

constexpr const char* kManifest = R"({"version": 1, "shaders": [
  {"name": "a.frag", "defines": {"X": "0", "Y": "1"}, "stage": "fragment", "entry": "shade",
   "formats": {"spirv": {"code": "a.bin", "reflection": "a.json"}}},
  {"name": "b.comp", "defines": {}, "stage": "compute", "entry": "main",
   "formats": {"spirv": {"code": "gone.bin", "reflection": "gone.json"}}}]})";

} // namespace

TEST_CASE("ShaderLibrary resolves a name and its defines to the code of one format",
          "[shader_system]") {
    const std::filesystem::path dir = manifest_dir("resolve", kManifest);
    write(dir / "a.bin", "codecode");
    write(dir / "a.json", R"({"parameters": [{"name": "pc", "binding":
        {"kind": "pushConstantBuffer", "index": 0}}]})");
    ShaderLibrary shaders(dir, rhi::ShaderFormat::Spirv);

    const rhi::ShaderModuleDesc shader = shaders.load("a.frag", {{"X", "0"}, {"Y", "1"}});
    CHECK(shader.stage == rhi::ShaderStage::Fragment);
    CHECK(shader.code.format == rhi::ShaderFormat::Spirv);
    CHECK(shader.code.entry == "shade");
    CHECK(std::string(shader.code.bytes.begin(), shader.code.bytes.end()) == "codecode");
    // The order of the keys does not matter, and the file is read once.
    CHECK(shaders.load("a.frag", {{"Y", "1"}, {"X", "0"}}).code.bytes.data() ==
          shader.code.bytes.data());
    REQUIRE(shaders.reflection("a.frag", {{"X", "0"}, {"Y", "1"}}).parameters.size() == 1);

    const auto message = [](const char* text) { return MessageMatches(ContainsSubstring(text)); };
    CHECK_THROWS_MATCHES(shaders.load("a.frag"), std::runtime_error, message("has no a.frag"));
    CHECK_THROWS_MATCHES(shaders.load("a.frag", {{"X", "1"}, {"Y", "1"}}), std::runtime_error,
                         message("a.frag[X=1,Y=1]"));
    CHECK_THROWS_MATCHES(shaders.load("b.comp"), std::runtime_error, message("gone.bin"));
    ShaderLibrary metal(dir, rhi::ShaderFormat::MetalSource);
    CHECK_THROWS_MATCHES(metal.load("b.comp"), std::runtime_error,
                         message("b.comp was not built for metal"));
}

TEST_CASE("ShaderLibrary refuses a missing or malformed manifest", "[shader_system]") {
    const auto open = [](const std::filesystem::path& dir) {
        const ShaderLibrary shaders(dir, rhi::ShaderFormat::Spirv);
    };
    CHECK_THROWS_AS(open(test::process_scratch_root() / "no_such_directory"), std::runtime_error);
    CHECK_THROWS_AS(open(manifest_dir("syntax", "{")), std::runtime_error);
    CHECK_THROWS_AS(open(manifest_dir("version", R"({"version": 2, "shaders": []})")),
                    std::runtime_error);
    CHECK_THROWS_AS(open(manifest_dir("type", R"({"version": "1", "shaders": []})")),
                    std::runtime_error);
    const std::string entry =
        R"({"name": "a.vert", "defines": {}, "stage": "vertex", "entry": "main", "formats": {}})";
    CHECK_NOTHROW(open(manifest_dir("single", R"({"version": 1, "shaders": [)" + entry + "]}")));
    CHECK_THROWS_AS(open(manifest_dir("duplicate", R"({"version": 1, "shaders": [)" + entry + "," +
                                                       entry + "]}")),
                    std::runtime_error);
    CHECK_THROWS_AS(ShaderLibrary(manifest_dir("format", kManifest), rhi::ShaderFormat::Unknown),
                    std::invalid_argument);
}

TEST_CASE("the build's manifest lists every permutation of a scene shader",
          "[shader_system][scene_renderer]") {
    ShaderLibrary shaders(scene_renderer::default_shader_directory(), rhi::ShaderFormat::Spirv);
    for (const char* shadow : {"0", "1"}) {
        const rhi::ShaderModuleDesc terrain =
            shaders.load("terrain.vert", {{"SHADOW_DEPTH", shadow}});
        CHECK(rhi::shader_module_error(terrain, rhi::ShaderStage::Vertex,
                                       rhi::ShaderFormat::Spirv) == nullptr);
    }
    for (int mask = 0; mask < 16; ++mask) {
        const auto bit = [mask](int index) { return (mask >> index) % 2 == 0 ? "0" : "1"; };
        const rhi::ShaderModuleDesc lit =
            shaders.load("textured_mesh.frag", {{"DEBUG_HEATMAP", bit(0)},
                                                {"ENABLE_SHADOWS", bit(1)},
                                                {"ENTITY_ID_OUTPUT", bit(2)},
                                                {"USE_ALPHA_TEST", bit(3)}});
        CHECK(rhi::shader_module_error(lit, rhi::ShaderStage::Fragment, rhi::ShaderFormat::Spirv) ==
              nullptr);
    }
}
