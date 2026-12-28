#include <aurore/core/asset_id.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "../editor/demo_color.hpp"
#include "../editor/entity_ops.hpp"
#include "../editor/selection_state.hpp"

using aurore::core::AssetId;
using aurore::core::Vec3;
using aurore::ecs::Entity;
using aurore::ecs::kNullEntity;
using aurore::ecs::Name;
using aurore::editor::capture_subtree;
using aurore::editor::create_entity;
using aurore::editor::delete_entity;
using aurore::editor::DemoColor;
using aurore::editor::duplicate_entity;
using aurore::editor::instantiate_subtree;
using aurore::editor::SelectionState;
using aurore::scene_io::Scene;
using aurore::world::Children;
using aurore::world::Collider;
using aurore::world::MaterialRef;
using aurore::world::MeshRenderer;
using aurore::world::Parent;
using aurore::world::RigidBody;
using aurore::world::Transform;

namespace {

std::size_t transform_count(Scene& scene) {
    std::size_t count = 0;
    for (auto [entity, transform] : aurore::ecs::View<Transform>(scene.registry())) {
        (void)entity;
        (void)transform;
        ++count;
    }
    return count;
}

Entity make(Scene& scene, const Transform& transform, const char* name = nullptr,
            Entity parent = kNullEntity) {
    const Entity entity = create_entity(scene, parent);
    scene.registry().get<Transform>(entity) = transform;
    if (name != nullptr) {
        scene.registry().emplace<Name>(entity, Name{.value = name});
    }
    return entity;
}

const std::vector<Entity>& children_of(Scene& scene, Entity entity) {
    static const std::vector<Entity> kNone;
    return scene.registry().has<Children>(entity) ? scene.registry().get<Children>(entity).children
                                                  : kNone;
}

// Every Children entry points back at its parent and appears once; every Parent is listed.
void check_hierarchy_consistent(Scene& scene) {
    auto& registry = scene.registry();
    for (auto [entity, transform] : aurore::ecs::View<Transform>(registry)) {
        (void)transform;
        for (const Entity child : children_of(scene, entity)) {
            REQUIRE(registry.valid(child));
            REQUIRE(registry.has<Parent>(child));
            CHECK(registry.get<Parent>(child).parent == entity);
            CHECK(std::count(children_of(scene, entity).begin(), children_of(scene, entity).end(),
                             child) == 1);
        }
        if (registry.has<Parent>(entity)) {
            const auto& siblings = children_of(scene, registry.get<Parent>(entity).parent);
            CHECK(std::count(siblings.begin(), siblings.end(), entity) == 1);
        }
    }
}

struct ScopedFile {
    std::filesystem::path path = std::filesystem::temp_directory_path() /
                                 ("aurore_entity_ops_" + AssetId::generate().to_string() + ".json");
    ~ScopedFile() {
        std::filesystem::remove(path);
    }
};

} // namespace

TEST_CASE("create_entity makes a root or a child with a default Transform", "[editor][ops]") {
    Scene scene;
    const Entity root = create_entity(scene, kNullEntity);
    const Entity child = create_entity(scene, root);

    CHECK(scene.registry().has<Transform>(root));
    CHECK_FALSE(scene.registry().has<Parent>(root));
    REQUIRE(scene.registry().has<Parent>(child));
    CHECK(scene.registry().get<Parent>(child).parent == root);
    CHECK(children_of(scene, root) == std::vector<Entity>{child});

    // A stale parent is not attached to: the new entity is a root.
    scene.registry().destroy(root);
    const Entity orphan = create_entity(scene, root);
    CHECK_FALSE(scene.registry().has<Parent>(orphan));
}

