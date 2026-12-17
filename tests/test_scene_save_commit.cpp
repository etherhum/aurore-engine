// The scene save commit protocol and the load error policy (ADR-0042 Decisions 4 and 5, 0043:T005).

#include <aurore/core/error.hpp>
#include <aurore/core/fs.hpp>
#include <aurore/core/utf8.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/procedural/terrain_generation.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/scene_io/sidecars.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/vegetation.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "test_scratch.hpp"

namespace fs = aurore::core::fs;
namespace ecs = aurore::ecs;
namespace world = aurore::world;
using aurore::core::Error;
using aurore::core::ErrorCode;
using aurore::scene_io::Scene;

namespace {

std::filesystem::path scratch_dir(const std::string& name) {
    const std::filesystem::path dir =
        aurore::test::process_scratch_root() / ("save_commit_" + name);
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

world::Terrain terrain_with_seed(std::uint32_t seed) {
    world::Terrain settings{};
    settings.sample_count = 65;
    settings.spacing = 2.0F;
    settings.height_scale = 50.0F;
    settings.generator.seed = seed;
    settings.generator.wavelength_meters = 64.0F;
    return aurore::procedural::make_generated_terrain(settings);
}

// A terrain (two sidecars) and, as its child, an empty vegetation (one sidecar).
Scene make_scene(std::uint32_t seed) {
    Scene scene;
    ecs::Registry& registry = scene.registry();
    const ecs::Entity ground = registry.create();
    registry.emplace<world::Transform>(ground, world::Transform{});
    registry.emplace<world::Terrain>(ground, terrain_with_seed(seed));
    const ecs::Entity plants = registry.create();
    registry.emplace<world::Transform>(plants, world::Transform{.position = {1.0F, 0.0F, 0.0F}});
    registry.emplace<world::Vegetation>(plants, world::Vegetation{});
    scene.set_parent(plants, ground);
    return scene;
}

// Every file of `dir` and its bytes.
std::map<std::string, std::vector<std::uint8_t>> snapshot(const std::filesystem::path& dir) {
    std::map<std::string, std::vector<std::uint8_t>> files;
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
        files.emplace(aurore::core::to_utf8(entry.path().filename()),
                      fs::read_file(entry.path()).value());
    }
    return files;
}

// The heights of the scene file's terrain (empty when it has none).
std::vector<std::uint16_t> loaded_heights(const std::filesystem::path& path) {
    Scene scene;
    const auto loaded = scene.load(path);
    REQUIRE(loaded);
    std::vector<std::uint16_t> heights;
    for (auto [entity, terrain] : ecs::View<world::Terrain>(scene.registry())) {
        static_cast<void>(entity);
        heights = terrain.heights;
    }
    return heights;
}

// Every "<role>_file" sidecar name the scene document records.
void collect_sidecar_names(const nlohmann::json& node, std::vector<std::string>& names) {
    if (node.is_object()) {
        for (const auto& [key, value] : node.items()) {
            if (key.ends_with("_file") && value.is_string()) {
                names.push_back(value.get<std::string>());
            } else {
                collect_sidecar_names(value, names);
            }
        }
    } else if (node.is_array()) {
        for (const nlohmann::json& value : node) {
            collect_sidecar_names(value, names);
        }
    }
}

std::size_t entity_count(Scene& scene) {
    std::size_t count = 0;
    for (auto [entity, transform] : ecs::View<world::Transform>(scene.registry())) {
        static_cast<void>(entity);
        static_cast<void>(transform);
        ++count;
    }
    return count;
}

nlohmann::json read_json(const std::filesystem::path& path) {
    const std::vector<std::uint8_t> bytes = fs::read_file(path).value();
    return nlohmann::json::parse(bytes.begin(), bytes.end());
}

void write_json(const std::filesystem::path& path, const nlohmann::json& document) {
    REQUIRE(fs::write_atomic(path, document.dump(2)));
}

} // namespace

