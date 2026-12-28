#include <aurore/core/asset_id.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/scene_io/component_serialization.hpp>

#include <array>
#include <bit>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <glm/gtc/quaternion.hpp>
#include <limits>
#include <string>
#include <vector>

using namespace aurore::scene_io;
using namespace aurore::world;
using aurore::world::MeshRenderer;
using aurore::world::Transform;

TEST_CASE("Transform to_json/from_json round-trip preserves values", "[scene]") {
    Transform original{};
    original.position = {1.5F, -2.0F, 3.25F};
    original.rotation = glm::angleAxis(glm::radians(45.0F), aurore::core::Vec3{0.0F, 1.0F, 0.0F});
    original.scale = {2.0F, 1.0F, 0.5F};

    nlohmann::json j;
    aurore::world::to_json(j, original);

    Transform round_tripped{};
    aurore::world::from_json(j, round_tripped);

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
    original.mesh = aurore::core::AssetId::generate();
    original.first_index = 12;

    nlohmann::json j;
    aurore::world::to_json(j, original);
    // Only the two documented keys: no runtime pointer or material of any kind is written.
    CHECK(j.size() == 2);

    MeshRenderer round_tripped{};
    aurore::world::from_json(j, round_tripped);

    CHECK(round_tripped.mesh == original.mesh);
    CHECK(round_tripped.first_index == original.first_index);
}

TEST_CASE("component_registry has the twelve entries in the documented order", "[scene]") {
    const auto& registry = component_registry();
    REQUIRE(registry.size() == 12);
    CHECK(registry[0].name == "Transform");
    CHECK(registry[1].name == "MeshRenderer");
    CHECK(registry[2].name == "Name");
    CHECK(registry[3].name == "Light");
    CHECK(registry[4].name == "MaterialRef");
    CHECK(registry[5].name == "RigidBody");
    CHECK(registry[6].name == "Collider");
    CHECK(registry[7].name == "CharacterController");
    CHECK(registry[8].name == "Camera");
    CHECK(registry[9].name == "Terrain");
    CHECK(registry[10].name == "Vegetation");
    CHECK(registry[11].name == "Animator");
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
    mr.mesh = aurore::core::AssetId::generate();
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
bool loads_a_light(const nlohmann::json& value, aurore::world::Light* out = nullptr) {
    aurore::ecs::Registry registry;
    const aurore::ecs::Entity e = registry.create();
    light_entry().load(registry, e, value);
    if (!registry.has<aurore::world::Light>(e)) {
        return false;
    }
    if (out != nullptr) {
        *out = registry.get<aurore::world::Light>(e);
    }
    return true;
}
} // namespace

TEST_CASE("component_registry's Light save/load round-trips every parameter exactly",
          "[scene][light]") {
    using aurore::world::Light;
    using aurore::world::LightType;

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

    const Light spot{.type = LightType::Spot,
                     .color = {0.5F, 1.0F, 0.75F},
                     .intensity = 800.0F,
                     .range = 17.5F,
                     .cast_shadows = false,
                     .inner_angle_degrees = 12.25F,
                     .outer_angle_degrees = 33.3F,
                     .fog_strength = 2.5F};

    for (const auto& [original, name] :
         {std::pair{sun, "directional"}, std::pair{lamp, "point"}, std::pair{spot, "spot"}}) {
        aurore::ecs::Registry registry;
        const aurore::ecs::Entity e = registry.create();
        registry.emplace<Light>(e, original);
        REQUIRE(light_entry().has(registry, e));

        const nlohmann::json saved = light_entry().save(registry, e);
        CHECK(saved.at("type").get<std::string>() == name);

        Light loaded;
        // Through the text form a file takes, not just the in-memory json value.
        REQUIRE(loads_a_light(nlohmann::json::parse(saved.dump()), &loaded));
        CHECK(loaded == original);
    }
}