TEST_CASE("delete_entity reparents children to the grandparent or makes them roots",
          "[editor][ops]") {
    Scene scene;
    const Entity grand = make(scene, Transform{});
    const Entity middle = make(scene, Transform{}, nullptr, grand);
    const Entity a = make(scene, Transform{}, nullptr, middle);
    const Entity b = make(scene, Transform{}, nullptr, middle);

    SECTION("a middle entity's children move up, in order, after the grandparent's own children") {
        const Entity sibling = make(scene, Transform{}, nullptr, grand);

        REQUIRE(delete_entity(scene, middle));

        CHECK_FALSE(scene.registry().valid(middle));
        CHECK(children_of(scene, grand) == std::vector<Entity>{sibling, a, b});
        CHECK(scene.registry().get<Parent>(a).parent == grand);
        check_hierarchy_consistent(scene);
    }
    SECTION("a root's children become roots") {
        REQUIRE(delete_entity(scene, grand));

        CHECK_FALSE(scene.registry().has<Parent>(middle));
        CHECK(children_of(scene, middle) == std::vector<Entity>{a, b});
        check_hierarchy_consistent(scene);
    }
    SECTION("a leaf leaves its parent's Children without it") {
        REQUIRE(delete_entity(scene, a));
        CHECK(children_of(scene, middle) == std::vector<Entity>{b});
    }
    SECTION("an invalid entity is rejected and nothing changes") {
        const std::size_t before = transform_count(scene);
        CHECK_FALSE(delete_entity(scene, kNullEntity));
        scene.registry().destroy(b);
        CHECK_FALSE(delete_entity(scene, b));
        CHECK(transform_count(scene) == before - 1);
    }
}

TEST_CASE("hierarchy_order goes down each root before the next", "[editor][ops]") {
    Scene scene;
    const Entity first = make(scene, {});
    const Entity second = make(scene, {});
    const Entity child = make(scene, {}, nullptr, first);
    const Entity last_child = make(scene, {}, nullptr, first);
    const Entity grandchild = make(scene, {}, nullptr, child);
    static_cast<void>(scene.registry().create()); // without a Transform: not in the Hierarchy
    CHECK(aurore::editor::root_entities(scene.registry()) == std::vector{first, second});
    CHECK(aurore::editor::hierarchy_order(scene.registry()) ==
          std::vector{first, child, grandchild, last_child, second});
}

TEST_CASE("duplicate_entity copies a root and selects the copy", "[editor][ops]") {
    Scene scene;
    SelectionState selection;
    const AssetId mesh = AssetId::generate();
    const Entity source = make(scene, Transform{.position = {1.0F, 2.0F, 3.0F}}, "Crate");
    auto& registry = scene.registry();
    const AssetId material = AssetId::generate();
    registry.emplace<MeshRenderer>(source, MeshRenderer{.mesh = mesh, .first_index = 6});
    registry.emplace<MaterialRef>(source, MaterialRef{.material = material});
    registry.emplace<DemoColor>(source, DemoColor{.r = 0.1F, .g = 0.2F, .b = 0.3F});
    const RigidBody body{
        .motion_type = aurore::physics::MotionType::Dynamic, .mass = 3.5F, .restitution = 0.25F};
    const Collider collider{.center = {0.0F, 0.5F, 0.0F},
                            .shape = aurore::physics::SphereShape{.radius = 0.75F}};
    registry.emplace<RigidBody>(source, body);
    registry.emplace<Collider>(source, collider);
    selection.select(registry, source);

    const Entity copy = duplicate_entity(scene, selection, source);

    REQUIRE(copy != kNullEntity);
    REQUIRE(registry.valid(copy));
    CHECK(copy != source);
    CHECK(selection.selected(registry) == copy);
    CHECK_FALSE(registry.has<Parent>(copy)); // the source is a root, so is the copy
    CHECK(registry.get<Transform>(copy).position == Vec3{1.0F, 2.0F, 3.0F});
    CHECK(registry.get<Name>(copy).value == "Crate (Copy)");
    CHECK(registry.get<Name>(source).value == "Crate");
    REQUIRE(registry.has<MeshRenderer>(copy));
    CHECK(registry.get<MeshRenderer>(copy).mesh == mesh);
    CHECK(registry.get<MeshRenderer>(copy).first_index == 6);
    REQUIRE(registry.has<MaterialRef>(copy));
    CHECK(registry.get<MaterialRef>(copy).material == material);
    REQUIRE(registry.has<DemoColor>(copy));
    CHECK(registry.get<DemoColor>(copy).g == 0.2F);
    // ADR-0025 section 3: a duplicate keeps the physics data (registry entries), as every
    // surveyed engine does; this replaces the earlier test that a duplicate dropped it.
    REQUIRE(registry.has<RigidBody>(copy));
    CHECK(registry.get<RigidBody>(copy).motion_type == body.motion_type);
    CHECK(registry.get<RigidBody>(copy).mass == body.mass);
    CHECK(registry.get<RigidBody>(copy).friction == body.friction);
    CHECK(registry.get<RigidBody>(copy).restitution == body.restitution);
    REQUIRE(registry.has<Collider>(copy));
    CHECK(registry.get<Collider>(copy) == collider);
    // The copy's physics is its own: editing it leaves the original untouched.
    registry.get<Collider>(copy).center.y = 9.0F;
    registry.get<RigidBody>(copy).mass = 1.0F;
    CHECK(registry.get<Collider>(source) == collider);
    CHECK(registry.get<RigidBody>(source).mass == body.mass);
    CHECK(registry.get<MaterialRef>(source).material == material);
}

