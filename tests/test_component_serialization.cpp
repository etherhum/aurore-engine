#include <aurore/assets/asset_id.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/scene/component_serialization.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <glm/gtc/quaternion.hpp>
#include <limits>
#include <string>
#include <vector>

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
TEST_CASE("MeshRenderer to_json/from_json round-trip preserves mesh and first_index", "[scene]") {
    MeshRenderer original{};
    original.mesh = aurore::assets::AssetId::generate();
    original.first_index = 12;

    nlohmann::json j;
    aurore::ecs::to_json(j, original);
    // Only the two documented keys: no runtime pointer or material of any kind is written.
    CHECK(j.size() == 2);

    MeshRenderer round_tripped{};
    aurore::ecs::from_json(j, round_tripped);

    CHECK(round_tripped.mesh == original.mesh);
    CHECK(round_tripped.first_index == original.first_index);
}

TEST_CASE("component_registry has the five entries in the documented order", "[scene]") {
    const auto& registry = component_registry();
    REQUIRE(registry.size() == 5);
    CHECK(registry[0].name == "Transform");
    CHECK(registry[1].name == "MeshRenderer");
    CHECK(registry[2].name == "Name");
    CHECK(registry[3].name == "Light");
    CHECK(registry[4].name == "MaterialRef");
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

namespace {
const ComponentTypeEntry& light_entry() {
    return component_registry()[3];
}

// Loads `value` through the registry entry and reports whether the entity got a Light.
bool loads_a_light(const nlohmann::json& value, aurore::ecs::Light* out = nullptr) {
    aurore::ecs::Registry registry;
    const aurore::ecs::Entity e = registry.create();
    light_entry().load(registry, e, value);
    if (!registry.has<aurore::ecs::Light>(e)) {
        return false;
    }
    if (out != nullptr) {
        *out = registry.get<aurore::ecs::Light>(e);
    }
    return true;
}
} // namespace

TEST_CASE("component_registry's Light save/load round-trips every parameter exactly",
          "[scene][light]") {
    using aurore::ecs::Light;
    using aurore::ecs::LightType;

    const Light sun{.type = LightType::Directional,
                    .color = {0.25F, 0.5F, 1.5F},
                    .intensity = 3.75F,
                    .range = 0.0F,
                    .cast_shadows = false};
    const Light lamp{.type = LightType::Point,
                     .color = {1.0F, 0.125F, 0.0F},
                     .intensity = 12.5F,
                     .range = 7.0F,
                     .cast_shadows = true};

    for (const Light& original : {sun, lamp}) {
        aurore::ecs::Registry registry;
        const aurore::ecs::Entity e = registry.create();
        registry.emplace<Light>(e, original);
        REQUIRE(light_entry().has(registry, e));

        const nlohmann::json saved = light_entry().save(registry, e);
        CHECK(saved.at("type").get<std::string>() ==
              (original.type == LightType::Point ? "point" : "directional"));

        Light loaded;
        // Through the text form a file takes, not just the in-memory json value.
        REQUIRE(loads_a_light(nlohmann::json::parse(saved.dump()), &loaded));
        CHECK(loaded.type == original.type);
        CHECK(loaded.color == original.color);
        CHECK(loaded.intensity == original.intensity);
        CHECK(loaded.range == original.range);
        CHECK(loaded.cast_shadows == original.cast_shadows);
    }
}

TEST_CASE("a Light entry with missing keys takes the type's defaults", "[scene][light]") {
    using aurore::ecs::default_light;
    using aurore::ecs::Light;
    using aurore::ecs::LightType;

    Light loaded;
    REQUIRE(loads_a_light(nlohmann::json::object(), &loaded));
    CHECK(loaded.type == LightType::Directional);
    CHECK(loaded.color == default_light(LightType::Directional).color);
    CHECK(loaded.intensity == default_light(LightType::Directional).intensity);
    CHECK(loaded.cast_shadows == default_light(LightType::Directional).cast_shadows);

    REQUIRE(loads_a_light(nlohmann::json{{"type", "point"}}, &loaded));
    CHECK(loaded.type == LightType::Point);
    CHECK(loaded.color == default_light(LightType::Point).color);
    CHECK(loaded.color != default_light(LightType::Directional).color);
    CHECK(loaded.intensity == default_light(LightType::Point).intensity);
    CHECK(loaded.range == default_light(LightType::Point).range);
    CHECK(loaded.range > 0.0F);
    CHECK(loaded.cast_shadows == default_light(LightType::Point).cast_shadows);
    CHECK_FALSE(loaded.cast_shadows);

    // A given key wins over the default; the others still default.
    REQUIRE(loads_a_light(nlohmann::json{{"type", "point"}, {"range", 5}}, &loaded));
    CHECK(loaded.range == 5.0F);
    CHECK(loaded.intensity == default_light(LightType::Point).intensity);
}

TEST_CASE("a Light entry with an unusable value loads no component and never throws",
          "[scene][light]") {
    const double inf = std::numeric_limits<double>::infinity();
    const std::vector<nlohmann::json> hostile = {
        nlohmann::json(7),
        nlohmann::json(nullptr),
        nlohmann::json("point"),
        nlohmann::json::array({1, 2, 3}),
        nlohmann::json{{"type", "spot"}},
        nlohmann::json{{"type", "Point"}},
        nlohmann::json{{"type", 1}},
        nlohmann::json{{"color", {1, 2}}},
        nlohmann::json{{"color", {1, 2, 3, 4}}},
        nlohmann::json{{"color", "white"}},
        nlohmann::json{{"color", {1, "x", 3}}},
        nlohmann::json{{"color", {1, -0.5, 3}}},
        nlohmann::json{{"color", {1, inf, 3}}},
        nlohmann::json{{"color", {1, 2, 1e300}}}, // finite as a double, infinite as a float
        nlohmann::json{{"intensity", -1}},
        nlohmann::json{{"intensity", "bright"}},
        nlohmann::json{{"intensity", std::numeric_limits<double>::quiet_NaN()}},
        nlohmann::json{{"intensity", inf}},
        nlohmann::json{{"range", std::numeric_limits<double>::infinity()}},
        nlohmann::json{{"range", "far"}},
        nlohmann::json{{"type", "point"}, {"range", 0}},
        nlohmann::json{{"type", "point"}, {"range", -1}},
        nlohmann::json{{"cast_shadows", "yes"}},
        nlohmann::json{{"cast_shadows", 1}},
    };
    for (const nlohmann::json& value : hostile) {
        INFO(value.dump());
        CHECK_NOTHROW(loads_a_light(value));
        CHECK_FALSE(loads_a_light(value));
        CHECK_FALSE(aurore::ecs::light_from_json(value).has_value());
        CHECK_FALSE(aurore::ecs::light_from_json(value).error().empty());
    }
}

TEST_CASE("a Light entry accepts its boundary values", "[scene][light]") {
    aurore::ecs::Light loaded;
    // Zero intensity and black are valid (an off light); a directional light's range is ignored
    // and may be zero.
    REQUIRE(loads_a_light(nlohmann::json{{"color", {0, 0, 0}}, {"intensity", 0}, {"range", 0}},
                          &loaded));
    CHECK(loaded.intensity == 0.0F);
    CHECK(loaded.color == std::array<float, 3>{0.0F, 0.0F, 0.0F});
    // A directional light's range is ignored, so even a negative one keeps the sun.
    CHECK(loads_a_light(nlohmann::json{{"type", "directional"}, {"range", -1}}));
    // Unknown extra keys are ignored (forward-compatible additive entry).
    CHECK(loads_a_light(nlohmann::json{{"future_key", 1}}));
}

namespace {
const ComponentTypeEntry& material_ref_entry() {
    return component_registry()[4];
}

// Loads `value` through the registry entry and reports whether the entity got a MaterialRef.
bool loads_a_material_ref(const nlohmann::json& value, aurore::ecs::MaterialRef* out = nullptr) {
    aurore::ecs::Registry registry;
    const aurore::ecs::Entity e = registry.create();
    material_ref_entry().load(registry, e, value);
    if (!registry.has<aurore::ecs::MaterialRef>(e)) {
        return false;
    }
    if (out != nullptr) {
        *out = registry.get<aurore::ecs::MaterialRef>(e);
    }
    return true;
}
} // namespace

TEST_CASE("component_registry's MaterialRef save/load round-trips the identical id",
          "[scene][material]") {
    using aurore::ecs::MaterialRef;

    aurore::ecs::Registry registry;
    const aurore::ecs::Entity e = registry.create();
    const MaterialRef original{.material = aurore::assets::AssetId::generate()};
    registry.emplace<MaterialRef>(e, original);
    REQUIRE(material_ref_entry().has(registry, e));

    const nlohmann::json saved = material_ref_entry().save(registry, e);
    // Only the stable asset id is written, as its canonical text.
    REQUIRE(saved.is_object());
    CHECK(saved.size() == 1);
    CHECK(saved.at("material").get<std::string>() == original.material.to_string());

    // Through the text form a file takes, not just the in-memory json value.
    MaterialRef loaded;
    REQUIRE(loads_a_material_ref(nlohmann::json::parse(saved.dump()), &loaded));
    CHECK(loaded.material == original.material);
}

TEST_CASE("a MaterialRef entry with an unusable value loads no component and never throws",
          "[scene][material]") {
    const std::string valid = aurore::assets::AssetId::generate().to_string();
    const std::vector<nlohmann::json> hostile = {
        nlohmann::json(7),
        nlohmann::json(nullptr),
        nlohmann::json(valid), // the bare id is not the documented object
        nlohmann::json::array({valid}),
        nlohmann::json::object(),
        nlohmann::json{{"Material", valid}},
        nlohmann::json{{"material", nullptr}},
        nlohmann::json{{"material", 5}},
        nlohmann::json{{"material", true}},
        nlohmann::json{{"material", nlohmann::json::array({valid})}},
        nlohmann::json{{"material", ""}},
        nlohmann::json{{"material", "not-a-uuid"}},
        nlohmann::json{{"material", valid.substr(1)}},
        nlohmann::json{{"material", valid + "0"}},
        nlohmann::json{{"material", "zzzzzzzz-zzzz-zzzz-zzzz-zzzzzzzzzzzz"}},
        nlohmann::json{{"material", aurore::assets::AssetId::null().to_string()}},
    };
    for (const nlohmann::json& value : hostile) {
        INFO(value.dump());
        CHECK_NOTHROW(loads_a_material_ref(value));
        CHECK_FALSE(loads_a_material_ref(value));
        CHECK_FALSE(aurore::ecs::material_ref_from_json(value).has_value());
        CHECK_FALSE(aurore::ecs::material_ref_from_json(value).error().empty());
    }
}

TEST_CASE("a MaterialRef entry ignores unknown keys", "[scene][material]") {
    const aurore::assets::AssetId id = aurore::assets::AssetId::generate();
    aurore::ecs::MaterialRef loaded;
    // Forward-compatible additive entry: a later version's extra keys do not reject the id.
    REQUIRE(loads_a_material_ref(
        nlohmann::json{{"material", id.to_string()}, {"future_key", {1, 2}}}, &loaded));
    CHECK(loaded.material == id);
}