TEST_CASE("a Light entry with missing keys takes the type's defaults", "[scene][light]") {
    using aurore::world::default_light;
    using aurore::world::Light;
    using aurore::world::LightType;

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

    REQUIRE(loads_a_light(nlohmann::json{{"type", "spot"}}, &loaded));
    CHECK(loaded == default_light(LightType::Spot));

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
        nlohmann::json{{"type", "area"}},
        nlohmann::json{{"type", "spot"}, {"range", 0}},
        nlohmann::json{{"type", "spot"}, {"inner_angle_degrees", 45.5}}, // the outer one is 45
        nlohmann::json{{"type", "spot"}, {"outer_angle_degrees", 29}},   // the inner one is 30
        nlohmann::json{{"type", "spot"}, {"inner_angle_degrees", -1}},
        nlohmann::json{{"type", "spot"}, {"outer_angle_degrees", 180}},
        nlohmann::json{{"type", "spot"}, {"inner_angle_degrees", 0}, {"outer_angle_degrees", 0}},
        nlohmann::json{{"type", "spot"}, {"outer_angle_degrees", "wide"}},
        nlohmann::json{{"type", "spot"}, {"fog_strength", -0.5}},
        nlohmann::json{{"type", "point"}, {"fog_strength", inf}},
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
        CHECK_FALSE(aurore::world::light_from_json(value).has_value());
        CHECK_FALSE(aurore::world::light_from_json(value).error().empty());
    }
}

TEST_CASE("a spot whose inner angle is above the outer one is refused with both values",
          "[scene][light]") {
    const auto refused = aurore::world::light_from_json(
        {{"type", "spot"}, {"inner_angle_degrees", 60}, {"outer_angle_degrees", 40}});
    REQUIRE_FALSE(refused.has_value());
    CHECK(refused.error() == "\"inner_angle_degrees\" (60) is above \"outer_angle_degrees\" (40)");
    // The same angle for both is a hard edge.
    CHECK(aurore::world::light_from_json(
              {{"type", "spot"}, {"inner_angle_degrees", 40}, {"outer_angle_degrees", 40}})
              .has_value());
}

TEST_CASE("a Light entry accepts its boundary values", "[scene][light]") {
    aurore::world::Light loaded;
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
bool loads_a_material_ref(const nlohmann::json& value, aurore::world::MaterialRef* out = nullptr) {
    aurore::ecs::Registry registry;
    const aurore::ecs::Entity e = registry.create();
    material_ref_entry().load(registry, e, value);
    if (!registry.has<aurore::world::MaterialRef>(e)) {
        return false;
    }
    if (out != nullptr) {
        *out = registry.get<aurore::world::MaterialRef>(e);
    }
    return true;
}
} // namespace

TEST_CASE("component_registry's MaterialRef save/load round-trips the identical id",
          "[scene][material]") {
    using aurore::world::MaterialRef;

    aurore::ecs::Registry registry;
    const aurore::ecs::Entity e = registry.create();
    const MaterialRef original{.material = aurore::core::AssetId::generate()};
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
    const std::string valid = aurore::core::AssetId::generate().to_string();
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
        nlohmann::json{{"material", aurore::core::AssetId::null().to_string()}},
    };
    for (const nlohmann::json& value : hostile) {
        INFO(value.dump());
        CHECK_NOTHROW(loads_a_material_ref(value));
        CHECK_FALSE(loads_a_material_ref(value));
        CHECK_FALSE(aurore::world::material_ref_from_json(value).has_value());
        CHECK_FALSE(aurore::world::material_ref_from_json(value).error().empty());
    }
}

TEST_CASE("a MaterialRef entry ignores unknown keys", "[scene][material]") {
    const aurore::core::AssetId id = aurore::core::AssetId::generate();
    aurore::world::MaterialRef loaded;
    // Forward-compatible additive entry: a later version's extra keys do not reject the id.
    REQUIRE(loads_a_material_ref(
        nlohmann::json{{"material", id.to_string()}, {"future_key", {1, 2}}}, &loaded));
    CHECK(loaded.material == id);
}

