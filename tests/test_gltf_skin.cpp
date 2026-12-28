// The import of skinned glTF models: skeleton, weights and clips (spec 0054 T001, ADR-0057).

#include <aurore/animation/bounds.hpp>
#include <aurore/animation/clip.hpp>
#include <aurore/animation/sampling.hpp>
#include <aurore/animation/skeleton.hpp>
#include <aurore/assets/gltf_mesh_importer.hpp>
#include <aurore/assets/plant_versions.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "project_test_support.hpp"

using aurore::animation::Interpolation;
using aurore::animation::Skeleton;
using aurore::assets::import_gltf_mesh;
using aurore::assets::ImportedModel;
using aurore::assets::ImportError;
using aurore::assets::ImportErrorKind;
using aurore::assets::MeshSkinVertex;
using aurore::core::Mat4;
using aurore::core::Vec3;
using aurore::test::TempDir;
using Catch::Approx;
using Catch::Matchers::ContainsSubstring;
using nlohmann::json;

namespace {

constexpr int kByte = 5120;
constexpr int kUnsignedByte = 5121;
constexpr int kShort = 5122;
constexpr int kUnsignedShort = 5123;
constexpr int kUnsignedInt = 5125;
constexpr int kFloat = 5126;

// A glTF file under construction: the document and its one buffer, `model.bin`.
struct File {
    json document;
    std::vector<char> buffer;