TEST_CASE("duplicate_entity copies the whole subtree, once, in order", "[editor][ops]") {
    Scene scene;
    SelectionState selection;
    auto& registry = scene.registry();
    const Entity parent = make(scene, Transform{}, "Parent");
    const Entity a = make(scene, Transform{.position = {1.0F, 0.0F, 0.0F}}, "A", parent);
    const Entity b = make(scene, Transform{.position = {2.0F, 0.0F, 0.0F}}, nullptr, parent);
    const Entity c = make(scene, Transform{.position = {3.0F, 0.0F, 0.0F}}, "C", b);

    const Entity copy = duplicate_entity(scene, selection, parent);

    REQUIRE(copy != kNullEntity);
    CHECK(transform_count(scene) == 8);
    const auto& copy_children = children_of(scene, copy);
    REQUIRE(copy_children.size() == 2);
    const Entity copy_a = copy_children[0];
    const Entity copy_b = copy_children[1];
    // New entities, same content, in the original order; descendants keep their names and
    // only the root gets the suffix.
    for (const Entity e : {copy_a, copy_b}) {
        CHECK(e != a);
        CHECK(e != b);
    }
    CHECK(registry.get<Transform>(copy_a).position.x == 1.0F);
    CHECK(registry.get<Transform>(copy_b).position.x == 2.0F);
    CHECK(registry.get<Name>(copy).value == "Parent (Copy)");
    CHECK(registry.get<Name>(copy_a).value == "A");
    CHECK_FALSE(registry.has<Name>(copy_b)); // unnamed stays unnamed
    REQUIRE(children_of(scene, copy_b).size() == 1);
    const Entity copy_c = children_of(scene, copy_b)[0];
    CHECK(copy_c != c);
    CHECK(registry.get<Name>(copy_c).value == "C");
    CHECK(registry.get<Transform>(copy_c).position.x == 3.0F);
    CHECK(selection.selected(registry) == copy);
    // The original subtree is exactly as before.
    CHECK(children_of(scene, parent) == std::vector<Entity>{a, b});
    CHECK(children_of(scene, b) == std::vector<Entity>{c});
    check_hierarchy_consistent(scene);
}

TEST_CASE("duplicate_entity attaches a child's copy as the last child of its parent",
          "[editor][ops]") {
    Scene scene;
    SelectionState selection;
    const Entity parent = make(scene, Transform{});
    const Entity first = make(scene, Transform{}, "First", parent);
    const Entity second = make(scene, Transform{}, "Second", parent);

    const Entity copy = duplicate_entity(scene, selection, first);

    REQUIRE(copy != kNullEntity);
    CHECK(children_of(scene, parent) == std::vector<Entity>{first, second, copy});
    CHECK(scene.registry().get<Parent>(copy).parent == parent);
    check_hierarchy_consistent(scene);
}

