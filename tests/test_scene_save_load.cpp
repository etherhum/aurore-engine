#include <aurore/core/asset_id.hpp>
#include <aurore/core/error.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene_io/component_serialization.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/scene_io/scene_migration.hpp>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <vector>

#include "test_scratch.hpp"

using namespace aurore::scene_io;
using namespace aurore::world;
using aurore::ecs::Entity;
using aurore::ecs::EntityGuid;
using aurore::world::Transform;

namespace {
std::filesystem::path temp_scene_path(const std::string& name) {
    return std::filesystem::temp_directory_path() / ("aurore_scene_test_" + name + ".json");
}
} // namespace

TEST_CASE("Scene save/load round-trip: multi-level hierarchy with Transform data", "[scene]") {
    Scene original;
    Entity root = original.registry().create();
    Entity child = original.registry().create();
    Entity grandchild = original.registry().create();

    original.registry().emplace<Transform>(root, Transform{.position = {1.0F, 2.0F, 3.0F}});
    original.registry().emplace<Transform>(child, Transform{.position = {4.0F, 5.0F, 6.0F}});
    original.registry().emplace<Transform>(grandchild, Transform{.position = {7.0F, 8.0F, 9.0F}});
    original.set_parent(child, root);
    original.set_parent(grandchild, child);

    const auto path = temp_scene_path("round_trip");
    REQUIRE(original.save(path));

    Scene loaded;
    REQUIRE(loaded.load(path));
    std::filesystem::remove(path);

    // Collect loaded entities via the Transform pool (order matches
    // save order, since load creates entities in file-array order and
    // save wrote them in Transform-pool-iteration order).
    std::vector<Entity> loaded_entities;
    for (auto [entity, transform] : aurore::ecs::View<Transform>(loaded.registry())) {
        (void)transform;
        loaded_entities.push_back(entity);
    }
    REQUIRE(loaded_entities.size() == 3);

    Entity loaded_root = loaded_entities[0];
    Entity loaded_child = loaded_entities[1];
    Entity loaded_grandchild = loaded_entities[2];

    CHECK(loaded.registry().get<Transform>(loaded_root).position.x == 1.0F);
    CHECK(loaded.registry().get<Transform>(loaded_child).position.x == 4.0F);
    CHECK(loaded.registry().get<Transform>(loaded_grandchild).position.x == 7.0F);

    // Hierarchy shape reproduced (by local structure, not raw Entity
    // values - those are expected to differ between Scene instances).
    CHECK_FALSE(loaded.registry().has<Parent>(loaded_root));
    REQUIRE(loaded.registry().has<Parent>(loaded_child));
    CHECK(loaded.registry().get<Parent>(loaded_child).parent == loaded_root);
    REQUIRE(loaded.registry().has<Parent>(loaded_grandchild));
    CHECK(loaded.registry().get<Parent>(loaded_grandchild).parent == loaded_child);

    REQUIRE(loaded.registry().has<Children>(loaded_root));
    CHECK(loaded.registry().get<Children>(loaded_root).children ==
          std::vector<Entity>{loaded_child});
    REQUIRE(loaded.registry().has<Children>(loaded_child));
    CHECK(loaded.registry().get<Children>(loaded_child).children ==
          std::vector<Entity>{loaded_grandchild});
}

TEST_CASE("Scene save/load round-trip: entities are independent of original Entity handle values",
          "[scene]") {
    Scene original;
    Entity e = original.registry().create();
    original.registry().emplace<Transform>(e, Transform{.position = {42.0F, 0.0F, 0.0F}});

    const auto path = temp_scene_path("handle_independence");
    REQUIRE(original.save(path));

    Scene loaded;
    REQUIRE(loaded.load(path));
    std::filesystem::remove(path);

    // Loaded scene's Registry is fresh - reconstructed handles are not
    // required (and not expected) to numerically equal the original's.
    std::size_t count = 0;
    for (auto [entity, transform] : aurore::ecs::View<Transform>(loaded.registry())) {
        (void)entity;
        CHECK(transform.position.x == 42.0F);
        ++count;
    }
    CHECK(count == 1);
}

TEST_CASE("Scene::load rejects a non-contiguous entity id", "[scene]") {
    const auto path = temp_scene_path("malformed_noncontiguous");
    {
        std::ofstream file(path);
        file << R"({"version": 1, "entities": [{"id": 0, "parent_ref": null, "components": {}},
                                                 {"id": 5, "parent_ref": null, "components": {}}]})";
    }

    Scene scene;
    {
        const auto loaded = scene.load(path);
        REQUIRE_FALSE(loaded);
        CHECK(loaded.error().code == aurore::core::ErrorCode::Invalid);
    }
    std::filesystem::remove(path);
}

TEST_CASE("Scene::load rejects an out-of-range parent_ref", "[scene]") {
    const auto path = temp_scene_path("malformed_parent_ref");
    {
        std::ofstream file(path);
        file << R"({"version": 1, "entities": [{"id": 0, "parent_ref": 99, "components": {}}]})";
    }

    Scene scene;
    {
        const auto loaded = scene.load(path);
        REQUIRE_FALSE(loaded);
        CHECK(loaded.error().code == aurore::core::ErrorCode::Invalid);
    }
    std::filesystem::remove(path);
}

