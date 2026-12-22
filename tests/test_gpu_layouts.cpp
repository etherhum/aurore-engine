#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <nlohmann/json.hpp>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "../tools/gpu_layout_gen/layout_gen.hpp"

namespace {

using aurore::gpu_layout_gen::emit_header;
using aurore::gpu_layout_gen::LayoutModule;
using aurore::gpu_layout_gen::parse_module;
using aurore::gpu_layout_gen::write_probe;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::MessageMatches;
using nlohmann::json;

[[nodiscard]] json scalar(const char* type) {
    return {{"kind", "scalar"}, {"scalarType", type}};
}

[[nodiscard]] json vector_of(const char* type, int count) {
    return {{"kind", "vector"}, {"elementCount", count}, {"elementType", scalar(type)}};
}

[[nodiscard]] json field(const char* name, json type, int offset, int size) {
    return {{"name", name},
            {"type", std::move(type)},
            {"binding", {{"kind", "uniform"}, {"offset", offset}, {"size", size}}}};
}

// The reflection slangc gives the probe's `layout_<name>` buffer.
[[nodiscard]] json layout_parameter(const std::string& name, const json& fields, int stride) {
    const json record = {{"kind", "struct"}, {"name", name}, {"fields", fields}};
    const json records = {
        {"kind", "array"}, {"elementCount", 2}, {"elementType", record}, {"uniformStride", stride}};
    return {{"name", "layout_" + name},
            {"type", {{"resultType", {{"fields", json::array({json{{"type", records}}})}}}}}};
}

[[nodiscard]] json reflection_of(const json& parameters) {
    return {{"parameters", parameters}};
}

[[nodiscard]] json read_json(const std::filesystem::path& path) {
    std::ifstream file(path);
    REQUIRE(file);
    return json::parse(file);
}

// Calls `visit(name, fields)` for every struct type in a reflection document.
template <typename Visit> void visit_structs(const json& node, const Visit& visit) {
    if (node.is_object() && node.value("kind", json()) == "struct" && node.contains("fields")) {
        visit(node.at("name").get<std::string>(), node.at("fields"));
    }
    if (node.is_structured()) {
        for (const json& child : node) {
            visit_structs(child, visit);
        }
    }
}

// Field name to (offset, size).
using Fields = std::map<std::string, std::pair<std::size_t, std::size_t>>;

[[nodiscard]] Fields fields_of(const json& fields) {
    Fields result;
    for (const json& f : fields) {
        const json& binding = f.at("binding");
        result.emplace(f.at("name").get<std::string>(),
                       std::pair{binding.at("offset").get<std::size_t>(),
                                 binding.at("size").get<std::size_t>()});
    }
    return result;
}

// Field name to offset. The sizes differ in Metal for a float3 (16 bytes) that a scalar follows.
[[nodiscard]] std::map<std::string, std::size_t> offsets_of(const Fields& fields) {
    std::map<std::string, std::size_t> result;
    for (const auto& [name, place] : fields) {
        result.emplace(name, place.first);
    }
    return result;
}

} // namespace

TEST_CASE("a layout module holds only imports, structs and uint constants", "[gpu_layouts]") {
    const LayoutModule module = parse_module("m", R"(
// struct Commented { uint a; };
import other; /* static const uint kCommented = 1; */
static const uint kCount = 4;
struct First { uint a; float4 b[kCount]; };
struct Second { First nested; };
)");
    CHECK(module.name == "m");
    CHECK(module.constants == std::vector<std::string>{"kCount"});
    CHECK(module.structs == std::vector<std::string>{"First", "Second"});

    // Nothing is skipped in silence: a declaration the generator cannot export is an error.
    for (const char* source : {"static const float kScale = 1.0;", "uint helper() { return 1; };",
                               "[[vk::binding(0, 0)]] StructuredBuffer<uint> b;",
                               "#define COUNT 4\nstruct A { uint a; };"}) {
        CAPTURE(source);
        CHECK_THROWS_MATCHES(parse_module("m", source), std::runtime_error,
                             MessageMatches(ContainsSubstring("only imports")));
    }
    CHECK_THROWS_MATCHES(parse_module("m", "struct A { uint a; }"), std::runtime_error,
                         MessageMatches(ContainsSubstring("unterminated")));
    CHECK_THROWS_MATCHES(parse_module("m", "import other;"), std::runtime_error,
                         MessageMatches(ContainsSubstring("declares nothing")));
}