TEST_CASE("A duplicate is independent of its original", "[editor][ops]") {
    Scene scene;
    SelectionState selection;
    auto& registry = scene.registry();
    const Entity source = make(scene, Transform{.position = {1.0F, 0.0F, 0.0F}}, "Box");
    registry.emplace<DemoColor>(source, DemoColor{.r = 0.5F, .g = 0.5F, .b = 0.5F});
    const Entity copy = duplicate_entity(scene, selection, source);
    REQUIRE(copy != kNullEntity);

    registry.get<Transform>(copy).position.x = 9.0F;
    registry.get<Name>(copy).value = "Changed";
    registry.get<DemoColor>(copy).r = 1.0F;
    CHECK(registry.get<Transform>(source).position.x == 1.0F);
    CHECK(registry.get<Name>(source).value == "Box");
    CHECK(registry.get<DemoColor>(source).r == 0.5F);

    REQUIRE(delete_entity(scene, source));
    CHECK(registry.valid(copy));
    CHECK(registry.get<Transform>(copy).position.x == 9.0F);
}

TEST_CASE("A long name is truncated on the copy suffix within the name limit", "[editor][ops]") {
    Scene scene;
    SelectionState selection;
    const std::string sixty(60, 'x');
    const Entity source = make(scene, Transform{}, sixty.c_str());

    const Entity copy = duplicate_entity(scene, selection, source);

    REQUIRE(copy != kNullEntity);
    const std::string& name = scene.registry().get<Name>(copy).value;
    CHECK(name.size() == aurore::ecs::kMaxNameBytes);
    CHECK(name.starts_with(sixty));
}

TEST_CASE("duplicate_entity with an invalid source creates nothing and keeps the selection",
          "[editor][ops]") {
    Scene scene;
    SelectionState selection;
    auto& registry = scene.registry();
    const Entity keep = make(scene, Transform{});
    selection.select(registry, keep);
    const std::size_t before = transform_count(scene);

    CHECK(duplicate_entity(scene, selection, kNullEntity) == kNullEntity);
    const Entity gone = make(scene, Transform{});
    registry.destroy(gone);
    CHECK(duplicate_entity(scene, selection, gone) == kNullEntity);

    CHECK(transform_count(scene) == before);
    CHECK(selection.selected(registry) == keep);
}

TEST_CASE("A stale handle whose slot was reused is never duplicated or selected", "[editor][ops]") {
    Scene scene;
    SelectionState selection;
    auto& registry = scene.registry();
    const Entity original = make(scene, Transform{}, "Original");
    selection.select(registry, original);
    registry.destroy(original);
    const Entity replacement = make(scene, Transform{}, "Replacement");
    REQUIRE(replacement.index == original.index);

    CHECK(duplicate_entity(scene, selection, original) == kNullEntity);

    CHECK(transform_count(scene) == 1);
    CHECK(selection.selected(registry) != replacement); // the stale selection is cleared
}

TEST_CASE("Duplicating a malformed parent cycle terminates and copies each entity once",
          "[editor][ops]") {
    // KI-0016: drag-drop can currently build a parent cycle; the walk must not loop.
    Scene scene;
    SelectionState selection;
    const Entity a = make(scene, Transform{});
    const Entity b = make(scene, Transform{}, nullptr, a);
    scene.set_parent(a, b);

    const Entity copy = duplicate_entity(scene, selection, a);

    REQUIRE(copy != kNullEntity);
    CHECK(transform_count(scene) == 4);
    // The copy hangs under the source's own parent, and holds one copied child (the other
    // cycle member), so the copy adds no cycle and no handle appears twice.
    REQUIRE(scene.registry().has<Parent>(copy));
    CHECK(scene.registry().get<Parent>(copy).parent == b);
    CHECK(children_of(scene, copy).size() == 1);
    CHECK(children_of(scene, children_of(scene, copy)[0]).empty());
    check_hierarchy_consistent(scene);
}