    template <typename T>
    int add(const std::vector<T>& values, int component, const char* type, std::size_t count,
            bool normalized = false) {
        while (buffer.size() % 4 != 0) {
            buffer.push_back(0);
        }
        const std::size_t bytes = values.size() * sizeof(T);
        document["bufferViews"].push_back(
            {{"buffer", 0}, {"byteOffset", buffer.size()}, {"byteLength", bytes}});
        buffer.resize(buffer.size() + bytes);
        std::memcpy(buffer.data() + buffer.size() - bytes, values.data(), bytes);
        document["accessors"].push_back({{"bufferView", document["bufferViews"].size() - 1},
                                         {"componentType", component},
                                         {"count", count},
                                         {"type", type},
                                         {"normalized", normalized}});
        return static_cast<int>(document["accessors"].size()) - 1;
    }
    int floats(const std::vector<float>& values, const char* type, std::size_t count) {
        return add(values, kFloat, type, count);
    }
    json& attributes() {
        return document["meshes"][0]["primitives"][0]["attributes"];
    }
    void animate(const char* name, int node, const char* path, const char* interpolation, int input,
                 int output) {
        json& animations = document["animations"];
        if (animations.empty() || animations.back()["name"] != name) {
            animations.push_back(
                {{"name", name}, {"samplers", json::array()}, {"channels", json::array()}});
        }
        json& animation = animations.back();
        animation["samplers"].push_back(
            {{"input", input}, {"output", output}, {"interpolation", interpolation}});
        animation["channels"].push_back({{"sampler", animation["samplers"].size() - 1},
                                         {"target", {{"node", node}, {"path", path}}}});
    }
};

enum Node : int { kArmature, kRoot, kTip, kBody, kLamp };

// A triangle in centimetres on two joints, 1 m and 2 m high, under an armature with scale 0.01.
// The parent comes after its child in the skin, as Blender writes it.
File rig() {
    File file;
    file.document = {{"scene", 0}, {"asset", json::object({{"version", "2.0"}})}};
    file.document["scenes"][0]["nodes"] = {kArmature, kLamp};
    file.document["nodes"] = {
        {{"name", "Armature"}, {"scale", {0.01, 0.01, 0.01}}, {"children", {kRoot, kBody}}},
        {{"name", "root"}, {"translation", {0, 100, 0}}, {"children", json::array({kTip})}},
        {{"name", "tip"}, {"translation", {0, 100, 0}}},
        {{"name", "Body"}, {"mesh", 0}, {"skin", 0}},
        json::object({{"name", "Lamp"}})};
    const int positions = file.floats({0, 0, 0, 100, 0, 0, 0, 200, 0}, "VEC3", 3);
    const int normals = file.floats({0, 0, 1, 0, 0, 1, 0, 0, 1}, "VEC3", 3);
    // Numbers in the skin: 0 is the tip, 1 the root. The third vertex sums to 0.5, and the unused
    // 9 of the first one is no joint.
    const int joints = file.add(std::vector<std::uint8_t>{1, 9, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0},
                                kUnsignedByte, "VEC4", 3);
    const int weights = file.floats({1, 0, 0, 0, 1, 0, 0, 0, 0.375F, 0.125F, 0, 0}, "VEC4", 3);
    const int indices = file.add(std::vector<std::uint32_t>{0, 1, 2}, kUnsignedInt, "SCALAR", 3);
    // Arrays with one element are spelled out: compilers disagree about nested braces.
    const json primitive = {{"attributes",
                             {{"POSITION", positions},
                              {"NORMAL", normals},
                              {"JOINTS_0", joints},
                              {"WEIGHTS_0", weights}}},
                            {"indices", indices}};
    file.document["meshes"][0]["primitives"][0] = primitive;
    const int binds = file.floats({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -200, 0, 1, //
                                   1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -100, 0, 1},
                                  "MAT4", 2);
    file.document["skins"][0]["joints"] = {kTip, kRoot};
    file.document["skins"][0]["inverseBindMatrices"] = binds;
    return file;
}

std::filesystem::path write(const TempDir& dir, File file) {
    file.document["buffers"][0]["byteLength"] = file.buffer.size();
    file.document["buffers"][0]["uri"] = "model.bin";
    std::ofstream(dir.root / "model.bin", std::ios::binary)
        .write(file.buffer.data(), static_cast<std::streamsize>(file.buffer.size()));
    std::ofstream(dir.root / "model.gltf") << file.document.dump();
    return dir.root / "model.gltf";
}

ImportedModel import(const File& file) {
    const TempDir dir("aurore_gltf_skin_");
    return import_gltf_mesh(write(dir, file));
}

bool warns(const ImportedModel& model, const std::string& text) {
    return std::ranges::any_of(model.warnings, [&](const std::string& warning) {
        return warning.find(text) != std::string::npos;
    });
}

void check_near(const Vec3& actual, const Vec3& expected) {
    CHECK(actual.x == Approx(expected.x).margin(1e-5));
    CHECK(actual.y == Approx(expected.y).margin(1e-5));
    CHECK(actual.z == Approx(expected.z).margin(1e-5));
}

Vec3 position(const ImportedModel& model, std::size_t vertex) {
    const auto& p = model.mesh.positions.at(vertex);
    return {p[0], p[1], p[2]};
}

// The vertex as the skeleton moves it in its pose at rest.
Vec3 at_rest(const ImportedModel& model, std::size_t vertex) {
    const std::vector<Mat4> joints = aurore::animation::rest_matrices(model.skeleton);
    const MeshSkinVertex& skin = model.mesh.skin.at(vertex);
    Vec3 moved{0.0F};
    for (std::size_t k = 0; k < 4; ++k) {
        const std::size_t joint = skin.joints[k];
        moved +=
            skin.weights[k] * Vec3{joints.at(joint) * model.skeleton.joints.at(joint).inverse_bind *
                                   glm::vec4(position(model, vertex), 1.0F)};
    }
    return moved;
}

} // namespace