// ADR-0025 section 2 (0026:T002a): the optional "RigidBody" and "Collider" entries.
namespace {
using aurore::physics::BoxShape;
using aurore::physics::MotionType;
using aurore::physics::SphereShape;
using aurore::world::Collider;
using aurore::world::RigidBody;

const ComponentTypeEntry& rigid_body_entry() {
    return component_registry()[5];
}
const ComponentTypeEntry& collider_entry() {
    return component_registry()[6];
}

// Loads `value` through `entry` and reports whether the entity got a `T`.
template <typename T>
bool loads(const ComponentTypeEntry& entry, const nlohmann::json& value, T* out = nullptr) {
    aurore::ecs::Registry registry;
    const aurore::ecs::Entity e = registry.create();
    entry.load(registry, e, value);
    if (!registry.has<T>(e)) {
        return false;
    }
    if (out != nullptr) {
        *out = registry.get<T>(e);
    }
    return true;
}

// Saves `original` through `entry`, then loads it back from the file's text form.
template <typename T> T round_trip(const ComponentTypeEntry& entry, const T& original) {
    aurore::ecs::Registry registry;
    const aurore::ecs::Entity e = registry.create();
    registry.emplace<T>(e, original);
    REQUIRE(entry.has(registry, e));
    const std::string text = entry.save(registry, e).dump();
    T loaded{};
    REQUIRE(loads(entry, nlohmann::json::parse(text), &loaded));
    return loaded;
}

bool same_bits(float a, float b) {
    return std::bit_cast<std::uint32_t>(a) == std::bit_cast<std::uint32_t>(b);
}
} // namespace

TEST_CASE("component_registry's RigidBody save/load round-trips every value bit for bit",
          "[scene][physics]") {
    // Values without a short decimal form check that the file keeps the exact float.
    const std::vector<RigidBody> originals = {
        RigidBody{},
        RigidBody{.motion_type = MotionType::Kinematic,
                  .mass = 0.1F,
                  .friction = 0.0F,
                  .restitution = 1.0F},
        RigidBody{.motion_type = MotionType::Dynamic,
                  .mass = 1.0F / 3.0F,
                  .friction = 7.123456F,
                  .restitution = 0.3F},
        RigidBody{.motion_type = MotionType::Dynamic,
                  .mass = std::numeric_limits<float>::denorm_min(),
                  .friction = std::numeric_limits<float>::max(),
                  .restitution = std::nextafter(1.0F, 0.0F)},
    };
    for (const RigidBody& original : originals) {
        const RigidBody loaded = round_trip(rigid_body_entry(), original);
        CHECK(loaded.motion_type == original.motion_type);
        CHECK(same_bits(loaded.mass, original.mass));
        CHECK(same_bits(loaded.friction, original.friction));
        CHECK(same_bits(loaded.restitution, original.restitution));
    }

    // Exactly the documented keys: no runtime body id or handle is ever written (ADR-0013).
    aurore::ecs::Registry registry;
    const aurore::ecs::Entity e = registry.create();
    registry.emplace<RigidBody>(e, RigidBody{.motion_type = MotionType::Dynamic});
    const nlohmann::json saved = rigid_body_entry().save(registry, e);
    REQUIRE(saved.is_object());
    CHECK(saved.size() == 4);
    CHECK(saved.at("motion_type") == "dynamic");
    CHECK(saved.contains("mass"));
    CHECK(saved.contains("friction"));
    CHECK(saved.contains("restitution"));
}

