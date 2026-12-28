#include <aurore/ecs/registry.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>
#include <aurore/world/physics_eligibility.hpp>

#include <catch2/catch_test_macros.hpp>
#include <limits>
#include <set>
#include <string_view>

using aurore::core::Vec3;
using aurore::ecs::Entity;
using aurore::ecs::Registry;
using aurore::physics::BoxShape;
using aurore::physics::MotionType;
using aurore::physics::SphereShape;
using aurore::world::CharacterController;
using aurore::world::CharacterIneligibility;
using aurore::world::classify_character;
using aurore::world::classify_physics_body;
using aurore::world::Collider;
using aurore::world::PhysicsIneligibility;
using aurore::world::RigidBody;
using aurore::world::Transform;

namespace {
constexpr float nan_value = std::numeric_limits<float>::quiet_NaN();
constexpr float infinity = std::numeric_limits<float>::infinity();

Entity physics_entity(Registry& registry) {
    const Entity entity = registry.create();
    registry.emplace<Transform>(entity);
    registry.emplace<RigidBody>(entity);
    registry.emplace<Collider>(entity);
    return entity;
}

void require_reason(const Registry& registry, Entity entity, PhysicsIneligibility reason) {
    const auto classified = classify_physics_body(registry, entity);
    REQUIRE_FALSE(classified.has_value());
    CHECK(classified.error() == reason);
}
} // namespace

TEST_CASE("classify_physics_body accepts a root with a rigid body and a valid collider",
          "[physics][physics_eligibility]") {
    Registry registry;
    const Entity entity = physics_entity(registry);
    SECTION("box") {}
    SECTION("sphere with a centre") {
        registry.get<Collider>(entity) =
            Collider{.center = {0.0F, 1.0F, 0.0F}, .shape = SphereShape{.radius = 2.0F}};
    }
    SECTION("a null Parent is still a root") {
        registry.emplace<aurore::world::Parent>(
            entity, aurore::world::Parent{.parent = aurore::ecs::kNullEntity});
    }
    SECTION("static and kinematic mass is unused") {
        registry.get<RigidBody>(entity).mass = nan_value;
        SECTION("static") {}
        SECTION("kinematic") {
            registry.get<RigidBody>(entity).motion_type = MotionType::Kinematic;
        }
    }
    const auto classified = classify_physics_body(registry, entity);
    REQUIRE(classified.has_value());
    CHECK(classified->transform == &registry.get<Transform>(entity));
    CHECK(classified->rigid_body == &registry.get<RigidBody>(entity));
    CHECK(classified->collider == &registry.get<Collider>(entity));
}

TEST_CASE("classify_physics_body names the first failing rule", "[physics][physics_eligibility]") {
    Registry registry;
    const Entity entity = physics_entity(registry);
    SECTION("no Transform") {
        registry.remove<Transform>(entity);
        require_reason(registry, entity, PhysicsIneligibility::MissingTransform);
    }
    SECTION("a parent") {
        const Entity parent = registry.create();
        registry.emplace<aurore::world::Parent>(entity, aurore::world::Parent{.parent = parent});
        require_reason(registry, entity, PhysicsIneligibility::HasParent);
        // The parent rule comes before the others: nothing else is reported.
        registry.remove<Collider>(entity);
        require_reason(registry, entity, PhysicsIneligibility::HasParent);
    }
    SECTION("a missing Transform is reported before a parent") {
        registry.emplace<aurore::world::Parent>(entity,
                                                aurore::world::Parent{.parent = registry.create()});
        registry.remove<Transform>(entity);
        require_reason(registry, entity, PhysicsIneligibility::MissingTransform);
    }
    SECTION("value rules are checked transform, then rigid body, then collider") {
        registry.get<Transform>(entity).position.x = nan_value;
        registry.get<RigidBody>(entity).friction = -1.0F;
        registry.get<Collider>(entity).center.x = nan_value;
        require_reason(registry, entity, PhysicsIneligibility::InvalidTransform);
        registry.get<Transform>(entity).position.x = 0.0F;
        require_reason(registry, entity, PhysicsIneligibility::InvalidRigidBody);
        registry.get<RigidBody>(entity).friction = 0.5F;
        require_reason(registry, entity, PhysicsIneligibility::InvalidCollider);
    }
    SECTION("a collider without a rigid body") {
        registry.remove<RigidBody>(entity);
        require_reason(registry, entity, PhysicsIneligibility::MissingRigidBody);
    }
    SECTION("a rigid body without a collider") {
        registry.remove<Collider>(entity);
        require_reason(registry, entity, PhysicsIneligibility::MissingCollider);
    }
    SECTION("neither component") {
        registry.remove<RigidBody>(entity);
        registry.remove<Collider>(entity);
        require_reason(registry, entity, PhysicsIneligibility::MissingRigidBody);
    }
    SECTION("invalid transform") {
        auto& transform = registry.get<Transform>(entity);
        SECTION("nonfinite position") {
            transform.position.x = nan_value;
        }
        SECTION("nonfinite rotation") {
            transform.rotation.y = infinity;
        }
        SECTION("zero rotation") {
            transform.rotation = glm::quat{0.0F, 0.0F, 0.0F, 0.0F};
        }
        require_reason(registry, entity, PhysicsIneligibility::InvalidTransform);
    }
    SECTION("invalid rigid body") {
        auto& rigid_body = registry.get<RigidBody>(entity);
        SECTION("negative friction") {
            rigid_body.friction = -1.0F;
        }
        SECTION("nonfinite friction") {
            rigid_body.friction = nan_value;
        }
        SECTION("restitution above one") {
            rigid_body.restitution = 1.5F;
        }
        SECTION("negative restitution") {
            rigid_body.restitution = -0.1F;
        }
        SECTION("dynamic mass zero") {
            rigid_body.motion_type = MotionType::Dynamic;
            rigid_body.mass = 0.0F;
        }
        SECTION("dynamic mass nonfinite") {
            rigid_body.motion_type = MotionType::Dynamic;
            rigid_body.mass = infinity;
        }
        require_reason(registry, entity, PhysicsIneligibility::InvalidRigidBody);
    }
    SECTION("invalid collider") {
        auto& collider = registry.get<Collider>(entity);
        SECTION("nonfinite centre") {
            collider.center.z = -infinity;
        }
        SECTION("zero box axis") {
            std::get<BoxShape>(collider.shape).half_extents.y = 0.0F;
        }
        SECTION("negative box axis") {
            std::get<BoxShape>(collider.shape).half_extents.x = -1.0F;
        }
        SECTION("nonfinite box axis") {
            std::get<BoxShape>(collider.shape).half_extents.z = nan_value;
        }
        SECTION("zero sphere radius") {
            collider.shape = SphereShape{.radius = 0.0F};
        }
        SECTION("nonfinite sphere radius") {
            collider.shape = SphereShape{.radius = nan_value};
        }
        require_reason(registry, entity, PhysicsIneligibility::InvalidCollider);
    }
}