TEST_CASE("Scene::load rejects an unsupported version", "[scene]") {
    const auto path = temp_scene_path("malformed_version");
    {
        std::ofstream file(path);
        file << R"({"version": 999, "entities": []})";
    }

    Scene scene;
    {
        const auto loaded = scene.load(path);
        REQUIRE_FALSE(loaded);
        CHECK(loaded.error().code == aurore::core::ErrorCode::Unsupported);
    }
    std::filesystem::remove(path);
}

namespace {
std::string name_of(Scene& scene, Entity entity) {
    return scene.registry().has<aurore::ecs::Name>(entity)
               ? scene.registry().get<aurore::ecs::Name>(entity).value
               : std::string("<unnamed>");
}
} // namespace

TEST_CASE(
    "Scene save/load round-trips names, writes the current version and leaves unnamed entities "
    "without a Name key",
    "[scene][name]") {
    const auto path = temp_scene_path("names");

    Scene original;
    const Entity named_root = original.registry().create();
    const Entity unnamed_child = original.registry().create();
    const Entity duplicate_a = original.registry().create();
    original.registry().emplace<Transform>(named_root, Transform{.position = {1.0F, 0.0F, 0.0F}});
    original.registry().emplace<Transform>(unnamed_child,
                                           Transform{.position = {2.0F, 0.0F, 0.0F}});
    original.registry().emplace<Transform>(duplicate_a, Transform{.position = {3.0F, 0.0F, 0.0F}});
    original.set_parent(unnamed_child, named_root);
    original.registry().emplace<aurore::ecs::Name>(named_root, aurore::ecs::Name{.value = "Crate"});
    original.registry().emplace<aurore::ecs::Name>(duplicate_a,
                                                   aurore::ecs::Name{.value = "Crate"});
    REQUIRE(original.save(path));

    {
        std::ifstream file(path);
        const nlohmann::json root = nlohmann::json::parse(file);
        CHECK(root.at("version").get<int>() == aurore::scene_io::kSceneFileVersion);
        std::size_t named = 0;
        for (const auto& entity_json : root.at("entities")) {
            if (entity_json.at("components").contains("Name")) {
                ++named;
            }
        }
        CHECK(named == 2);
    }

    Scene loaded;
    REQUIRE(loaded.load(path));
    std::vector<std::string> names;
    for (auto [entity, transform] : aurore::ecs::View<Transform>(loaded.registry())) {
        (void)transform;
        names.push_back(name_of(loaded, entity));
    }
    std::ranges::sort(names);
    REQUIRE(names.size() == 3);
    CHECK(names[0] == "<unnamed>");
    CHECK(names[1] == "Crate");
    CHECK(names[2] == "Crate"); // duplicates are allowed and stay distinct entities
    std::filesystem::remove(path);
}

TEST_CASE("Scene::load of a version-1 file written before names existed loads unnamed",
          "[scene][name]") {
    const auto path = temp_scene_path("legacy_no_names");
    {
        std::ofstream file(path);
        file << R"({"version": 1, "entities": [
            {"id": 0, "parent_ref": null, "components": {"Transform":
                {"position": [0,0,0], "rotation": [1,0,0,0], "scale": [1,1,1]}}}]})";
    }

    Scene scene;
    REQUIRE(scene.load(path));
    std::size_t count = 0;
    for (auto [entity, transform] : aurore::ecs::View<Transform>(scene.registry())) {
        (void)transform;
        CHECK_FALSE(scene.registry().has<aurore::ecs::Name>(entity));
        ++count;
    }
    CHECK(count == 1);
    std::filesystem::remove(path);
}

TEST_CASE("Scene::load keeps the scene when a Name value is hostile", "[scene][name]") {
    const auto path = temp_scene_path("hostile_name");
    {
        std::ofstream file(path);
        file << R"({"version": 1, "entities": [
            {"id": 0, "parent_ref": null, "components": {"Transform":
                {"position": [5,0,0], "rotation": [1,0,0,0], "scale": [1,1,1]}, "Name": 7}},
            {"id": 1, "parent_ref": 0, "components": {"Transform":
                {"position": [6,0,0], "rotation": [1,0,0,0], "scale": [1,1,1]}, "Name": "ok"}}]})";
    }

    Scene scene;
    REQUIRE(scene.load(path));
    std::size_t named = 0;
    std::size_t total = 0;
    for (auto [entity, transform] : aurore::ecs::View<Transform>(scene.registry())) {
        (void)transform;
        ++total;
        if (scene.registry().has<aurore::ecs::Name>(entity)) {
            ++named;
            CHECK(scene.registry().get<aurore::ecs::Name>(entity).value == "ok");
        }
    }
    CHECK(total == 2);
    CHECK(named == 1);
    std::filesystem::remove(path);
}

TEST_CASE("Scene::load treats ill-formed UTF-8 bytes in a file as a malformed scene file",
          "[scene][name]") {
    // JSON text must be valid UTF-8: the parser rejects the file before any component
    // loader (and so before Name) runs. This is the file-level boundary of "hostile
    // name": values that parse (non-string, blank, control-only, over-long) load
    // unnamed with a warning, ill-formed bytes are an ordinary malformed-file error and
    // leave the scene untouched.
    const auto path = temp_scene_path("ill_formed_utf8_name");
    {
        std::ofstream file(path, std::ios::binary);
        file << R"({"version": 1, "entities": [{"id": 0, "parent_ref": null, "components": {)"
             << R"("Transform": {"position": [0,0,0], "rotation": [1,0,0,0], "scale": [1,1,1]},)"
             << "\"Name\": \"bad\xC3\x28\"}}]}";
    }

    Scene scene;
    {
        const auto loaded = scene.load(path);
        REQUIRE_FALSE(loaded);
        CHECK(loaded.error().code == aurore::core::ErrorCode::Parse);
    }
    std::size_t count = 0;
    for (auto [entity, transform] : aurore::ecs::View<Transform>(scene.registry())) {
        (void)entity;
        (void)transform;
        ++count;
    }
    CHECK(count == 0);
    std::filesystem::remove(path);
}