TEST_CASE("A snapshot outlives its subtree and reproduces it", "[editor][ops]") {
    Scene scene;
    auto& registry = scene.registry();
    const Entity root = make(scene, Transform{.position = {4.0F, 0.0F, 0.0F}}, "Root");
    const Entity leaf = make(scene, Transform{.position = {5.0F, 0.0F, 0.0F}}, "Leaf", root);
    registry.emplace<DemoColor>(leaf, DemoColor{.r = 0.9F, .g = 0.8F, .b = 0.7F});
    // An unresolved reference is captured and restored like any other: nothing is re-resolved.
    const AssetId material = AssetId::generate();
    registry.emplace<MaterialRef>(leaf, MaterialRef{.material = material});
    const Collider collider{.center = {0.0F, 1.0F, 0.0F},
                            .shape = aurore::physics::BoxShape{.half_extents = {1.0F, 2.0F, 3.0F}}};
    registry.emplace<RigidBody>(root, RigidBody{.friction = 0.9F});
    registry.emplace<Collider>(root, collider);

    const auto snapshot = capture_subtree(registry, root);
    REQUIRE(delete_entity(scene, leaf));
    REQUIRE(delete_entity(scene, root));
    REQUIRE(transform_count(scene) == 0);

    const Entity restored = instantiate_subtree(scene, snapshot);

    CHECK(registry.get<Name>(restored).value == "Root");
    REQUIRE(registry.has<RigidBody>(restored));
    CHECK(registry.get<RigidBody>(restored).friction == 0.9F);
    REQUIRE(registry.has<Collider>(restored));
    CHECK(registry.get<Collider>(restored) == collider);
    REQUIRE(children_of(scene, restored).size() == 1);
    const Entity restored_leaf = children_of(scene, restored)[0];
    CHECK(registry.get<Name>(restored_leaf).value == "Leaf");
    CHECK(registry.get<Transform>(restored_leaf).position.x == 5.0F);
    CHECK(registry.get<DemoColor>(restored_leaf).g == 0.8F);
    REQUIRE(registry.has<MaterialRef>(restored_leaf));
    CHECK(registry.get<MaterialRef>(restored_leaf).material == material);
    check_hierarchy_consistent(scene);

    CHECK(capture_subtree(registry, kNullEntity).components.empty());
}

TEST_CASE("A saved scene with duplicates reloads with the same hierarchy and names",
          "[editor][ops]") {
    Scene scene;
    SelectionState selection;
    const Entity parent = make(scene, Transform{}, "Rig");
    make(scene, Transform{.position = {1.0F, 0.0F, 0.0F}}, "Arm", parent);
    const Entity copy = duplicate_entity(scene, selection, parent);
    REQUIRE(copy != kNullEntity);
    ScopedFile file;
    REQUIRE(scene.save(file.path));

    Scene reloaded;
    REQUIRE(reloaded.load(file.path));

    CHECK(transform_count(reloaded) == 4);
    std::vector<std::string> names;
    std::size_t roots_with_one_child = 0;
    for (auto [entity, transform] : aurore::ecs::View<Transform>(reloaded.registry())) {
        (void)transform;
        if (reloaded.registry().has<Name>(entity)) {
            names.push_back(reloaded.registry().get<Name>(entity).value);
        }
        if (!reloaded.registry().has<Parent>(entity) && children_of(reloaded, entity).size() == 1) {
            ++roots_with_one_child;
        }
    }
    std::sort(names.begin(), names.end());
    CHECK(names == std::vector<std::string>{"Arm", "Arm", "Rig", "Rig (Copy)"});
    CHECK(roots_with_one_child == 2);
    check_hierarchy_consistent(reloaded);
}