TEST_CASE("every ineligibility reason has its own message", "[physics][physics_eligibility]") {
    std::set<std::string_view> messages;
    for (const auto reason :
         {PhysicsIneligibility::MissingTransform, PhysicsIneligibility::HasParent,
          PhysicsIneligibility::HasCharacterController, PhysicsIneligibility::MissingRigidBody,
          PhysicsIneligibility::MissingCollider, PhysicsIneligibility::InvalidTransform,
          PhysicsIneligibility::InvalidRigidBody, PhysicsIneligibility::InvalidCollider}) {
        const std::string_view message = aurore::world::physics_ineligibility_message(reason);
        CHECK_FALSE(message.empty());
        messages.insert(message);
    }
    CHECK(messages.size() == 8);

    std::set<std::string_view> character_messages;
    for (const auto reason :
         {CharacterIneligibility::MissingTransform, CharacterIneligibility::HasParent,
          CharacterIneligibility::MissingCharacterController,
          CharacterIneligibility::InvalidTransform,
          CharacterIneligibility::InvalidCharacterController}) {
        const std::string_view message = aurore::world::character_ineligibility_message(reason);
        CHECK_FALSE(message.empty());
        character_messages.insert(message);
    }
    CHECK(character_messages.size() == 5);
}

TEST_CASE("an entity with a character controller is never a physics body (ADR-0028)",
          "[physics][physics_eligibility][character]") {
    Registry registry;
    const Entity entity = physics_entity(registry);
    REQUIRE(classify_physics_body(registry, entity).has_value());
    registry.emplace<CharacterController>(entity);
    require_reason(registry, entity, PhysicsIneligibility::HasCharacterController);
    SECTION("even with an invalid character controller") {
        registry.get<CharacterController>(entity).radius = nan_value;
        require_reason(registry, entity, PhysicsIneligibility::HasCharacterController);
    }
    SECTION("the parent rule is reported first") {
        registry.emplace<aurore::world::Parent>(entity,
                                                aurore::world::Parent{.parent = registry.create()});
        require_reason(registry, entity, PhysicsIneligibility::HasParent);
    }
}