namespace {
constexpr const char* kTransformJson =
    R"("Transform": {"position": [0,0,0], "rotation": [1,0,0,0], "scale": [1,1,1]})";

std::size_t count_lights(Scene& scene) {
    std::size_t count = 0;
    for (auto [entity, light] : aurore::ecs::View<aurore::world::Light>(scene.registry())) {
        (void)entity;
        (void)light;
        ++count;
    }
    return count;
}
} // namespace

TEST_CASE(
    "Scene save/load round-trips lights with identical parameters, writes the current version and "
    "saves a Light entity by its Transform",
    "[scene][light]") {
    using aurore::world::Light;
    using aurore::world::LightType;
    const auto path = temp_scene_path("lights");

    const Light sun{.type = LightType::Directional,
                    .color = {0.9F, 0.8F, 0.7F},
                    .intensity = 2.5F,
                    .range = 0.0F,
                    .cast_shadows = false};
    const Light lamp{.type = LightType::Point,
                     .color = {0.1F, 0.2F, 0.3F},
                     .intensity = 9.0F,
                     .range = 4.5F,
                     .cast_shadows = false};
    {
        Scene original;
        const Entity sun_entity = original.registry().create();
        const Entity lamp_entity = original.registry().create();
        const Entity no_transform = original.registry().create();
        original.registry().emplace<Transform>(sun_entity,
                                               Transform{.position = {0.0F, 5.0F, 0.0F}});
        original.registry().emplace<Transform>(lamp_entity,
                                               Transform{.position = {1.0F, 2.0F, 3.0F}});
        original.registry().emplace<aurore::ecs::Name>(lamp_entity,
                                                       aurore::ecs::Name{.value = "Lamp"});
        original.set_parent(lamp_entity, sun_entity);
        original.registry().emplace<Light>(sun_entity, sun);
        original.registry().emplace<Light>(lamp_entity, lamp);
        // A light without a Transform is not an enumerated entity (KI-0008): not saved.
        original.registry().emplace<Light>(no_transform, lamp);
        REQUIRE(original.save(path));
    }

    {
        std::ifstream file(path);
        const nlohmann::json root = nlohmann::json::parse(file);
        CHECK(root.at("version").get<int>() == aurore::scene_io::kSceneFileVersion);
        CHECK(root.at("entities").size() == 2);
    }

    Scene loaded;
    REQUIRE(loaded.load(path));
    CHECK(count_lights(loaded) == 2);
    for (auto [entity, light] : aurore::ecs::View<Light>(loaded.registry())) {
        const Light& expected = light.type == LightType::Point ? lamp : sun;
        CHECK(light.type == expected.type);
        CHECK(light.color == expected.color);
        CHECK(light.intensity == expected.intensity);
        CHECK(light.range == expected.range);
        CHECK(light.cast_shadows == expected.cast_shadows);
        // The component sits on the entity that kept its Transform, name and hierarchy.
        REQUIRE(loaded.registry().has<Transform>(entity));
        if (light.type == LightType::Point) {
            CHECK(loaded.registry().get<Transform>(entity).position.z == 3.0F);
            CHECK(name_of(loaded, entity) == "Lamp");
            CHECK(loaded.registry().has<Parent>(entity));
        }
    }
    std::filesystem::remove(path);
}

TEST_CASE("Scene::load of a version-1 file without lights loads unchanged", "[scene][light]") {
    const auto path = temp_scene_path("legacy_no_lights");
    {
        std::ofstream file(path);
        file << R"({"version": 1, "entities": [{"id": 0, "parent_ref": null, "components": {)"
             << kTransformJson << "}}]}";
    }

    Scene scene;
    REQUIRE(scene.load(path));
    CHECK(count_lights(scene) == 0);
    std::size_t entities = 0;
    for (auto [entity, transform] : aurore::ecs::View<Transform>(scene.registry())) {
        (void)entity;
        (void)transform;
        ++entities;
    }
    CHECK(entities == 1);
    std::filesystem::remove(path);
}

TEST_CASE("Scene::load keeps the scene and its other lights when one Light value is unusable",
          "[scene][light]") {
    const auto path = temp_scene_path("hostile_light");
    {
        std::ofstream file(path);
        file << R"({"version": 1, "entities": [)"
             << R"({"id": 0, "parent_ref": null, "components": {)" << kTransformJson
             << R"(, "Light": {"type": "point", "range": -3}}},)"
             << R"({"id": 1, "parent_ref": 0, "components": {)" << kTransformJson
             << R"(, "Light": {"type": "point", "range": 3}}},)"
             << R"({"id": 2, "parent_ref": 0, "components": {)" << kTransformJson
             << R"(, "Light": 7}}]})";
    }

    Scene scene;
    REQUIRE(scene.load(path));
    std::size_t entities = 0;
    for (auto [entity, transform] : aurore::ecs::View<Transform>(scene.registry())) {
        (void)entity;
        (void)transform;
        ++entities;
    }
    CHECK(entities == 3); // the unusable lights did not drop their entities
    REQUIRE(count_lights(scene) == 1);
    for (auto [entity, light] : aurore::ecs::View<aurore::world::Light>(scene.registry())) {
        (void)entity;
        CHECK(light.range == 3.0F);
    }
    std::filesystem::remove(path);
}