TEST_CASE("a skinned model imports as one node in metres with its skeleton and weights",
          "[assets][import][skin]") {
    const ImportedModel model = import(rig());

    REQUIRE(model.nodes.size() == 1);
    CHECK(model.nodes[0].name == "Body");
    CHECK(model.nodes[0].parent == -1);
    CHECK(model.nodes[0].scale == Vec3{1.0F});
    CHECK(model.nodes[0].sub_meshes == std::vector<std::uint32_t>{0});
    CHECK(model.warnings.empty());
    CHECK(model.clips.empty());

    // The armature is a joint too, and parents come first.
    const auto& joints = model.skeleton.joints;
    REQUIRE(joints.size() == 3);
    CHECK(joints[0].name == "Armature");
    CHECK(joints[0].parent == -1);
    CHECK(joints[1].name == "root");
    CHECK(joints[1].parent == 0);
    CHECK(joints[2].name == "tip");
    CHECK(joints[2].parent == 1);
    check_near(Vec3{aurore::animation::rest_matrices(model.skeleton)[2][3]}, {0, 2, 0});

    check_near(position(model, 1), {1, 0, 0});
    check_near(position(model, 2), {0, 2, 0});
    CHECK(model.mesh.bounds.max.y == Approx(2.0F));
    CHECK(model.mesh.attributes[0].normal[2] == Approx(1.0F)); // the scale is not in it

    REQUIRE(model.mesh.skin.size() == 3);
    CHECK(model.mesh.skin[0].joints[0] == 1);
    CHECK(model.mesh.skin[0].joints[1] == 0); // the unused number is gone
    CHECK(model.mesh.skin[2].joints[0] == 2);
    CHECK(model.mesh.skin[2].joints[1] == 1);
    CHECK(model.mesh.skin[2].weights[0] == Approx(0.75F)); // brought to a sum of 1
    CHECK(model.mesh.skin[2].weights[1] == Approx(0.25F));
    for (std::size_t v = 0; v < 3; ++v) {
        check_near(at_rest(model, v), position(model, v));
    }
}

TEST_CASE("the weights follow a vertex that the import splits or joins anew",
          "[assets][import][skin]") {
    File file = rig();
    file.attributes().erase("NORMAL"); // every triangle gets vertices of its own
    file.document["meshes"][0]["primitives"][0]["indices"] =
        file.add(std::vector<std::uint32_t>{0, 1, 2, 2, 1, 0}, kUnsignedInt, "SCALAR", 6);
    const ImportedModel model = import(file);
    REQUIRE(model.mesh.positions.size() == 6);
    REQUIRE(model.mesh.skin.size() == 6);
    CHECK(model.mesh.skin[2].weights[0] == Approx(0.75F));
    CHECK(model.mesh.skin[3].weights[0] == Approx(0.75F));
    CHECK(model.mesh.skin[5].weights[0] == Approx(1.0F));
}

TEST_CASE("integer joints and weights give the same skin as floats", "[assets][import][skin]") {
    File file = rig();
    file.attributes()["JOINTS_0"] = file.add(
        std::vector<std::uint16_t>{1, 9, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0}, kUnsignedShort, "VEC4", 3);
    file.attributes()["WEIGHTS_0"] =
        file.add(std::vector<std::uint8_t>{255, 0, 0, 0, 255, 0, 0, 0, 150, 50, 0, 0},
                 kUnsignedByte, "VEC4", 3, true);
    const ImportedModel model = import(file);
    CHECK(model.mesh.skin[1].weights[0] == Approx(1.0F));
    CHECK(model.mesh.skin[2].joints[0] == 2);
    CHECK(model.mesh.skin[2].weights[0] == Approx(0.75F));
}

TEST_CASE("a model whose joints rest away from the bound pose still moves as the file says",
          "[assets][import][skin]") {
    File file = rig();
    // The tip leans over by 90 degrees; the mesh was bound upright.
    file.document["nodes"][kTip]["rotation"] = {0, 0, 0.70710678, 0.70710678};
    file.document["nodes"][kRoot]["translation"] = {50, 100, 0};
    const ImportedModel model = import(file);
    // Worked out from the file: joint matrix times inverse bind matrix times the vertex.
    check_near(position(model, 0), {0.5F, 0, 0});
    check_near(at_rest(model, 0), {0.5F, 0, 0});
    check_near(at_rest(model, 1), {1.5F, 0, 0});
    check_near(at_rest(model, 2), {0.5F, 2, 0}); // it sits on the tip
}

