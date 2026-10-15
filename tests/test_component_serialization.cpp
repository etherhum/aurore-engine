#include <aurore/assets/asset_id.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/scene/component_serialization.hpp>

#include <catch2/catch_test_macros.hpp>
#include <glm/gtc/quaternion.hpp>

using namespace aurore::scene;
using aurore::ecs::MeshRenderer;
using aurore::ecs::Transform;

TEST_CASE("Transform to_json/from_json round-trip preserves values", "[scene]") {
    Transform original{};
    original.position = {1.5F, -2.0F, 3.25F};
    original.rotation = glm::angleAxis(glm::radians(45.0F), aurore::core::Vec3{0.0F, 1.0F, 0.0F});
    original.scale = {2.0F, 1.0F, 0.5F};

    nlohmann::json j;
    aurore::ecs::to_json(j, original);

    Transform round_tripped{};
    aurore::ecs::from_json(j, round_tripped);

    CHECK(round_tripped.position.x == original.position.x);
    CHECK(round_tripped.position.y == original.position.y);
    CHECK(round_tripped.position.z == original.position.z);
    CHECK(round_tripped.rotation.w == original.rotation.w);
    CHECK(round_tripped.rotation.x == original.rotation.x);
    CHECK(round_tripped.rotation.y == original.rotation.y);
    CHECK(round_tripped.rotation.z == original.rotation.z);
    CHECK(round_tripped.scale.x == original.scale.x);
    CHECK(round_tripped.scale.y == original.scale.y);
    CHECK(round_tripped.scale.z == original.scale.z);
}

// spec 0014-asset-pipeline-foundation T008 - closes M11/M13's
// previously-documented gap: MeshRenderer now IS serializable.
TEST_CASE("MeshRenderer to_json/from_json round-trip preserves mesh/first_index, not material",
          "[scene]") {
    MeshRenderer original{};
    original.mesh = aurore::assets::AssetId::generate();
    original.first_index = 12;
    original.material = reinterpret_cast<aurore::materials::MaterialInstance*>(0x1234);

    nlohmann::json j;
    aurore::ecs::to_json(j, original);

    MeshRenderer round_tripped{};
    aurore::ecs::from_json(j, round_tripped);

    CHECK(round_tripped.mesh == original.mesh);
    CHECK(round_tripped.first_index == original.first_index);
    // material is never serialized (spec.md's non-goal) - always
    // nullptr after a load, regardless of what was saved.
    CHECK(round_tripped.material == nullptr);
}

TEST_CASE("component_registry contains Transform, MeshRenderer and the optional Name", "[scene]") {
    const auto& registry = component_registry();
    REQUIRE(registry.size() == 3);
    CHECK(registry[0].name == "Transform");
    CHECK(registry[1].name == "MeshRenderer");
    CHECK(registry[2].name == "Name");
}

TEST_CASE("component_registry's Transform save/load round-trips through a live Registry",
          "[scene]") {
    aurore::ecs::Registry registry;
    aurore::ecs::Entity e = registry.create();
    Transform t{};
    t.position = {7.0F, 8.0F, 9.0F};
    registry.emplace<Transform>(e, t);

    const auto& entry = component_registry()[0];
    const nlohmann::json saved = entry.save(registry, e);

    aurore::ecs::Entity e2 = registry.create();
    entry.load(registry, e2, saved);

    REQUIRE(registry.has<Transform>(e2));
    CHECK(registry.get<Transform>(e2).position.x == 7.0F);
    CHECK(registry.get<Transform>(e2).position.y == 8.0F);
    CHECK(registry.get<Transform>(e2).position.z == 9.0F);
}

TEST_CASE("component_registry's MeshRenderer save/load round-trips through a live Registry",
          "[scene]") {
    aurore::ecs::Registry registry;
    aurore::ecs::Entity e = registry.create();
    MeshRenderer mr{};
    mr.mesh = aurore::assets::AssetId::generate();
    mr.first_index = 6;
    registry.emplace<MeshRenderer>(e, mr);

    const auto& entry = component_registry()[1];
    const nlohmann::json saved = entry.save(registry, e);

    aurore::ecs::Entity e2 = registry.create();
    entry.load(registry, e2, saved);

    REQUIRE(registry.has<MeshRenderer>(e2));
    CHECK(registry.get<MeshRenderer>(e2).mesh == mr.mesh);
    CHECK(registry.get<MeshRenderer>(e2).first_index == 6);
}

namespace {
const ComponentTypeEntry& name_entry() {
    return component_registry()[2];
}
} // namespace

TEST_CASE("component_registry's Name save/load round-trips through a live Registry",
          "[scene][name]") {
    aurore::ecs::Registry registry;
    const aurore::ecs::Entity e = registry.create();
    registry.emplace<aurore::ecs::Name>(e, aurore::ecs::Name{.value = "Crate"});

    const ComponentTypeEntry& entry = name_entry();
    REQUIRE(entry.has(registry, e));
    const nlohmann::json saved = entry.save(registry, e);
    CHECK(saved.is_string());
    CHECK(saved.get<std::string>() == "Crate");

    const aurore::ecs::Entity e2 = registry.create();
    CHECK_FALSE(entry.has(registry, e2));
    entry.load(registry, e2, saved);
    REQUIRE(registry.has<aurore::ecs::Name>(e2));
    CHECK(registry.get<aurore::ecs::Name>(e2).value == "Crate");
}

TEST_CASE("component_registry's Name load normalizes and never throws on hostile values",
          "[scene][name]") {
    aurore::ecs::Registry registry;
    const ComponentTypeEntry& entry = name_entry();

    SECTION("over-long and padded text is normalized") {
        const aurore::ecs::Entity e = registry.create();
        entry.load(registry, e, nlohmann::json("  " + std::string(100, 'n') + "  "));
        REQUIRE(registry.has<aurore::ecs::Name>(e));
        CHECK(registry.get<aurore::ecs::Name>(e).value ==
              std::string(aurore::ecs::kMaxNameBytes, 'n'));
    }
    SECTION("non-string values leave the entity unnamed") {
        for (const nlohmann::json& hostile :
             {nlohmann::json(42), nlohmann::json(nullptr), nlohmann::json::object(),
              nlohmann::json::array({"x"}), nlohmann::json(true)}) {
            const aurore::ecs::Entity e = registry.create();
            CHECK_NOTHROW(entry.load(registry, e, hostile));
            CHECK_FALSE(registry.has<aurore::ecs::Name>(e));
        }
    }
    SECTION("empty, blank and ill-formed strings leave the entity unnamed") {
        for (const std::string& hostile :
             {std::string(), std::string("   "), std::string("\xFF")}) {
            const aurore::ecs::Entity e = registry.create();
            CHECK_NOTHROW(entry.load(registry, e, nlohmann::json(hostile)));
            CHECK_FALSE(registry.has<aurore::ecs::Name>(e));
        }
    }
}

TEST_CASE("component_registry's Name save never emits text the loader would reject",
          "[scene][name]") {
    aurore::ecs::Registry registry;
    const aurore::ecs::Entity e = registry.create();
    // A writer that bypassed normalize_name stored ill-formed UTF-8: saving must not
    // produce a value that makes JSON serialization throw.
    registry.emplace<aurore::ecs::Name>(e, aurore::ecs::Name{.value = "\xFF"});

    const nlohmann::json saved = name_entry().save(registry, e);
    CHECK_NOTHROW(saved.dump());
    CHECK(saved.get<std::string>().empty());
}