namespace {
std::size_t count_material_refs(Scene& scene) {
    std::size_t count = 0;
    for (auto [entity, ref] : aurore::ecs::View<aurore::world::MaterialRef>(scene.registry())) {
        (void)entity;
        (void)ref;
        ++count;
    }
    return count;
}
} // namespace

TEST_CASE("Scene save/load round-trips a MaterialRef with the identical id, writes the current "
          "version and "
          "writes only the id",
          "[scene][material]") {
    using aurore::world::MaterialRef;
    using aurore::world::MeshRenderer;
    const auto path = temp_scene_path("material_ref");
    const aurore::core::AssetId mesh = aurore::core::AssetId::generate();
    const aurore::core::AssetId material = aurore::core::AssetId::generate();
    {
        Scene original;
        const Entity with = original.registry().create();
        const Entity without = original.registry().create();
        original.registry().emplace<Transform>(with, Transform{.position = {1.0F, 0.0F, 0.0F}});
        original.registry().emplace<Transform>(without, Transform{});
        original.registry().emplace<MeshRenderer>(with, MeshRenderer{.mesh = mesh});
        original.registry().emplace<MeshRenderer>(without, MeshRenderer{.mesh = mesh});
        original.registry().emplace<MaterialRef>(with, MaterialRef{.material = material});
        REQUIRE(original.save(path));
    }

    {
        std::ifstream file(path);
        const nlohmann::json root = nlohmann::json::parse(file);
        CHECK(root.at("version").get<int>() == aurore::scene_io::kSceneFileVersion);
        std::size_t with_reference = 0;
        for (const nlohmann::json& entity : root.at("entities")) {
            const nlohmann::json& components = entity.at("components");
            if (components.contains("MaterialRef")) {
                ++with_reference;
                CHECK(components.at("MaterialRef").dump() ==
                      nlohmann::json{{"material", material.to_string()}}.dump());
            }
            // The mesh renderer carries the mesh and its sub-mesh only, never a material.
            CHECK(components.at("MeshRenderer").size() == 2);
        }
        CHECK(with_reference == 1);
    }

    Scene loaded;
    REQUIRE(loaded.load(path));
    REQUIRE(count_material_refs(loaded) == 1);
    for (auto [entity, ref] : aurore::ecs::View<MaterialRef>(loaded.registry())) {
        CHECK(ref.material == material);
        REQUIRE(loaded.registry().has<MeshRenderer>(entity));
        CHECK(loaded.registry().get<MeshRenderer>(entity).mesh == mesh);
        CHECK(loaded.registry().get<Transform>(entity).position.x == 1.0F);
    }
    std::filesystem::remove(path);
}

TEST_CASE("Scene::load of a version-1 file without MaterialRef and with an unknown component "
          "loads unchanged",
          "[scene][material]") {
    const auto path = temp_scene_path("legacy_no_material");
    {
        std::ofstream file(path);
        file << R"({"version": 1, "entities": [{"id": 0, "parent_ref": null, "components": {)"
             << kTransformJson << R"(, "FutureComponent": {"x": 1}}}]})";
    }

    Scene scene;
    REQUIRE(scene.load(path));
    CHECK(count_material_refs(scene) == 0);
    std::size_t entities = 0;
    for (auto [entity, transform] : aurore::ecs::View<Transform>(scene.registry())) {
        (void)entity;
        (void)transform;
        ++entities;
    }
    CHECK(entities == 1);
    std::filesystem::remove(path);
}

TEST_CASE("Scene::load keeps every entity and the usable references when a MaterialRef value is "
          "unusable",
          "[scene][material]") {
    const auto path = temp_scene_path("hostile_material");
    const aurore::core::AssetId good = aurore::core::AssetId::generate();
    {
        std::ofstream file(path);
        file << R"({"version": 1, "entities": [)"
             << R"({"id": 0, "parent_ref": null, "components": {)" << kTransformJson
             << R"(, "MaterialRef": {"material": "nope"}}},)"
             << R"({"id": 1, "parent_ref": 0, "components": {)" << kTransformJson
             << R"(, "MaterialRef": {"material": ")" << good.to_string() << R"("}}},)"
             << R"({"id": 2, "parent_ref": 0, "components": {)" << kTransformJson
             << R"(, "MaterialRef": {"material": null}}},)"
             << R"({"id": 3, "parent_ref": 0, "components": {)" << kTransformJson
             << R"(, "MaterialRef": 7}}]})";
    }

    Scene scene;
    REQUIRE(scene.load(path));
    std::size_t entities = 0;
    for (auto [entity, transform] : aurore::ecs::View<Transform>(scene.registry())) {
        (void)entity;
        (void)transform;
        ++entities;
    }
    CHECK(entities == 4); // the unusable references did not drop their entities
    REQUIRE(count_material_refs(scene) == 1);
    for (auto [entity, ref] : aurore::ecs::View<aurore::world::MaterialRef>(scene.registry())) {
        (void)entity;
        CHECK(ref.material == good);
    }
    std::filesystem::remove(path);
}