TEST_CASE("a save that fails after any write leaves the previous scene loadable and its files "
          "unchanged",
          "[scene][save]") {
    const std::filesystem::path dir = scratch_dir("fault");
    const std::filesystem::path path = dir / "level.json";
    Scene previous = make_scene(1);
    REQUIRE(previous.save(path));
    const auto before = snapshot(dir);
    REQUIRE(before.size() == 4); // the scene and three sidecars
    const std::vector<std::uint16_t> previous_heights = loaded_heights(path);
    REQUIRE_FALSE(previous_heights.empty());

    // The new terrain changes both terrain sidecars; the empty vegetation keeps its file, so the
    // save writes two sidecars and then the scene.
    Scene next = make_scene(2);
    std::size_t successful_writes = 0;
    for (;; ++successful_writes) {
        INFO("writes allowed before the fault: " << successful_writes);
        std::expected<void, Error> saved;
        std::size_t attempts = 0;
        {
            fs::WriteFaultScope fault(successful_writes);
            saved = next.save(path);
            attempts = fault.attempts();
        }
        if (saved) {
            CHECK(attempts == successful_writes);
            break;
        }
        CHECK(saved.error().code == ErrorCode::Io);
        CHECK(attempts == successful_writes + 1);
        CHECK(snapshot(dir) == before); // no new, removed or temporary file
        CHECK(loaded_heights(path) == previous_heights);
        REQUIRE(successful_writes < 8);
    }
    CHECK(successful_writes == 3);

    // The committed save references only its own sidecars; the replaced terrain files are gone.
    const auto after = snapshot(dir);
    CHECK(after.size() == 4);
    CHECK(loaded_heights(path) == terrain_with_seed(2).heights);
}

TEST_CASE("unchanged sidecars keep their names and are not rewritten; stale ones are removed",
          "[scene][save]") {
    const std::filesystem::path dir = scratch_dir("names");
    const std::filesystem::path path = dir / "level.json";
    Scene first = make_scene(1);
    REQUIRE(first.save(path));
    const nlohmann::json first_document = read_json(path);
    const auto& first_components = first_document.at("entities");
    const std::string heights =
        first_components.at(0).at("components").at("Terrain").at("heights_file");
    const std::string instances =
        first_components.at(1).at("components").at("Vegetation").at("instances_file");
    CHECK(heights.starts_with("level.terrain."));
    CHECK(heights.ends_with(".r16"));
    CHECK(instances ==
          aurore::scene_io::content_addressed_name(
              "level", "vegetation", aurore::scene_io::encode_vegetation_instances({}), ".veg"));

    SECTION("saving the same data writes only the scene file") {
        fs::WriteFaultScope fault(1); // a sidecar write would fail
        REQUIRE(first.save(path));
        CHECK(fault.attempts() == 1);
        CHECK(read_json(path) == first_document);
    }
    SECTION("a changed terrain gets new names and its old files are removed") {
        Scene second = make_scene(2);
        REQUIRE(second.save(path));
        const nlohmann::json document = read_json(path);
        CHECK(document.at("entities").at(0).at("components").at("Terrain").at("heights_file") !=
              heights);
        CHECK(
            document.at("entities").at(1).at("components").at("Vegetation").at("instances_file") ==
            instances);
        CHECK_FALSE(std::filesystem::exists(dir / heights));
        CHECK(std::filesystem::exists(dir / instances));
        CHECK(snapshot(dir).size() == 4);
    }
    SECTION("removing the terrain removes its files") {
        Scene bare;
        const ecs::Entity entity = bare.registry().create();
        bare.registry().emplace<world::Transform>(entity, world::Transform{});
        REQUIRE(bare.save(path));
        CHECK(snapshot(dir).size() == 1);
    }
}

TEST_CASE("a scene with a non-ASCII name writes, finds and removes its sidecars by their UTF-8 "
          "names",
          "[scene][save]") {
    using aurore::core::path_from_utf8;
    const std::filesystem::path dir = scratch_dir("utf8");
    // U+00E9 and U+754C: one is outside every DBCS code page, the other outside cp1252.
    const std::filesystem::path path = dir / path_from_utf8("sc\xC3\xA8ne-\xE7\x95\x8C.json");
    REQUIRE(make_scene(1).save(path));

    // The names the scene file records are exactly the files on disk.
    const nlohmann::json document = nlohmann::json::parse(std::ifstream(path));
    std::vector<std::string> recorded;
    collect_sidecar_names(document, recorded);
    REQUIRE(recorded.size() == 3);
    for (const std::string& name : recorded) {
        INFO(name);
        CHECK(name.starts_with("sc\xC3\xA8ne-\xE7\x95\x8C."));
        CHECK(std::filesystem::is_regular_file(dir / path_from_utf8(name)));
    }
    CHECK(snapshot(dir).size() == 4);
    CHECK(loaded_heights(path) == terrain_with_seed(1).heights);

    // A changed terrain replaces its sidecars, and the stale ones are found and removed.
    REQUIRE(make_scene(2).save(path));
    CHECK(snapshot(dir).size() == 4);
    CHECK(loaded_heights(path) == terrain_with_seed(2).heights);
}