TEST_CASE("component_registry's Collider save/load round-trips box and sphere bit for bit",
          "[scene][physics]") {
    const Collider box{.center = {0.1F, -1.0F / 3.0F, 12345.678F},
                       .shape = BoxShape{.half_extents = {0.001F, 2.5F, 1.0F / 7.0F}}};
    const Collider sphere{.center = {-0.0F, 0.0F, 1e-30F}, .shape = SphereShape{.radius = 0.3F}};
    for (const Collider& original : {box, sphere, Collider{}}) {
        const Collider loaded = round_trip(collider_entry(), original);
        CHECK(loaded.shape.index() == original.shape.index());
        CHECK(same_bits(loaded.center.x, original.center.x));
        CHECK(same_bits(loaded.center.y, original.center.y));
        CHECK(same_bits(loaded.center.z, original.center.z));
        if (const auto* expected = std::get_if<BoxShape>(&original.shape)) {
            const auto& actual = std::get<BoxShape>(loaded.shape).half_extents;
            CHECK(same_bits(actual.x, expected->half_extents.x));
            CHECK(same_bits(actual.y, expected->half_extents.y));
            CHECK(same_bits(actual.z, expected->half_extents.z));
        } else {
            CHECK(same_bits(std::get<SphereShape>(loaded.shape).radius,
                            std::get<SphereShape>(original.shape).radius));
        }
    }

    // Only the shape's own dimension is written.
    aurore::ecs::Registry registry;
    const aurore::ecs::Entity a = registry.create();
    const aurore::ecs::Entity b = registry.create();
    registry.emplace<Collider>(a, box);
    registry.emplace<Collider>(b, sphere);
    const nlohmann::json saved_box = collider_entry().save(registry, a);
    const nlohmann::json saved_sphere = collider_entry().save(registry, b);
    CHECK(saved_box.size() == 3);
    CHECK(saved_box.at("shape") == "box");
    CHECK(saved_box.contains("half_extents"));
    CHECK_FALSE(saved_box.contains("radius"));
    CHECK(saved_sphere.size() == 3);
    CHECK(saved_sphere.at("shape") == "sphere");
    CHECK(saved_sphere.contains("radius"));
    CHECK_FALSE(saved_sphere.contains("half_extents"));
}

TEST_CASE("RigidBody and Collider entries take the component defaults for absent optional keys",
          "[scene][physics]") {
    RigidBody rigid_body{.mass = 9.0F};
    REQUIRE(loads(rigid_body_entry(), nlohmann::json{{"motion_type", "kinematic"}}, &rigid_body));
    CHECK(rigid_body.motion_type == MotionType::Kinematic);
    CHECK(rigid_body.mass == RigidBody{}.mass);
    CHECK(rigid_body.friction == RigidBody{}.friction);
    CHECK(rigid_body.restitution == RigidBody{}.restitution);
    // A given key wins; the others still default.
    REQUIRE(loads(rigid_body_entry(), nlohmann::json{{"motion_type", "dynamic"}, {"mass", 4}},
                  &rigid_body));
    CHECK(rigid_body.mass == 4.0F);
    CHECK(rigid_body.friction == RigidBody{}.friction);

    Collider collider{.center = {1.0F, 1.0F, 1.0F}};
    REQUIRE(loads(collider_entry(), nlohmann::json{{"shape", "box"}}, &collider));
    CHECK(collider.center == aurore::core::Vec3{0.0F});
    CHECK(std::get<BoxShape>(collider.shape).half_extents == BoxShape{}.half_extents);
    REQUIRE(loads(collider_entry(), nlohmann::json{{"shape", "sphere"}}, &collider));
    CHECK(std::get<SphereShape>(collider.shape).radius == SphereShape{}.radius);
    REQUIRE(loads(collider_entry(), nlohmann::json{{"shape", "sphere"}, {"center", {0, 2, 0}}},
                  &collider));
    CHECK(collider.center == aurore::core::Vec3{0.0F, 2.0F, 0.0F});
}