namespace {

nlohmann::json read_json(const std::filesystem::path& path) {
    std::ifstream file(path);
    return nlohmann::json::parse(file);
}

void write_scene_file(const std::filesystem::path& path, const nlohmann::json& root) {
    std::ofstream file(path);
    file << root.dump(2);
}

// A minimal valid version 2 scene file with one entity and the given extra root members.
nlohmann::json scene_with(nlohmann::json extra = nlohmann::json::object()) {
    nlohmann::json root = {
        {"version", 2},
        {"entities", nlohmann::json::array({{{"id", 0},
                                             {"parent_ref", nullptr},
                                             {"components",
                                              {{"Transform",
                                                {{"position", {1.0, 2.0, 3.0}},
                                                 {"rotation", {1.0, 0.0, 0.0, 0.0}},
                                                 {"scale", {1.0, 1.0, 1.0}}}}}}}})}};
    for (auto it = extra.begin(); it != extra.end(); ++it) {
        root[it.key()] = it.value();
    }
    return root;
}

std::size_t entity_count(Scene& scene) {
    std::size_t count = 0;
    for (auto [entity, transform] : aurore::ecs::View<Transform>(scene.registry())) {
        (void)entity;
        (void)transform;
        ++count;
    }
    return count;
}

} // namespace

TEST_CASE("Scene GUIDs preserve all 64 bits and resolve hierarchy across different handles",
          "[scene][guid]") {
    const auto& directory = aurore::test::process_scratch_root();
    std::filesystem::create_directories(directory);
    const auto path = directory / "guids.json";
    constexpr EntityGuid parent_guid{0xfedcba9876543210ULL};
    constexpr EntityGuid child_guid{1};
    Scene original;
    const Entity parent = original.registry().create(parent_guid);
    const Entity child = original.registry().create(child_guid);
    original.registry().emplace<Transform>(child);
    original.registry().emplace<Transform>(parent);
    original.set_parent(child, parent);
    REQUIRE(original.save(path));

    const auto saved = read_json(path);
    const auto& entities = saved.at("entities");
    REQUIRE(entities.size() == 2);
    CHECK(entities.at(0).at("guid") == "0000000000000001");
    CHECK(entities.at(0).at("parent_ref") == 1);
    CHECK(entities.at(1).at("guid") == "fedcba9876543210");

    Scene loaded;
    auto& registry = loaded.registry();
    // Reserve slots so neither the file-local IDs nor the old handles identify the new entities.
    static_cast<void>(registry.create(EntityGuid{2}));
    static_cast<void>(registry.create(EntityGuid{3}));
    REQUIRE(loaded.load(path));
    const Entity restored_parent = registry.find(parent_guid);
    const Entity restored_child = registry.find(child_guid);
    REQUIRE(registry.valid(restored_parent));
    REQUIRE(registry.valid(restored_child));
    CHECK(registry.get<EntityGuid>(restored_parent) == parent_guid);
    CHECK(registry.get<EntityGuid>(restored_child) == child_guid);
    REQUIRE(registry.has<Parent>(restored_child));
    CHECK(registry.get<Parent>(restored_child).parent == restored_parent);
    REQUIRE(loaded.save(path));
    CHECK(read_json(path) == saved);
}

TEST_CASE("Scene rejects missing, malformed, duplicate or already live GUIDs before mutation",
          "[scene][guid]") {
    const auto& directory = aurore::test::process_scratch_root();
    std::filesystem::create_directories(directory);
    const auto path = directory / "invalid_guids.json";
    Scene scene;
    auto& registry = scene.registry();
    constexpr EntityGuid occupied{2};
    const Entity existing = registry.create(occupied);
    scene.set_exposure({.ev100 = 10.0F});

    auto document = scene_with({{"version", 6}, {"exposure", {{"ev100", 14.0}}}});
    auto& entities = document.at("entities");
    auto second = entities.at(0);
    second["id"] = 1;
    entities.at(0)["guid"] = "0000000000000001";
    const auto check_rejection = [&] {
        write_scene_file(path, document);
        {
            const auto loaded = scene.load(path);
            REQUIRE_FALSE(loaded);
            CHECK(loaded.error().code == aurore::core::ErrorCode::Invalid);
        }
        CHECK(scene.exposure() == ExposureSettings{.ev100 = 10.0F});
        CHECK(registry.find(occupied) == existing);
        CHECK(registry.find(EntityGuid{1}) == aurore::ecs::kNullEntity);
        CHECK(registry.pool_for<EntityGuid>().size() == 1);
    };
    entities.push_back(second);
    check_rejection(); // missing
    const std::vector<nlohmann::json> invalid = {nullptr,
                                                 true,
                                                 3,
                                                 3.5,
                                                 "",
                                                 "0000000000000000",
                                                 "0000000000000001",
                                                 "0000000000000002",
                                                 "000000000000000",
                                                 "00000000000000003",
                                                 "ABCDEF0123456789",
                                                 "000000000000000z",
                                                 "-000000000000003",
                                                 " 000000000000003",
                                                 "0x00000000000003"};
    for (const auto& guid : invalid) {
        CAPTURE(guid.dump());
        entities.at(1)["guid"] = guid;
        check_rejection();
    }
}