TEST_CASE("a mirrored armature keeps the front faces in front", "[assets][import][skin]") {
    File file = rig();
    file.document["nodes"][kArmature]["scale"] = {-0.01, 0.01, 0.01};
    const ImportedModel model = import(file);
    check_near(position(model, 1), {-1, 0, 0});
    const Vec3 a = position(model, model.mesh.indices[0]);
    const Vec3 face = glm::cross(position(model, model.mesh.indices[1]) - a,
                                 position(model, model.mesh.indices[2]) - a);
    CHECK(face.z * model.mesh.attributes[0].normal[2] > 0.0F);
}

TEST_CASE("clips keep the keys of all three samplers", "[assets][import][skin]") {
    File file = rig();
    const int times = file.floats({0, 0.5F}, "SCALAR", 2);
    const int one_time = file.floats({0.75F}, "SCALAR", 1);
    const int moves = file.floats({0, 100, 0, 0, 120, 0}, "VEC3", 2);
    file.animate("Walk", kRoot, "translation", "LINEAR", times, moves);
    file.animate("Walk", kArmature, "scale", "STEP", times, moves);
    // A tangent, a quaternion of length 2 and a tangent.
    file.animate("Walk", kTip, "rotation", "CUBICSPLINE", one_time,
                 file.floats({1, 2, 3, 4, 0, 0, 0, 2, 5, 6, 7, 8}, "VEC4", 3));
    file.animate("Walk", kLamp, "translation", "LINEAR", times, moves);
    file.animate("Lean", kTip, "rotation", "LINEAR", one_time,
                 file.add(std::vector<std::int16_t>{0, 0, 32767, 0}, kShort, "VEC4", 1, true));
    file.animate("Lean ", kTip, "rotation", "LINEAR", one_time,
                 file.add(std::vector<std::int8_t>{-128, 0, 0, 0}, kByte, "VEC4", 1, true));
    file.document["animations"].back()["name"] = "Lean"; // a second one with this name
    file.animate("", kRoot, "translation", "LINEAR", times, moves);
    file.animate("Light", kLamp, "translation", "LINEAR", times, moves);
    const ImportedModel model = import(file);

    REQUIRE(model.clips.size() == 4);
    const auto& walk = model.clips[0];
    CHECK(walk.name == "Walk");
    CHECK(walk.duration == 0.75F);
    REQUIRE(walk.translations.size() == 1);
    CHECK(walk.translations[0].joint == 1);
    CHECK(walk.translations[0].interpolation == Interpolation::Linear);
    CHECK(walk.translations[0].times == std::vector<float>{0.0F, 0.5F});
    CHECK(walk.translations[0].values == std::vector<Vec3>{{0, 100, 0}, {0, 120, 0}});
    REQUIRE(walk.scales.size() == 1);
    CHECK(walk.scales[0].joint == 0);
    CHECK(walk.scales[0].interpolation == Interpolation::Step);
    REQUIRE(walk.rotations.size() == 1);
    CHECK(walk.rotations[0].interpolation == Interpolation::CubicSpline);
    REQUIRE(walk.rotations[0].values.size() == 3);
    CHECK(walk.rotations[0].values[0].x == 1.0F); // a tangent stays as it is
    CHECK(walk.rotations[0].values[1].w == 1.0F); // a rotation gets the length 1
    CHECK(walk.rotations[0].values[2].w == 8.0F);

    CHECK(model.clips[1].name == "Lean");
    CHECK(model.clips[1].rotations[0].values[0].z == Approx(1.0F));
    CHECK(model.clips[2].name == "Lean (2)");
    CHECK(model.clips[2].rotations[0].values[0].x == Approx(-1.0F));
    CHECK(model.clips[3].name == "Clip 3");
    CHECK(warns(model, "animation 'Walk': 1 channel(s) ignored"));
    CHECK(warns(model, "two animations are named 'Lean'"));
    CHECK(warns(model, "animation 'Light' moves no joint"));
}

TEST_CASE("a second set of joints is left out with a warning", "[assets][import][skin]") {
    File file = rig();
    file.attributes()["JOINTS_1"] = file.attributes()["JOINTS_0"];
    file.attributes()["WEIGHTS_1"] = file.attributes()["WEIGHTS_0"];
    const ImportedModel model = import(file);
    CHECK(model.mesh.skin[2].weights[0] == Approx(0.75F));
    CHECK(warns(model, "only the first four joints"));
}