TEST_CASE("a save never removes a file another scene owns", "[scene][save]") {
    const std::filesystem::path dir = scratch_dir("foreign");
    // Its stem extends "level": a prefix rule alone would claim its files.
    const std::filesystem::path other_path = dir / "level.v2.json";
    Scene other = make_scene(3);
    REQUIRE(other.save(other_path));
    const std::string foreign = read_json(other_path)
                                    .at("entities")
                                    .at(0)
                                    .at("components")
                                    .at("Terrain")
                                    .at("heights_file");
    CHECK(foreign.starts_with("level.v2.terrain."));

    // A hand-edited scene that borrows the other scene's heights (same sample count).
    const std::filesystem::path path = dir / "level.json";
    Scene level = make_scene(1);
    REQUIRE(level.save(path));
    nlohmann::json edited = read_json(path);
    edited["entities"][0]["components"]["Terrain"]["heights_file"] = foreign;
    write_json(path, edited);

    REQUIRE(level.save(path)); // the borrowed name is no longer referenced
    CHECK(std::filesystem::exists(dir / foreign));
    Scene reloaded;
    REQUIRE(reloaded.load(other_path));
}

TEST_CASE("the first save of a scene with legacy sidecar names renames them once",
          "[scene][save]") {
    const std::filesystem::path dir = scratch_dir("legacy");
    const std::filesystem::path path = dir / "level.json";
    Scene scene = make_scene(1);
    REQUIRE(scene.save(path));

    // Rename the files as a build before 0043:T005 named them: "<stem>.<role><id>.<ext>".
    nlohmann::json document = read_json(path);
    const std::map<std::string, std::string> legacy = {
        {"heights_file", "level.terrain0.r16"},
        {"weights_file", "level.terrain0.splat"},
        {"instances_file", "level.vegetation1.veg"},
    };
    for (nlohmann::json& entity : document["entities"]) {
        for (auto& entry : entity["components"]) {
            for (const auto& [key, name] : legacy) {
                if (entry.is_object() && entry.contains(key)) {
                    std::filesystem::rename(dir / entry[key].get<std::string>(), dir / name);
                    entry[key] = name;
                }
            }
        }
    }
    write_json(path, document);
    const std::vector<std::uint16_t> heights = loaded_heights(path);
    REQUIRE_FALSE(heights.empty());

    Scene loaded;
    REQUIRE(loaded.load(path));
    REQUIRE(loaded.save(path));
    for (const auto& [key, name] : legacy) {
        INFO(name);
        CHECK_FALSE(std::filesystem::exists(dir / name));
    }
    CHECK(snapshot(dir).size() == 4);
    const std::string renamed =
        read_json(path)["entities"][0]["components"]["Terrain"]["heights_file"];
    CHECK(renamed.starts_with("level.terrain."));
    CHECK(loaded_heights(path) == heights);
}

TEST_CASE("a sidecar edited in place outside the editor is rewritten by the next save",
          "[scene][save]") {
    const std::filesystem::path dir = scratch_dir("edited");
    const std::filesystem::path path = dir / "level.json";
    Scene scene = make_scene(1);
    REQUIRE(scene.save(path));
    const std::string heights =
        read_json(path)["entities"][0]["components"]["Terrain"]["heights_file"];
    const std::vector<std::uint8_t> original = fs::read_file(dir / heights).value();

    std::vector<std::uint8_t> edited = original; // the same size, other bytes
    edited[0] ^= 0xFFU;
    REQUIRE(fs::write_atomic(dir / heights, edited));
    SECTION("the scene commits") {
        REQUIRE(scene.save(path));
    }
    SECTION("the scene write fails after repairing the referenced sidecar") {
        fs::WriteFaultScope fault(1);
        REQUIRE_FALSE(scene.save(path));
        REQUIRE(fault.attempts() == 2);
    }
    CHECK(loaded_heights(path) == terrain_with_seed(1).heights);
    CHECK(fs::read_file(dir / heights).value() == original);
}