TEST_CASE("a RigidBody entry with an unusable value loads no component and never throws",
          "[scene][physics]") {
    const double inf = std::numeric_limits<double>::infinity();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const auto body = [](const char* key, const nlohmann::json& value) {
        return nlohmann::json{{"motion_type", "dynamic"}, {key, value}};
    };
    const std::vector<nlohmann::json> hostile = {
        nlohmann::json(7),
        nlohmann::json(nullptr),
        nlohmann::json("dynamic"),
        nlohmann::json::array({"dynamic"}),
        nlohmann::json::object(), // "motion_type" is required
        nlohmann::json{{"mass", 2}},
        nlohmann::json{{"motion_type", "Dynamic"}},
        nlohmann::json{{"motion_type", "rigid"}},
        nlohmann::json{{"motion_type", 2}},
        nlohmann::json{{"motion_type", nullptr}},
        body("mass", 0),
        body("mass", -1),
        body("mass", "heavy"),
        body("mass", nan),
        body("mass", inf),
        body("mass", 1e300), // finite as a double, infinite as a float
        body("mass", nullptr),
        body("friction", -0.1),
        body("friction", inf),
        body("friction", true),
        body("restitution", -0.01),
        body("restitution", 1.01),
        body("restitution", nan),
        body("restitution", "1"),
        // Mass is rejected for every motion type, not only for a dynamic body.
        nlohmann::json{{"motion_type", "static"}, {"mass", 0}},
        nlohmann::json{{"motion_type", "kinematic"}, {"mass", -5}},
    };
    for (const nlohmann::json& value : hostile) {
        INFO(value.dump());
        CHECK_NOTHROW(loads<RigidBody>(rigid_body_entry(), value));
        CHECK_FALSE(loads<RigidBody>(rigid_body_entry(), value));
        CHECK_FALSE(aurore::world::rigid_body_from_json(value).has_value());
        CHECK_FALSE(aurore::world::rigid_body_from_json(value).error().empty());
    }
}

TEST_CASE("a Collider entry with an unusable value loads no component and never throws",
          "[scene][physics]") {
    const double inf = std::numeric_limits<double>::infinity();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const std::vector<nlohmann::json> hostile = {
        nlohmann::json(7),
        nlohmann::json(nullptr),
        nlohmann::json("box"),
        nlohmann::json::array({"box"}),
        nlohmann::json::object(), // "shape" is required
        nlohmann::json{{"half_extents", {1, 1, 1}}},
        nlohmann::json{{"shape", "capsule"}}, // M28, not this format
        nlohmann::json{{"shape", "Box"}},
        nlohmann::json{{"shape", 0}},
        nlohmann::json{{"shape", "box"}, {"center", {0, 0}}},
        nlohmann::json{{"shape", "box"}, {"center", {0, 0, 0, 0}}},
        nlohmann::json{{"shape", "box"}, {"center", "origin"}},
        nlohmann::json{{"shape", "box"}, {"center", {0, nan, 0}}},
        nlohmann::json{{"shape", "box"}, {"center", {0, 0, inf}}},
        nlohmann::json{{"shape", "box"}, {"center", {1e300, 0, 0}}},
        nlohmann::json{{"shape", "box"}, {"center", {0, "1", 0}}},
        nlohmann::json{{"shape", "box"}, {"half_extents", {1, 1}}},
        nlohmann::json{{"shape", "box"}, {"half_extents", 1}},
        nlohmann::json{{"shape", "box"}, {"half_extents", {1, 0, 1}}},
        nlohmann::json{{"shape", "box"}, {"half_extents", {1, 1, -1}}},
        nlohmann::json{{"shape", "box"}, {"half_extents", {1, inf, 1}}},
        nlohmann::json{{"shape", "box"}, {"half_extents", {nan, 1, 1}}},
        nlohmann::json{{"shape", "sphere"}, {"radius", 0}},
        nlohmann::json{{"shape", "sphere"}, {"radius", -0.5}},
        nlohmann::json{{"shape", "sphere"}, {"radius", "big"}},
        nlohmann::json{{"shape", "sphere"}, {"radius", inf}},
        nlohmann::json{{"shape", "sphere"}, {"radius", nan}},
        nlohmann::json{{"shape", "sphere"}, {"radius", {1}}},
        nlohmann::json{{"shape", "sphere"}, {"center", nullptr}},
    };
    for (const nlohmann::json& value : hostile) {
        INFO(value.dump());
        CHECK_NOTHROW(loads<Collider>(collider_entry(), value));
        CHECK_FALSE(loads<Collider>(collider_entry(), value));
        CHECK_FALSE(aurore::world::collider_from_json(value).has_value());
        CHECK_FALSE(aurore::world::collider_from_json(value).error().empty());
    }
}