TEST_CASE("a skeleton holds 256 joints with the nodes above them, and no more",
          "[assets][import][skin]") {
    const auto chain = [](std::size_t extra) {
        File file = rig();
        for (std::size_t i = 0; i < extra; ++i) {
            const std::size_t node = file.document["nodes"].size();
            file.document["nodes"].push_back(json::object({{"name", "more"}}));
            file.document["nodes"][kTip]["children"].push_back(node);
            file.document["skins"][0]["joints"].push_back(node);
        }
        file.document["skins"][0].erase("inverseBindMatrices");
        return file;
    };
    CHECK(import(chain(253)).skeleton.joints.size() == 256);
    try {
        static_cast<void>(import(chain(254)));
        FAIL("expected an ImportError");
    } catch (const ImportError& error) {
        CHECK(error.kind() == ImportErrorKind::Skin);
        CHECK_THAT(error.what(), ContainsSubstring("257 joints"));
    }
}

TEST_CASE("a broken or unsupported skin or clip is refused with its cause",
          "[assets][import][skin][reject]") {
    struct Case {
        const char* cause;
        ImportErrorKind kind;
        std::function<void(File&)> change;
    };
    const auto clip = [](const char* path, const char* interpolation, std::vector<float> times,
                         std::vector<float> values, const char* type, std::size_t count) {
        return [=](File& file) {
            const int input = file.floats(times, "SCALAR", times.size());
            const int output = file.floats(values, type, count);
            file.animate("Bad", kRoot, path, interpolation, input, output);
        };
    };
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const std::vector<Case> cases{
        {"no JOINTS_0", ImportErrorKind::InvalidAttribute,
         [](File& f) { f.attributes().erase("JOINTS_0"); }},
        {"another number of elements", ImportErrorKind::InvalidAttribute,
         [](File& f) {
             f.attributes()["WEIGHTS_0"] = f.floats({1, 0, 0, 0, 1, 0, 0, 0}, "VEC4", 2);
         }},
        {"weights sum to 0", ImportErrorKind::InvalidAttribute,
         [](File& f) {
             f.attributes()["WEIGHTS_0"] = f.floats(std::vector<float>(12, 0.0F), "VEC4", 3);
         }},
        {"negative or non-finite weight", ImportErrorKind::InvalidAttribute,
         [](File& f) {
             f.attributes()["WEIGHTS_0"] = f.floats(std::vector<float>(12, -1.0F), "VEC4", 3);
         }},
        {"negative or non-finite weight", ImportErrorKind::InvalidAttribute,
         [nan](File& f) {
             f.attributes()["WEIGHTS_0"] = f.floats(std::vector<float>(12, nan), "VEC4", 3);
         }},
        {"WEIGHTS_0 must be", ImportErrorKind::InvalidAttribute,
         [](File& f) {
             f.attributes()["WEIGHTS_0"] =
                 f.add(std::vector<std::uint8_t>(12, 1), kUnsignedByte, "VEC4", 3);
         }},
        {"JOINTS_0 must be", ImportErrorKind::InvalidAttribute,
         [](File& f) { f.attributes()["JOINTS_0"] = f.attributes()["WEIGHTS_0"]; }},
        {"uses joint 9", ImportErrorKind::IndexOutOfRange,
         [](File& f) {
             f.attributes()["JOINTS_0"] =
                 f.add(std::vector<std::uint8_t>(12, 9), kUnsignedByte, "VEC4", 3);
         }},
        {"skin 7", ImportErrorKind::Malformed,
         [](File& f) { f.document["nodes"][kBody]["skin"] = 7; }},
        {"not part of the scene", ImportErrorKind::Malformed,
         [](File& f) { f.document["skins"][0]["joints"][0] = 99; }},
        {"no joints", ImportErrorKind::Malformed,
         [](File& f) { f.document["skins"][0]["joints"] = json::array(); }},
        {"1 inverse bind matrices", ImportErrorKind::Malformed,
         [](File& f) {
             f.document["skins"][0]["inverseBindMatrices"] =
                 f.floats(std::vector<float>(16, 1.0F), "MAT4", 1);
         }},
        {"must be a float MAT4", ImportErrorKind::Malformed,
         [](File& f) { f.document["skins"][0]["inverseBindMatrices"] = 0; }},
        {"is not finite", ImportErrorKind::Malformed,
         [nan](File& f) {
             f.document["skins"][0]["inverseBindMatrices"] =
                 f.floats(std::vector<float>(32, nan), "MAT4", 2);
         }},
        {"scale of zero", ImportErrorKind::Malformed,
         [](File& f) { f.document["nodes"][kArmature]["scale"] = {0, 0, 0}; }},
        {"several skins", ImportErrorKind::Skin,
         [](File& f) {
             f.document["skins"].push_back(f.document["skins"][0]);
             f.document["nodes"][kLamp].update({{"mesh", 0}, {"skin", 1}});
         }},
        {"'Lamp' has no weights", ImportErrorKind::Skin,
         [](File& f) { f.document["nodes"][kLamp]["mesh"] = 0; }},
        {"not ascending", ImportErrorKind::Malformed,
         clip("translation", "LINEAR", {1, 1}, {0, 0, 0, 0, 0, 0}, "VEC3", 2)},
        {"negative", ImportErrorKind::Malformed,
         clip("translation", "LINEAR", {-1}, {0, 0, 0}, "VEC3", 1)},
        {"2 values where its keys need 1", ImportErrorKind::Malformed,
         clip("translation", "LINEAR", {0}, {0, 0, 0, 0, 0, 0}, "VEC3", 2)},
        {"1 values where its keys need 3", ImportErrorKind::Malformed,
         clip("scale", "CUBICSPLINE", {0}, {0, 0, 0}, "VEC3", 1)},
        {"value that is not finite", ImportErrorKind::Malformed,
         clip("translation", "LINEAR", {0}, {0, nan, 0}, "VEC3", 1)},
        {"length 0", ImportErrorKind::Malformed,
         clip("rotation", "LINEAR", {0}, {0, 0, 0, 0}, "VEC4", 1)},
        {"unsupported type", ImportErrorKind::Malformed,
         clip("rotation", "LINEAR", {0}, {0, 0, 0}, "VEC3", 1)},
        {"unknown interpolation 'BOUNCE'", ImportErrorKind::Malformed,
         clip("scale", "BOUNCE", {0}, {1, 1, 1}, "VEC3", 1)},
        {"twice", ImportErrorKind::Malformed,
         [&clip](File& f) {
             clip("scale", "LINEAR", {0}, {1, 1, 1}, "VEC3", 1)(f);
             clip("scale", "LINEAR", {0}, {1, 1, 1}, "VEC3", 1)(f);
         }},
        {"sampler that does not exist", ImportErrorKind::Malformed,
         [&clip](File& f) {
             clip("scale", "LINEAR", {0}, {1, 1, 1}, "VEC3", 1)(f);
             f.document["animations"][0]["channels"][0]["sampler"] = 4;
         }},
        {"node that does not exist", ImportErrorKind::Malformed,
         [&clip](File& f) {
             clip("scale", "LINEAR", {0}, {1, 1, 1}, "VEC3", 1)(f);
             f.document["animations"][0]["channels"][0]["target"]["node"] = 44;
         }},
        {"reads outside its bufferView", ImportErrorKind::Malformed,
         [&clip](File& f) {
             clip("scale", "LINEAR", {0}, {1, 1, 1}, "VEC3", 1)(f);
             f.document["accessors"].back()["count"] = 1000;
         }},
    };
    for (const Case& c : cases) {
        DYNAMIC_SECTION(c.cause << " (" << (&c - cases.data()) << ")") {
            File file = rig();
            c.change(file);
            try {
                static_cast<void>(import(file));
                FAIL("expected an ImportError");
            } catch (const ImportError& error) {
                CHECK(error.kind() == c.kind);
                CHECK_THAT(error.what(), ContainsSubstring(c.cause));
            }
        }
    }
}