TEST_CASE("a failed load returns its error and leaves the scene unchanged", "[scene][load]") {
    const std::filesystem::path dir = scratch_dir("load");
    const std::filesystem::path path = dir / "level.json";
    Scene source = make_scene(1);
    source.set_wind(world::WindSettings{.velocity = {1.0F, 0.0F, 0.0F}, .gustiness = 0.5F});
    REQUIRE(source.save(path));
    const nlohmann::json good = read_json(path);

    Scene scene;
    const ecs::Entity kept = scene.registry().create();
    scene.registry().emplace<world::Transform>(kept,
                                               world::Transform{.position = {9.0F, 0.0F, 0.0F}});
    const auto expect_unchanged = [&] {
        CHECK(entity_count(scene) == 1);
        CHECK(scene.registry().get<world::Transform>(kept).position.x == 9.0F);
        CHECK(scene.wind() == world::WindSettings{});
    };
    const auto load_edited = [&](auto edit) {
        nlohmann::json document = good;
        edit(document);
        write_json(path, document);
        return scene.load(path);
    };

    SECTION("a missing file") {
        const auto loaded = scene.load(dir / "missing.json");
        REQUIRE_FALSE(loaded);
        CHECK(loaded.error().code == ErrorCode::Io);
    }
    SECTION("text that is not JSON") {
        REQUIRE(fs::write_atomic(path, std::string_view("{ not json")));
        const auto loaded = scene.load(path);
        REQUIRE_FALSE(loaded);
        CHECK(loaded.error().code == ErrorCode::Parse);
        CHECK(loaded.error().message.find("level.json") != std::string::npos);
    }
    SECTION("an unknown version") {
        const auto loaded = load_edited([](nlohmann::json& d) { d["version"] = 99; });
        REQUIRE_FALSE(loaded);
        CHECK(loaded.error().code == ErrorCode::Unsupported);
    }
    SECTION("an entity that is its own parent") {
        const auto loaded =
            load_edited([](nlohmann::json& d) { d["entities"][1]["parent_ref"] = 1; });
        REQUIRE_FALSE(loaded);
        CHECK(loaded.error().code == ErrorCode::Invalid);
    }
    SECTION("a cycle of parent references") {
        const auto loaded =
            load_edited([](nlohmann::json& d) { d["entities"][0]["parent_ref"] = 1; });
        REQUIRE_FALSE(loaded);
        CHECK(loaded.error().code == ErrorCode::Invalid);
    }
    SECTION("a document without an integer version") {
        const auto loaded = load_edited([](nlohmann::json& d) { d.erase("version"); });
        REQUIRE_FALSE(loaded);
        CHECK(loaded.error().code == ErrorCode::Parse);
    }
    SECTION("a parent reference out of range") {
        const auto loaded =
            load_edited([](nlohmann::json& d) { d["entities"][1]["parent_ref"] = 7; });
        REQUIRE_FALSE(loaded);
        CHECK(loaded.error().code == ErrorCode::Invalid);
    }
    SECTION("a malformed Transform after the first entity was created") {
        const auto loaded = load_edited([](nlohmann::json& d) {
            d["entities"][1]["components"]["Transform"]["position"] = "here";
        });
        REQUIRE_FALSE(loaded);
        CHECK(loaded.error().code == ErrorCode::Parse);
    }
    expect_unchanged();

    // The untouched file still loads into the same scene.
    write_json(path, good);
    REQUIRE(scene.load(path));
    CHECK(entity_count(scene) == 3);
    CHECK(scene.wind() == source.wind());
}

TEST_CASE("a save that cannot write returns the error", "[scene][save]") {
    const std::filesystem::path dir = scratch_dir("unwritable");
    Scene scene = make_scene(1);
    const auto saved = scene.save(dir / "missing" / "level.json");
    REQUIRE_FALSE(saved);
    CHECK(saved.error().code == ErrorCode::Io);

    // An invalid terrain is refused before anything is written.
    for (auto [entity, terrain] : ecs::View<world::Terrain>(scene.registry())) {
        static_cast<void>(entity);
        terrain.sample_count = 64;
    }
    const auto refused = scene.save(dir / "level.json");
    REQUIRE_FALSE(refused);
    CHECK(refused.error().code == ErrorCode::Invalid);
    CHECK(snapshot(dir).empty());
}