TEST_CASE("RigidBody and Collider entries ignore unknown keys and the other shape's dimension",
          "[scene][physics]") {
    RigidBody rigid_body;
    REQUIRE(loads(rigid_body_entry(),
                  nlohmann::json{{"motion_type", "static"}, {"body_id", 42}, {"future", {1}}},
                  &rigid_body));
    CHECK(rigid_body.motion_type == MotionType::Static);

    // A sphere's file may carry a stale "half_extents" (or a box a "radius"): it is not this
    // shape's dimension and is ignored, even when it would be unusable for the other shape.
    Collider collider;
    REQUIRE(loads(collider_entry(),
                  nlohmann::json{{"shape", "sphere"}, {"radius", 2}, {"half_extents", {0, 0, 0}}},
                  &collider));
    CHECK(std::get<SphereShape>(collider.shape).radius == 2.0F);
    REQUIRE(loads(collider_entry(),
                  nlohmann::json{{"shape", "box"}, {"radius", -1}, {"future_key", "x"}},
                  &collider));
    CHECK(std::holds_alternative<BoxShape>(collider.shape));
    // Boundary: the smallest positive dimensions and zero friction/restitution are accepted.
    CHECK(
        loads<Collider>(collider_entry(), nlohmann::json{{"shape", "sphere"}, {"radius", 1e-30}}));
    CHECK(loads<RigidBody>(
        rigid_body_entry(),
        nlohmann::json{{"motion_type", "dynamic"}, {"friction", 0}, {"restitution", 0}}));
}

// ADR-0028 section 4 (0031:T002): the optional "CharacterController" entry.
namespace {
using aurore::world::CharacterController;

const ComponentTypeEntry& character_entry() {
    return component_registry()[7];
}
} // namespace

TEST_CASE("component_registry's CharacterController save/load round-trips every value bit for bit",
          "[scene][character]") {
    const std::vector<CharacterController> originals = {
        CharacterController{},
        CharacterController{.radius = 1.0F / 3.0F,
                            .height = 2.0F / 3.0F,
                            .walk_speed = 20.0F,
                            .run_speed = 0.0F,
                            .acceleration = 1.0F / 7.0F,
                            .jump_height = 0.0F,
                            .max_slope_degrees = 89.99F,
                            .step_height = 0.0F},
        CharacterController{.radius = 0.25F,
                            .height = 1.7123456F,
                            .walk_speed = 0.0F,
                            .run_speed = 20.0F,
                            .acceleration = 1234.5F,
                            .jump_height = 2.345678F,
                            .max_slope_degrees = 0.001F,
                            .step_height = 0.123456F},
    };
    for (const CharacterController& original : originals) {
        const CharacterController loaded = round_trip(character_entry(), original);
        CHECK(same_bits(loaded.radius, original.radius));
        CHECK(same_bits(loaded.height, original.height));
        CHECK(same_bits(loaded.walk_speed, original.walk_speed));
        CHECK(same_bits(loaded.run_speed, original.run_speed));
        CHECK(same_bits(loaded.acceleration, original.acceleration));
        CHECK(same_bits(loaded.jump_height, original.jump_height));
        CHECK(same_bits(loaded.max_slope_degrees, original.max_slope_degrees));
        CHECK(same_bits(loaded.step_height, original.step_height));
    }

    // Exactly the documented keys: no runtime character id is ever written.
    aurore::ecs::Registry registry;
    const aurore::ecs::Entity e = registry.create();
    registry.emplace<CharacterController>(e);
    const nlohmann::json saved = character_entry().save(registry, e);
    REQUIRE(saved.is_object());
    CHECK(saved.size() == 8);
    for (const char* key : {"radius", "height", "walk_speed", "run_speed", "acceleration",
                            "jump_height", "max_slope_degrees", "step_height"}) {
        INFO(key);
        CHECK(saved.contains(key));
    }
}