TEST_CASE("classify_character accepts a valid root and names the first failing rule",
          "[physics_eligibility][character]") {
    Registry registry;
    const Entity entity = registry.create();
    registry.emplace<Transform>(entity);
    registry.emplace<CharacterController>(entity);
    const auto require_character_reason = [&](CharacterIneligibility reason) {
        const auto classified = classify_character(registry, entity);
        REQUIRE_FALSE(classified.has_value());
        CHECK(classified.error() == reason);
    };

    SECTION("valid, also with a body's components") {
        registry.emplace<RigidBody>(entity);
        registry.emplace<Collider>(entity);
        const auto classified = classify_character(registry, entity);
        REQUIRE(classified.has_value());
        CHECK(classified->transform == &registry.get<Transform>(entity));
        CHECK(classified->controller == &registry.get<CharacterController>(entity));
    }
    SECTION("no Transform") {
        registry.remove<Transform>(entity);
        require_character_reason(CharacterIneligibility::MissingTransform);
    }
    SECTION("a parent (root-only rule)") {
        registry.emplace<aurore::world::Parent>(entity,
                                                aurore::world::Parent{.parent = registry.create()});
        registry.get<CharacterController>(entity).radius = -1.0F;
        require_character_reason(CharacterIneligibility::HasParent);
    }
    SECTION("no character controller") {
        registry.remove<CharacterController>(entity);
        require_character_reason(CharacterIneligibility::MissingCharacterController);
    }
    SECTION("value rules: transform, then controller") {
        registry.get<Transform>(entity).position.y = infinity;
        registry.get<CharacterController>(entity).height = 0.1F;
        require_character_reason(CharacterIneligibility::InvalidTransform);
        registry.get<Transform>(entity).position.y = 0.0F;
        require_character_reason(CharacterIneligibility::InvalidCharacterController);
    }
    SECTION("a deleted entity") {
        registry.destroy(entity);
        require_character_reason(CharacterIneligibility::MissingTransform);
    }
}

TEST_CASE("character controller validity boundaries", "[physics_eligibility][character]") {
    using aurore::world::valid_character_controller;
    CHECK(valid_character_controller(CharacterController{}));
    // Boundaries that are valid: a sphere-shaped capsule, standing still, no jump, no step, the
    // highest speed.
    CHECK(valid_character_controller(CharacterController{.radius = 0.5F, .height = 1.0F}));
    CHECK(valid_character_controller(CharacterController{.walk_speed = 0.0F}));
    CHECK(valid_character_controller(
        CharacterController{.walk_speed = aurore::world::kMaxCharacterSpeed}));
    CHECK(valid_character_controller(
        CharacterController{.run_speed = aurore::world::kMaxCharacterSpeed}));
    CHECK(valid_character_controller(CharacterController{.run_speed = 0.0F}));
    CHECK(valid_character_controller(CharacterController{.acceleration = 1000.0F}));
    CHECK(valid_character_controller(CharacterController{.jump_height = 0.0F}));
    CHECK(valid_character_controller(CharacterController{.step_height = 0.0F}));
    CHECK(valid_character_controller(CharacterController{.max_slope_degrees = 89.9F}));

    CHECK_FALSE(valid_character_controller(CharacterController{.radius = 0.0F}));
    CHECK_FALSE(valid_character_controller(CharacterController{.radius = nan_value}));
    CHECK_FALSE(valid_character_controller(CharacterController{.radius = 0.5F, .height = 0.99F}));
    CHECK_FALSE(valid_character_controller(CharacterController{.height = infinity}));
    CHECK_FALSE(valid_character_controller(CharacterController{.walk_speed = -0.1F}));
    CHECK_FALSE(valid_character_controller(CharacterController{.walk_speed = 20.01F}));
    CHECK_FALSE(valid_character_controller(CharacterController{.run_speed = -0.1F}));
    CHECK_FALSE(valid_character_controller(CharacterController{.run_speed = 20.01F}));
    CHECK_FALSE(valid_character_controller(CharacterController{.run_speed = nan_value}));
    CHECK_FALSE(valid_character_controller(CharacterController{.acceleration = -0.1F}));
    CHECK_FALSE(valid_character_controller(CharacterController{.acceleration = infinity}));
    CHECK_FALSE(valid_character_controller(CharacterController{.jump_height = -0.1F}));
    CHECK_FALSE(valid_character_controller(CharacterController{.max_slope_degrees = 0.0F}));
    CHECK_FALSE(valid_character_controller(CharacterController{.max_slope_degrees = 90.0F}));
    CHECK_FALSE(valid_character_controller(CharacterController{.step_height = -0.01F}));
    CHECK_FALSE(valid_character_controller(CharacterController{.step_height = nan_value}));
}

TEST_CASE("physics value validity boundaries", "[physics][physics_eligibility]") {
    using aurore::world::valid_collider;
    using aurore::world::valid_rigid_body;

    CHECK(valid_rigid_body(RigidBody{.friction = 0.0F, .restitution = 1.0F}));
    CHECK(valid_rigid_body(RigidBody{.motion_type = MotionType::Dynamic, .mass = 1.0e-6F}));
    CHECK_FALSE(valid_rigid_body(RigidBody{.friction = -1.0e-6F}));
    CHECK_FALSE(valid_rigid_body(RigidBody{.restitution = 1.0001F}));
    CHECK(valid_collider(Collider{.shape = BoxShape{.half_extents = {1.0e-6F, 1.0F, 1.0F}}}));
    CHECK(valid_collider(Collider{.center = {1.0e6F, -1.0e6F, 0.0F}}));
    CHECK_FALSE(valid_collider(Collider{.center = {nan_value, 0.0F, 0.0F}}));
    CHECK_FALSE(valid_collider(Collider{.shape = SphereShape{.radius = -1.0F}}));
}
