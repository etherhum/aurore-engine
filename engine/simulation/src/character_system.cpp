#include "aurore/simulation/character_system.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/scene/physics_eligibility.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace aurore::simulation {
namespace {

constexpr auto kTickSeconds = static_cast<float>(physics::kFixedTickSeconds);

// "entity 4 (\"Player\")", or "entity 4" without a name.
std::string describe(const ecs::Registry& registry, ecs::Entity entity) {
    std::string text = "entity " + std::to_string(entity.index);
    if (registry.has<ecs::Name>(entity)) {
        text += " (\"" + registry.get<ecs::Name>(entity).value + "\")";
    }
    return text;
}

bool same_capsule(const ecs::CharacterController& a, const ecs::CharacterController& b) noexcept {
    return a.radius == b.radius && a.height == b.height &&
           a.max_slope_degrees == b.max_slope_degrees && a.step_height == b.step_height;
}

} // namespace

core::Vec3 planar_move_direction(input::Axis2 move, float reference_yaw_radians) noexcept {
    const float sine = std::sin(reference_yaw_radians);
    const float cosine = std::cos(reference_yaw_radians);
    const core::Vec3 forward{-sine, 0.0F, -cosine};
    const core::Vec3 right{cosine, 0.0F, -sine};
    return move.x * right + move.y * forward;
}

core::Vec3 character_velocity(const physics::CharacterState& previous,
                              const input::ActionState& actions,
                              const ecs::CharacterController& controller,
                              float reference_yaw_radians) noexcept {
    constexpr float gravity = physics::kGravityMetersPerSecondSquared;
    const core::Vec3 wanted =
        planar_move_direction(actions.move, reference_yaw_radians) * controller.walk_speed;

    if (previous.ground == physics::GroundState::OnGround) {
        float vertical = -gravity * kTickSeconds;
        if (actions.jump.pressed) {
            vertical = std::sqrt(2.0F * gravity * controller.jump_height);
        }
        return {wanted.x, vertical, wanted.z};
    }

    const float vertical = previous.velocity.y - (gravity * kTickSeconds);
    const float x = previous.velocity.x + (kCharacterAirControl * (wanted.x - previous.velocity.x));
    const float z = previous.velocity.z + (kCharacterAirControl * (wanted.z - previous.velocity.z));
    return {x, vertical, z};
}

CharacterSystem::CharacterSystem(ecs::Registry& registry, physics::PhysicsBackend& backend)
    : registry_(registry), backend_(backend) {}

CharacterSystem::~CharacterSystem() {
    reset();
}

void CharacterSystem::create(ecs::Entity entity, const ecs::Transform& transform,
                             const ecs::CharacterController& controller) {
    const physics::CharacterDesc desc{
        .position = transform.position,
        .radius = controller.radius,
        .height = controller.height,
        .max_slope_degrees = controller.max_slope_degrees,
        .step_height = controller.step_height,
    };
    character_ = backend_.create_character(desc);
    entity_ = entity;
    controller_ = controller;
    written_position_ = transform.position;
}

void CharacterSystem::spawn() {
    reset();

    std::vector<std::uint32_t> indices = registry_.pool_for<ecs::CharacterController>().entities();
    std::ranges::sort(indices);
    std::vector<ecs::Entity> candidates;
    candidates.reserve(indices.size());
    for (const std::uint32_t index : indices) {
        candidates.push_back(ecs::Entity{index, registry_.generation_of(index)});
    }

    const auto chosen = std::ranges::find_if(candidates, [&](ecs::Entity entity) {
        return scene::classify_character(registry_, entity).has_value();
    });
    for (const ecs::Entity entity : candidates) {
        if (chosen != candidates.end() && entity == *chosen) {
            continue;
        }
        if (const auto classified = scene::classify_character(registry_, entity); !classified) {
            AURORE_LOG_WARN("Simulation", "Ignoring the character of {}: {}",
                            describe(registry_, entity),
                            scene::character_ineligibility_message(classified.error()));
        } else {
            AURORE_LOG_WARN("Simulation",
                            "Ignoring the character of {}: Play accepts one character and uses {}",
                            describe(registry_, entity), describe(registry_, *chosen));
        }
    }
    if (chosen == candidates.end()) {
        return;
    }

    const ecs::Entity entity = *chosen;
    if (registry_.has<ecs::RigidBody>(entity) || registry_.has<ecs::Collider>(entity)) {
        AURORE_LOG_WARN("Simulation",
                        "The character of {} also has a Rigid Body or Collider: it moves as a "
                        "character and is not a physics body",
                        describe(registry_, entity));
    }
    const auto components = *scene::classify_character(registry_, entity);
    create(entity, *components.transform, *components.controller);
}

void CharacterSystem::before_tick(const input::ActionState& tick_actions) {
    if (entity_ == ecs::kNullEntity) {
        return;
    }
    const auto classified = scene::classify_character(registry_, entity_);
    if (!classified) {
        AURORE_LOG_WARN(
            "Simulation", "{} is no longer the character: {}", describe(registry_, entity_),
            registry_.valid(entity_) ? scene::character_ineligibility_message(classified.error())
                                     : std::string_view("the entity was deleted."));
        reset();
        return;
    }
    const ecs::Transform& transform = *classified->transform;
    const ecs::CharacterController& controller = *classified->controller;

    if (!same_capsule(controller_, controller)) {
        const ecs::Entity entity = entity_;
        reset();
        create(entity, transform, controller);
    } else {
        controller_ = controller;
        if (transform.position != written_position_) {
            backend_.set_character_position(character_, transform.position);
            written_position_ = transform.position;
        }
    }

    const physics::CharacterState state = backend_.get_character_state(character_);
    backend_.set_character_velocity(
        character_, character_velocity(state, tick_actions, controller_, reference_yaw_));
}

void CharacterSystem::after_tick() {
    if (entity_ == ecs::kNullEntity || !registry_.has<ecs::Transform>(entity_)) {
        return;
    }
    const core::Vec3 feet = backend_.get_character_state(character_).position;
    registry_.get<ecs::Transform>(entity_).position = feet;
    written_position_ = feet;
}

void CharacterSystem::reset() {
    if (entity_ == ecs::kNullEntity) {
        return;
    }
    const physics::CharacterHandle character = character_;
    entity_ = ecs::kNullEntity;
    character_ = {};
    backend_.destroy_character(character);
}

} // namespace aurore::simulation