TEST_CASE("the layout probe names every declaration", "[gpu_layouts]") {
    const std::string probe =
        write_probe({.name = "m", .constants = {"kCount"}, .structs = {"Record"}});
    CHECK_THAT(probe, ContainsSubstring("import layouts.m;"));
    CHECK_THAT(probe, ContainsSubstring("StructuredBuffer<Constant_kCount> constant_kCount;"));
    CHECK_THAT(probe, ContainsSubstring("StructuredBuffer<Layout_Record> layout_Record;"));
}

TEST_CASE("the generated struct reproduces the shader's offsets, gaps and stride",
          "[gpu_layouts]") {
    json albedo = field("albedo", vector_of("float32", 3), 16, 12);
    albedo["userAttribs"] = {{{"name", "CppDefault"}, {"arguments", {"1.0F, 1.0F, 1.0F"}}}};
    json scale = field("scale", scalar("float32"), 28, 4);
    scale["userAttribs"] = {{{"name", "CppDefault"}, {"arguments", {"0.5F"}}}};
    // `index` ends at 4, the float3 after it starts at 16, and the record ends at 36 of 48.
    const json fields = {field("index", scalar("uint32"), 0, 4), albedo, scale,
                         field("cell", scalar("int32"), 32, 4)};
    const json constant = {
        {"name", "constant_kNone"},
        {"type",
         {{"resultType",
           {{"userAttribs", {{{"name", "ConstantValue"}, {"arguments", {65535, 65534}}}}}}}}}};

    const std::string header =
        emit_header({.name = "m", .constants = {"kNone"}, .structs = {"Record"}},
                    reflection_of({constant, layout_parameter("Record", fields, 48)}));
    CHECK_THAT(header, ContainsSubstring("kNone = 4294967294U;"));
    CHECK_THAT(header, ContainsSubstring("struct Record {\n"
                                         "    std::uint32_t index = {};\n"
                                         "    std::uint32_t _gap0[3] = {};\n"
                                         "    float albedo[3] = {1.0F, 1.0F, 1.0F};\n"
                                         "    float scale = 0.5F;\n"
                                         "    std::int32_t cell = {};\n"
                                         "    std::uint32_t _gap1[3] = {};\n"
                                         "};\n"
                                         "static_assert(sizeof(Record) == 48);\n"));
    CHECK_THAT(header, ContainsSubstring("static_assert(offsetof(Record, albedo) == 16);"));
}

TEST_CASE("a layout without an exact C++ form is refused", "[gpu_layouts]") {
    const auto emit = [](const json& fields) {
        return emit_header({.name = "m", .constants = {}, .structs = {"Record"}},
                           reflection_of(json::array({layout_parameter("Record", fields, 64)})));
    };
    // float3 elements are 16 B apart, float[3] 12 B.
    const json float3_array = {{"kind", "array"},
                               {"elementCount", 4},
                               {"elementType", vector_of("float32", 3)},
                               {"uniformStride", 16}};
    CHECK_THROWS_MATCHES(emit(json::array({field("rows", float3_array, 0, 60)})),
                         std::runtime_error,
                         MessageMatches(ContainsSubstring("Record::rows") &&
                                        ContainsSubstring("fill their stride")));
    CHECK_THROWS_MATCHES(emit(json::array({field("half", scalar("float16"), 0, 2)})),
                         std::runtime_error, MessageMatches(ContainsSubstring("float16")));
    const json nested = {{"kind", "struct"}, {"name", "Later"}, {"fields", json::array()}};
    CHECK_THROWS_MATCHES(emit(json::array({field("nested", nested, 0, 16)})), std::runtime_error,
                         MessageMatches(ContainsSubstring("declared earlier")));
}