TEST_CASE("Scene save/load round-trips the environment with the identical id and writes the "
          "current version",
          "[scene][environment]") {
    const aurore::core::AssetId sky = aurore::core::AssetId::generate();
    Scene original;
    original.registry().emplace<Transform>(original.registry().create(), Transform{});
    original.set_environment(EnvironmentSettings{
        .asset = sky, .intensity = 2.5F, .yaw_degrees = -37.5F, .visible = true});

    const auto path = temp_scene_path("environment_round_trip");
    REQUIRE(original.save(path));
    const nlohmann::json written = read_json(path);
    CHECK(written.at("version") == aurore::scene_io::kSceneFileVersion);
    REQUIRE(written.contains("environment"));
    CHECK(written.at("environment").at("asset") == sky.to_string());
    CHECK(written.at("environment").at("visible") == true);

    Scene loaded;
    REQUIRE(loaded.load(path));
    std::filesystem::remove(path);
    REQUIRE(loaded.environment().has_value());
    CHECK(loaded.environment()->asset == sky);
    CHECK(loaded.environment()->intensity == 2.5F);
    CHECK(loaded.environment()->yaw_degrees == -37.5F);
    CHECK(loaded.environment()->visible);
    CHECK(entity_count(loaded) == 1);
}

TEST_CASE("the environment floats survive the file bit for bit", "[scene][environment]") {
    // Written as doubles, read back as floats: values that are not exactly representable in
    // decimal must come back identical, or an undo after a reload would no longer match.
    Scene original;
    original.set_environment(EnvironmentSettings{.asset = aurore::core::AssetId::generate(),
                                                 .intensity = 0.1F,
                                                 .yaw_degrees = 123.456F,
                                                 .visible = false});
    const auto path = temp_scene_path("environment_float_bits");
    REQUIRE(original.save(path));
    Scene loaded;
    REQUIRE(loaded.load(path));
    std::filesystem::remove(path);
    CHECK(loaded.environment() == original.environment());
}

TEST_CASE("a scene without an environment saves without the key and an old file loads unchanged",
          "[scene][environment]") {
    Scene original;
    original.registry().emplace<Transform>(original.registry().create(), Transform{});
    const auto path = temp_scene_path("environment_absent");
    REQUIRE(original.save(path));
    CHECK_FALSE(read_json(path).contains("environment"));
    std::filesystem::remove(path);

    // A file written before the skylight (no key) loads with no environment, and loading it into
    // a scene that has one clears it (load replaces the environment).
    write_scene_file(path, scene_with());
    Scene scene;
    scene.set_environment(EnvironmentSettings{.asset = aurore::core::AssetId::generate()});
    REQUIRE(scene.load(path));
    std::filesystem::remove(path);
    CHECK_FALSE(scene.environment().has_value());
    CHECK(entity_count(scene) == 1);
}

TEST_CASE("Scene::load keeps the scene and clears a malformed environment",
          "[scene][environment]") {
    const std::string id = aurore::core::AssetId::generate().to_string();
    const std::string null_id = "00000000-0000-0000-0000-000000000000";
    const std::vector<nlohmann::json> malformed = {
        "a string",
        42,
        nlohmann::json::array(),
        nlohmann::json::object(),
        {{"asset", 7}},
        {{"asset", "not-an-id"}},
        {{"asset", null_id}},
        {{"asset", id}, {"intensity", "bright"}},
        {{"asset", id}, {"intensity", -1.0}},
        {{"asset", id}, {"yaw_degrees", "north"}},
        {{"asset", id}, {"yaw_degrees", nullptr}},
        {{"asset", id}, {"visible", 1}},
    };
    for (const nlohmann::json& value : malformed) {
        CAPTURE(value.dump());
        const auto path = temp_scene_path("environment_malformed");
        write_scene_file(path, scene_with({{"environment", value}}));
        Scene scene;
        CHECK(scene.load(path));
        std::filesystem::remove(path);
        CHECK_FALSE(scene.environment().has_value());
        CHECK(entity_count(scene) == 1);
    }
}

TEST_CASE("Scene::load fills defaults for the optional environment members",
          "[scene][environment]") {
    const aurore::core::AssetId sky = aurore::core::AssetId::generate();
    const auto path = temp_scene_path("environment_defaults");
    write_scene_file(path, scene_with({{"environment", {{"asset", sky.to_string()}}}}));
    Scene scene;
    REQUIRE(scene.load(path));
    std::filesystem::remove(path);
    REQUIRE(scene.environment().has_value());
    CHECK(scene.environment() ==
          EnvironmentSettings{.asset = sky,
                              .intensity =
                                  aurore::core::kRelativeIntensityScale, // ADR-0033 section 5
                              .yaw_degrees = 0.0F,
                              .visible = false});
}

TEST_CASE("an environment whose asset resolves to nothing is kept and re-saved verbatim",
          "[scene][environment]") {
    // The scene layer only holds the id: a stale, wrong-kind or deleted asset is the editor's to
    // report, and a load followed by a save must not drop it.
    const aurore::core::AssetId stale = aurore::core::AssetId::generate();
    const auto first = temp_scene_path("environment_stale_a");
    const auto second = temp_scene_path("environment_stale_b");
    write_scene_file(first, scene_with({{"environment",
                                         {{"asset", stale.to_string()},
                                          {"intensity", 0.25},
                                          {"yaw_degrees", 270.0},
                                          {"visible", true}}}}));
    Scene scene;
    REQUIRE(scene.load(first));
    REQUIRE(scene.save(second));
    const nlohmann::json resaved = read_json(second);
    std::filesystem::remove(first);
    std::filesystem::remove(second);
    REQUIRE(resaved.contains("environment"));
    CHECK(resaved.at("environment").at("asset") == stale.to_string());
    CHECK(resaved.at("environment").at("intensity") == 0.25);
    CHECK(resaved.at("environment").at("yaw_degrees") == 270.0);
    CHECK(resaved.at("environment").at("visible") == true);
}