TEST_CASE("a skinned mesh gets no simplified versions", "[assets][skin]") {
    const auto file = std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets" / "Characters" /
                      "Mannequin" / "UAL1_Standard.glb";
    CHECK(aurore::assets::make_plant_versions(import_gltf_mesh(file).mesh).versions.empty());
}

TEST_CASE("the committed character imports whole", "[assets][import][skin][content]") {
    const auto file = std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets" / "Characters" /
                      "Mannequin" / "UAL1_Standard.glb";
    const ImportedModel model = import_gltf_mesh(file);

    REQUIRE(model.nodes.size() == 1);
    CHECK(model.nodes[0].name == "Mannequin");
    CHECK(model.nodes[0].sub_meshes == std::vector<std::uint32_t>{0, 1});
    CHECK(model.mesh.indices.size() / 3 == 13744);
    CHECK(model.mesh.bounds.min.y == Approx(0.0F).margin(0.001));
    CHECK(model.mesh.bounds.max.y == Approx(1.829F).margin(0.001));
    CHECK(model.skeleton.joints.size() == 66); // 65 and the armature
    CHECK(model.clips.size() == 43);
    for (const char* const name : {"Idle_Loop", "Walk_Loop", "Jog_Fwd_Loop", "Sprint_Loop",
                                   "Jump_Start", "Jump_Loop", "Jump_Land"}) {
        CAPTURE(name);
        CHECK(std::ranges::contains(model.clips, name, &aurore::animation::Clip::name));
    }
    // The stored pose is the one at rest, so the picture without skinning is right.
    REQUIRE(model.mesh.skin.size() == model.mesh.positions.size());
    float farthest = 0.0F;
    for (std::size_t v = 0; v < model.mesh.positions.size(); v += 97) {
        farthest = std::max(farthest, glm::length(at_rest(model, v) - position(model, v)));
    }
    CHECK(farthest < 0.001F);
}