TEST_CASE("a CharacterController entry takes the defaults for absent keys and ignores unknown ones",
          "[scene][character]") {
    CharacterController controller{.radius = 9.0F, .height = 99.0F};
    REQUIRE(loads(character_entry(), nlohmann::json::object(), &controller));
    CHECK(controller == CharacterController{});
    REQUIRE(loads(character_entry(),
                  nlohmann::json{{"walk_speed", 3}, {"character_id", 7}, {"future", {1, 2}}},
                  &controller));
    CHECK(controller.walk_speed == 3.0F);
    CHECK(controller.radius == CharacterController{}.radius);
    CHECK(controller.step_height == CharacterController{}.step_height);
    // A given radius is checked against the default height (and the other way round).
    CHECK(loads<CharacterController>(character_entry(), nlohmann::json{{"radius", 0.9}}));
    CHECK_FALSE(loads<CharacterController>(character_entry(), nlohmann::json{{"radius", 0.91}}));
}

TEST_CASE("a CharacterController entry with an unusable value loads no component and never throws",
          "[scene][character]") {
    const double inf = std::numeric_limits<double>::infinity();
    const std::vector<nlohmann::json> hostile = {
        nlohmann::json::array(),
        nlohmann::json("character"),
        nlohmann::json(nullptr),
        nlohmann::json{{"radius", "0.3"}},
        nlohmann::json{{"radius", 0}},
        nlohmann::json{{"radius", -0.3}},
        nlohmann::json{{"height", inf}},
        nlohmann::json{{"height", 1e300}},
        nlohmann::json{{"height", 0.5}},
        nlohmann::json{{"walk_speed", -1}},
        nlohmann::json{{"walk_speed", 20.5}},
        nlohmann::json{{"run_speed", -1}},
        nlohmann::json{{"run_speed", 20.5}},
        nlohmann::json{{"run_speed", "fast"}},
        nlohmann::json{{"acceleration", -0.1}},
        nlohmann::json{{"acceleration", inf}},
        nlohmann::json{{"jump_height", -0.1}},
        nlohmann::json{{"jump_height", true}},
        nlohmann::json{{"max_slope_degrees", 0}},
        nlohmann::json{{"max_slope_degrees", 90}},
        nlohmann::json{{"step_height", -0.01}},
        nlohmann::json{{"step_height", {0.1}}},
    };
    for (const nlohmann::json& value : hostile) {
        INFO(value.dump());
        CHECK_NOTHROW(static_cast<void>(loads<CharacterController>(character_entry(), value)));
        CHECK_FALSE(loads<CharacterController>(character_entry(), value));
        CHECK_FALSE(aurore::world::character_controller_from_json(value).has_value());
    }
}

// ADR-0057 Decision 3 (0054:T004): the optional "Animator" entry.
TEST_CASE("an Animator entry keeps every name, also one that no model has", "[scene][animation]") {
    using aurore::world::Animator;
    const ComponentTypeEntry& entry = component_registry()[11];
    const Animator original{.idle = "Idle_Loop",
                            .walk = "Walk_Loop",
                            .run = "Sprint_Loop",
                            .jump = "",
                            .fall = "no such clip",
                            .land = "Atterrissage \u00e9t\u00e9"};
    CHECK(round_trip(entry, original) == original);

    aurore::ecs::Registry registry;
    const aurore::ecs::Entity e = registry.create();
    registry.emplace<Animator>(e, original);
    const nlohmann::json saved = entry.save(registry, e);
    CHECK(saved.size() == 6);
    CHECK(saved.at("jump") == "");
    CHECK(saved.at("run") == "Sprint_Loop");

    // An absent key is a role without a clip, and an unknown one is ignored.
    Animator loaded{.idle = "before"};
    REQUIRE(loads(entry, nlohmann::json{{"walk", "Walk_Loop"}, {"swim", "Swim"}}, &loaded));
    CHECK(loaded == Animator{.walk = "Walk_Loop"});

    for (const nlohmann::json& value :
         {nlohmann::json::array(), nlohmann::json("Idle_Loop"), nlohmann::json(nullptr),
          nlohmann::json{{"idle", 3}}, nlohmann::json{{"idle", "Idle_Loop"}, {"land", nullptr}}}) {
        CAPTURE(value.dump());
        CHECK_FALSE(loads<Animator>(entry, value));
        CHECK_FALSE(aurore::world::animator_from_json(value).has_value());
    }
}