TEST_CASE("Scene::load ignores unknown root keys, the tolerance an older reader relies on",
          "[scene][environment]") {
    // The previous format reader meets the new `environment` key as an unknown root member: this
    // pins that the loader skips root keys it does not know instead of rejecting the file, so
    // such a scene opens (without the environment) and a re-save drops the key (ADR-0023
    // section 6).
    const auto path = temp_scene_path("environment_unknown_root");
    write_scene_file(path, scene_with({{"future_setting", {{"anything", {1, 2, 3}}}}}));
    Scene scene;
    CHECK(scene.load(path));
    CHECK(entity_count(scene) == 1);
    CHECK_FALSE(scene.environment().has_value());
    const auto resaved = temp_scene_path("environment_unknown_root_resaved");
    REQUIRE(scene.save(resaved));
    CHECK_FALSE(read_json(resaved).contains("future_setting"));
    std::filesystem::remove(path);
    std::filesystem::remove(resaved);
}

// ADR-0025 section 2 (0026:T002a): RigidBody and Collider persist with the scene at version 1.
namespace {
template <typename T> std::size_t count_of(Scene& scene) {
    std::size_t count = 0;
    for (auto [entity, component] : aurore::ecs::View<T>(scene.registry())) {
        (void)entity;
        (void)component;
        ++count;
    }
    return count;
}

Entity find_named(Scene& scene, const std::string& name) {
    for (auto [entity, transform] : aurore::ecs::View<Transform>(scene.registry())) {
        (void)transform;
        if (name_of(scene, entity) == name) {
            return entity;
        }
    }
    return aurore::ecs::kNullEntity;
}
} // namespace

TEST_CASE(
    "Scene save/load round-trips rigid bodies and colliders exactly and writes the current version",
    "[scene][physics]") {
    using aurore::physics::BoxShape;
    using aurore::physics::MotionType;
    using aurore::physics::SphereShape;
    using aurore::world::Collider;
    using aurore::world::RigidBody;
    const auto path = temp_scene_path("physics");
    const auto resaved = temp_scene_path("physics_resaved");

    const RigidBody crate_body{.motion_type = MotionType::Dynamic,
                               .mass = 1.0F / 3.0F,
                               .friction = 0.7F,
                               .restitution = 0.1F};
    const Collider crate_collider{.center = {0.0F, 0.35F, -0.1F},
                                  .shape = BoxShape{.half_extents = {0.3F, 0.35F, 1.0F / 7.0F}}};
    const Collider ball_collider{.center = {0.0F, 0.0F, 0.0F},
                                 .shape = SphereShape{.radius = 0.25F}};
    {
        Scene original;
        auto& registry = original.registry();
        const Entity crate = registry.create();
        const Entity ball = registry.create();
        const Entity body_only = registry.create();
        const Entity child = registry.create();
        for (const Entity e : {crate, ball, body_only, child}) {
            registry.emplace<Transform>(e, Transform{.position = {1.0F, 2.0F, 3.0F}});
        }
        registry.emplace<aurore::ecs::Name>(crate, aurore::ecs::Name{.value = "Crate"});
        registry.emplace<aurore::ecs::Name>(ball, aurore::ecs::Name{.value = "Ball"});
        registry.emplace<aurore::ecs::Name>(body_only, aurore::ecs::Name{.value = "BodyOnly"});
        registry.emplace<aurore::ecs::Name>(child, aurore::ecs::Name{.value = "Child"});
        registry.emplace<RigidBody>(crate, crate_body);
        registry.emplace<Collider>(crate, crate_collider);
        registry.emplace<Collider>(ball, ball_collider); // a collider alone is kept as authored
        registry.emplace<RigidBody>(body_only, RigidBody{.motion_type = MotionType::Kinematic});
        // Physics data on a child is saved as authored; eligibility is not a save concern.
        original.set_parent(child, crate);
        registry.emplace<RigidBody>(child, RigidBody{});
        registry.emplace<Collider>(child, Collider{});
        // Physics data on an entity without a Transform is not enumerated (KI-0008): not saved.
        const Entity no_transform = registry.create();
        registry.emplace<RigidBody>(no_transform, crate_body);
        registry.emplace<Collider>(no_transform, crate_collider);
        REQUIRE(original.save(path));
    }

    const nlohmann::json file = read_json(path);
    CHECK(file.at("version").get<int>() == aurore::scene_io::kSceneFileVersion);
    CHECK(file.at("entities").size() == 4);
    // No runtime body id is ever written: the entries hold exactly their documented keys.
    for (const auto& entity : file.at("entities")) {
        const auto& components = entity.at("components");
        if (components.contains("RigidBody")) {
            CHECK(components.at("RigidBody").size() == 4);
        }
        if (components.contains("Collider")) {
            CHECK(components.at("Collider").size() == 3);
        }
    }

    Scene loaded;
    REQUIRE(loaded.load(path));
    CHECK(count_of<RigidBody>(loaded) == 3);
    CHECK(count_of<Collider>(loaded) == 3);
    auto& registry = loaded.registry();
    const Entity crate = find_named(loaded, "Crate");
    const Entity ball = find_named(loaded, "Ball");
    const Entity body_only = find_named(loaded, "BodyOnly");
    const Entity child = find_named(loaded, "Child");
    REQUIRE(registry.valid(crate));
    REQUIRE(registry.valid(ball));
    REQUIRE(registry.valid(body_only));
    REQUIRE(registry.valid(child));

    REQUIRE(registry.has<RigidBody>(crate));
    const RigidBody& body = registry.get<RigidBody>(crate);
    CHECK(body.motion_type == crate_body.motion_type);
    CHECK(body.mass == crate_body.mass);
    CHECK(body.friction == crate_body.friction);
    CHECK(body.restitution == crate_body.restitution);
    REQUIRE(registry.has<Collider>(crate));
    CHECK(registry.get<Collider>(crate) == crate_collider);
    CHECK_FALSE(registry.has<RigidBody>(ball));
    REQUIRE(registry.has<Collider>(ball));
    CHECK(registry.get<Collider>(ball) == ball_collider);
    REQUIRE(registry.has<RigidBody>(body_only));
    CHECK(registry.get<RigidBody>(body_only).motion_type == MotionType::Kinematic);
    CHECK_FALSE(registry.has<Collider>(body_only));
    CHECK(registry.has<Parent>(child));
    CHECK(registry.has<RigidBody>(child));
    CHECK(registry.has<Collider>(child));

    // A second save writes the same physics entries: nothing drifts across a reload.
    REQUIRE(loaded.save(resaved));
    const nlohmann::json second = read_json(resaved);
    REQUIRE(second.at("entities").size() == file.at("entities").size());
    // Matched by name, not by array position, so the check does not depend on pool order.
    const auto components_named = [](const nlohmann::json& scene_file, const std::string& name) {
        for (const auto& entity : scene_file.at("entities")) {
            if (entity.at("components").value("Name", std::string()) == name) {
                return entity.at("components");
            }
        }
        return nlohmann::json();
    };
    for (const char* name : {"Crate", "Ball", "BodyOnly", "Child"}) {
        INFO(name);
        const nlohmann::json before = components_named(file, name);
        const nlohmann::json after = components_named(second, name);
        REQUIRE(before.is_object());
        REQUIRE(after.is_object());
        CHECK(before.value("RigidBody", nlohmann::json()) ==
              after.value("RigidBody", nlohmann::json()));
        CHECK(before.value("Collider", nlohmann::json()) ==
              after.value("Collider", nlohmann::json()));
    }
    std::filesystem::remove(path);
    std::filesystem::remove(resaved);
}