TEST_CASE("create_light makes a named light with its type's defaults, a root or a child",
          "[editor][ops]") {
    Scene scene;
    const Entity parent = create_entity(scene, kNullEntity);

    const Entity sun =
        aurore::editor::create_light(scene, kNullEntity, aurore::world::LightType::Directional);
    const Entity lamp =
        aurore::editor::create_light(scene, parent, aurore::world::LightType::Point);

    auto& registry = scene.registry();
    REQUIRE(registry.has<aurore::world::Light>(sun));
    REQUIRE(registry.has<aurore::world::Light>(lamp));
    CHECK(registry.get<Name>(sun).value == "Directional Light");
    CHECK(registry.get<Name>(lamp).value == "Point Light");
    const auto& sun_light = registry.get<aurore::world::Light>(sun);
    const auto& lamp_light = registry.get<aurore::world::Light>(lamp);
    const auto sun_default = aurore::world::default_light(aurore::world::LightType::Directional);
    const auto lamp_default = aurore::world::default_light(aurore::world::LightType::Point);
    CHECK(sun_light.type == aurore::world::LightType::Directional);
    CHECK(sun_light.intensity == sun_default.intensity);
    CHECK(sun_light.cast_shadows == sun_default.cast_shadows);
    CHECK(lamp_light.type == aurore::world::LightType::Point);
    CHECK(lamp_light.range == lamp_default.range);
    CHECK(lamp_light.intensity == lamp_default.intensity);

    CHECK_FALSE(registry.has<Parent>(sun));
    REQUIRE(registry.has<Parent>(lamp));
    CHECK(registry.get<Parent>(lamp).parent == parent);
    // A light is a plain entity: no mesh, so nothing but its marker is drawn for it.
    CHECK_FALSE(registry.has<MeshRenderer>(sun));

    // A new directional light points downward (its -Z axis), a point light is lifted off the
    // origin; a stale parent makes a root.
    const Vec3 forward = registry.get<Transform>(sun).rotation * Vec3(0.0F, 0.0F, -1.0F);
    CHECK(forward.y < -0.5F);
    CHECK(registry.get<Transform>(lamp).position.y > 0.0F);
    // A new spot hangs above the ground and points straight down.
    const Entity spot =
        aurore::editor::create_light(scene, kNullEntity, aurore::world::LightType::Spot);
    CHECK(registry.get<Name>(spot).value == "Spot Light");
    CHECK(registry.get<aurore::world::Light>(spot) ==
          aurore::world::default_light(aurore::world::LightType::Spot));
    CHECK(registry.get<Transform>(spot).position.y > 0.0F);
    const Vec3 down = registry.get<Transform>(spot).rotation * Vec3(0.0F, 0.0F, -1.0F);
    CHECK(down.y < -0.999F);
    registry.destroy(parent);
    const Entity orphan =
        aurore::editor::create_light(scene, parent, aurore::world::LightType::Point);
    CHECK_FALSE(registry.has<Parent>(orphan));
}

TEST_CASE("a light is captured and duplicated with its Light component", "[editor][ops]") {
    Scene scene;
    SelectionState selection;
    const Entity lamp =
        aurore::editor::create_light(scene, kNullEntity, aurore::world::LightType::Point);
    scene.registry().get<aurore::world::Light>(lamp).intensity = 9.0F;
    scene.registry().get<aurore::world::Light>(lamp).color = {0.1F, 0.2F, 0.3F};

    const Entity copy = duplicate_entity(scene, selection, lamp);

    REQUIRE(copy != kNullEntity);
    REQUIRE(scene.registry().has<aurore::world::Light>(copy));
    const auto& light = scene.registry().get<aurore::world::Light>(copy);
    CHECK(light.type == aurore::world::LightType::Point);
    CHECK(light.intensity == 9.0F);
    CHECK(light.color == std::array<float, 3>{0.1F, 0.2F, 0.3F});
    CHECK(scene.registry().get<Name>(copy).value == "Point Light (Copy)");

    const Entity spot =
        aurore::editor::create_light(scene, kNullEntity, aurore::world::LightType::Spot);
    auto& cone = scene.registry().get<aurore::world::Light>(spot);
    cone.inner_angle_degrees = 11.5F;
    cone.outer_angle_degrees = 77.25F;
    cone.fog_strength = 3.5F;
    cone.cast_shadows = false;
    const aurore::world::Light authored = cone;
    const Entity second = duplicate_entity(scene, selection, spot);
    REQUIRE(second != kNullEntity);
    CHECK(scene.registry().get<aurore::world::Light>(second) == authored);
}