TEST_CASE("every built shader takes its shared records and push constants from the layout modules",
          "[gpu_layouts][shader_system][scene_renderer]") {
    // The reflections the generated headers came from.
    std::map<std::string, Fields> layouts;
    const std::filesystem::path sources = std::filesystem::path(AURORE_SHADERS_DIR) / "layouts";
    for (const auto& source : std::filesystem::directory_iterator(sources)) {
        if (source.path().stem() == "attributes") {
            continue; // the generator's own attributes
        }
        std::filesystem::path probe =
            std::filesystem::path(AURORE_GPU_LAYOUT_PROBES_DIR) / source.path().filename();
        probe.replace_extension(".json"); // absent: not listed in engine/gpu_layouts/CMakeLists.txt
        CAPTURE(probe);
        visit_structs(read_json(probe), [&](const std::string& name, const json& fields) {
            if (!name.starts_with("Layout_") && !name.starts_with("Constant_")) {
                // Two modules must not declare the same name differently.
                const auto [it, added] = layouts.emplace(name, fields_of(fields));
                CAPTURE(name);
                CHECK((added || it->second == fields_of(fields)));
            }
        });
    }
    REQUIRE(layouts.contains("LightData"));
    REQUIRE(layouts.contains("LitPushConstants"));

    // The probes lay a record out as a storage buffer element; the shaders also use it as a
    // push-constant block. Both must agree with the header, in every permutation.
    std::set<std::string> used;
    std::set<std::string> different_in_metal;
    bool has_metal = false;
    for (const std::filesystem::path directory : {AURORE_BUILT_SHADER_DIRS}) {
        const json manifest = read_json(directory / "manifest.json");
        for (const json& shader : manifest.at("shaders")) {
            const json& formats = shader.at("formats");
            const auto file = formats.at("spirv").at("reflection").get<std::string>();
            CAPTURE(file);
            const json reflection = read_json(directory / file);
            visit_structs(reflection, [&](const std::string& name, const json& fields) {
                if (const auto layout = layouts.find(name); layout != layouts.end()) {
                    CAPTURE(name);
                    CHECK(fields_of(fields) == layout->second);
                    used.insert(name);
                }
            });
            // A Mac also builds Metal libraries, which read the same C++ records.
            if (formats.contains("metallib")) {
                const auto metal = formats.at("metallib").at("reflection").get<std::string>();
                visit_structs(read_json(directory / metal),
                              [&](const std::string& name, const json& fields) {
                                  const auto layout = layouts.find(name);
                                  if (layout != layouts.end() &&
                                      offsets_of(fields_of(fields)) != offsets_of(layout->second)) {
                                      different_in_metal.insert(name);
                                  }
                              });
                has_metal = true;
            }
            for (const json& parameter : reflection.at("parameters")) {
                const json& type = parameter.at("type");
                const bool push = type.value("kind", "") == "constantBuffer";
                const bool record = type.value("baseShape", "") == "structuredBuffer" &&
                                    type.at("resultType").value("kind", "") == "struct";
                if (push || record) {
                    const std::string name =
                        type.at(push ? "elementType" : "resultType").at("name").get<std::string>();
                    CAPTURE(name);
                    CHECK(layouts.contains(name)); // a layout defined in the shader itself
                }
            }
        }
    }
    for (const auto& [name, fields] : layouts) {
        CAPTURE(name);
        CHECK(used.contains(name)); // a layout no shader uses any more
    }
    // KI-0026: a float3 in Metal push constants takes 16 bytes. This list may only shrink.
    if (has_metal) {
        CHECK(different_in_metal ==
              std::set<std::string>{"AerialPerspectivePushConstants", "BackgroundPushConstants",
                                    "FogInjectPushConstants", "LitPushConstants",
                                    "PostPushConstants", "SkyCubePushConstants",
                                    "TerrainShadowPushConstants"});
    }
}