TEST_CASE("Scene::load of a version-1 file without physics entries loads unchanged",
          "[scene][physics]") {
    const auto path = temp_scene_path("legacy_no_physics");
    write_scene_file(path, scene_with());
    Scene scene;
    REQUIRE(scene.load(path));
    CHECK(entity_count(scene) == 1);
    CHECK(count_of<aurore::world::RigidBody>(scene) == 0);
    CHECK(count_of<aurore::world::Collider>(scene) == 0);
    // Re-saving adds no physics key to an entity that has none.
    const auto resaved = temp_scene_path("legacy_no_physics_resaved");
    REQUIRE(scene.save(resaved));
    const nlohmann::json resaved_file = read_json(resaved);
    const auto& components = resaved_file.at("entities")[0].at("components");
    CHECK_FALSE(components.contains("RigidBody"));
    CHECK_FALSE(components.contains("Collider"));
    std::filesystem::remove(path);
    std::filesystem::remove(resaved);
}

TEST_CASE("Scene::load keeps every entity and the usable physics when one value is unusable",
          "[scene][physics]") {
    const auto path = temp_scene_path("hostile_physics");
    {
        std::ofstream file(path);
        file << R"({"version": 1, "entities": [)"
             << R"({"id": 0, "parent_ref": null, "components": {)" << kTransformJson
             << R"(, "RigidBody": {"motion_type": "dynamic", "mass": 0},)"
             << R"( "Collider": {"shape": "box", "half_extents": [1, 1, 1]}}},)"
             << R"({"id": 1, "parent_ref": null, "components": {)" << kTransformJson
             << R"(, "RigidBody": {"motion_type": "static"},)"
             << R"( "Collider": {"shape": "sphere", "radius": -2}}},)"
             << R"({"id": 2, "parent_ref": null, "components": {)" << kTransformJson
             << R"(, "RigidBody": 7, "Collider": "box"}},)"
             << R"({"id": 3, "parent_ref": null, "components": {)" << kTransformJson
             << R"(, "RigidBody": {"motion_type": "dynamic", "mass": 2},)"
             << R"( "Collider": {"shape": "sphere", "radius": 0.5}}}]})";
    }

    Scene scene;
    REQUIRE(scene.load(path));
    CHECK(entity_count(scene) == 4); // no unusable value drops its entity
    // Entity 0 keeps its collider, entity 1 its body, entity 3 both; the rest are dropped.
    CHECK(count_of<aurore::world::RigidBody>(scene) == 2);
    CHECK(count_of<aurore::world::Collider>(scene) == 2);
    std::size_t complete = 0;
    for (auto [entity, body] : aurore::ecs::View<aurore::world::RigidBody>(scene.registry())) {
        if (scene.registry().has<aurore::world::Collider>(entity)) {
            ++complete;
            CHECK(body.mass == 2.0F);
        }
    }
    CHECK(complete == 1);
    std::filesystem::remove(path);
}