TEST_CASE("the bounds of the character hold every vertex in all clips",
          "[assets][animation][skin][content]") {
    namespace animation = aurore::animation;
    const auto file = std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets" / "Characters" /
                      "Mannequin" / "UAL1_Standard.glb";
    const ImportedModel model = import_gltf_mesh(file);
    constexpr float kRounding = 1e-4F; // m
    float outside = 0.0F;
    float loosest = 0.0F;
    for (const animation::Clip& clip : model.clips) {
        for (const float part : {0.0F, 0.3F, 0.6F, 1.0F}) {
            const std::vector<aurore::core::Mat4> joints = animation::skin_matrices(
                model.skeleton, animation::sample(model.skeleton, clip, part * clip.duration));
            const animation::Box bounds = animation::moved_bounds(model.skeleton, joints);
            REQUIRE_FALSE(bounds.empty());
            animation::Box exact;
            for (std::size_t v = 0; v < model.mesh.skin.size(); ++v) {
                const aurore::assets::MeshSkinVertex& skin = model.mesh.skin[v];
                const glm::vec4 stored(position(model, v), 1.0F);
                aurore::core::Vec3 moved{0.0F};
                for (std::size_t i = 0; i < 4; ++i) {
                    if (skin.weights[i] > 0.0F) {
                        moved +=
                            skin.weights[i] * aurore::core::Vec3(joints[skin.joints[i]] * stored);
                    }
                }
                exact.add(moved);
            }
            for (int axis = 0; axis < 3; ++axis) {
                outside = std::max({outside, bounds.min[axis] - exact.min[axis],
                                    exact.max[axis] - bounds.max[axis]});
                loosest = std::max({loosest, exact.min[axis] - bounds.min[axis],
                                    bounds.max[axis] - exact.max[axis]});
            }
        }
    }
    CAPTURE(outside, loosest);
    CHECK(outside < kRounding);
    CHECK(loosest < 0.25F); // close enough to cull with
}
