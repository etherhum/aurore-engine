#include "aurore/simulation/character_system.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/world/physics_eligibility.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/gtc/quaternion.hpp>
#include <numbers>
#include <optional>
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

bool same_capsule(const world::CharacterController& a,
                  const world::CharacterController& b) noexcept {
    return a.radius == b.radius && a.height == b.height &&
           a.max_slope_degrees == b.max_slope_degrees && a.step_height == b.step_height;
}

// The yaw about +Y whose front (local -Z) points along the horizontal (x, z); planar_move_direction
// maps yaw y to the front (-sin y, 0, -cos y).
float yaw_of(float x, float z) noexcept {
    return std::atan2(-x, -z);
}

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kFullTurn = 2.0F * kPi;
// Below this horizontal length a direction or a front has no yaw.
constexpr float kNoHorizontal = 1e-6F;
// A turn this close to a half-turn is one: atan2 may return -pi one unit in the last place short
// (Apple's does), and rounding must not choose the side.
constexpr float kHalfTurnTolerance = 1e-6F;

core::Vec3 horizontal(const core::Vec3& v) noexcept {
    return {v.x, 0.0F, v.z};
}

// The horizontal motion that the ground alone leaves of a velocity: on a slope the character slides
// along the surface, so it advances less than asked.
core::Vec3 along_ground(const core::Vec3& velocity, const core::Vec3& normal) noexcept {
    return horizontal(velocity - std::min(glm::dot(velocity, normal), 0.0F) * normal);
}

} // namespace

glm::quat character_facing(const glm::quat& current, core::Vec3 direction,
                           float max_step_radians) noexcept {
    if (std::hypot(direction.x, direction.z) <= kNoHorizontal) {
        return current;
    }
    const core::Vec3 front = current * core::Vec3{0.0F, 0.0F, -1.0F};
    const float from =
        std::hypot(front.x, front.z) <= kNoHorizontal ? 0.0F : yaw_of(front.x, front.z);
    float delta = yaw_of(direction.x, direction.z) - from;
    // Into (-pi, pi]: the shorter arc, a half-turn counter-clockwise.
    while (delta > kPi) {
        delta -= kFullTurn;
    }
    while (delta <= -kPi + kHalfTurnTolerance) {
        delta += kFullTurn;
    }
    const float step = std::clamp(delta, -max_step_radians, max_step_radians);
    return glm::angleAxis(from + step, core::Vec3{0.0F, 1.0F, 0.0F});
}

core::Vec3 planar_move_direction(input::Axis2 move, float reference_yaw_radians) noexcept {
    const float sine = std::sin(reference_yaw_radians);
    const float cosine = std::cos(reference_yaw_radians);
    const core::Vec3 forward{-sine, 0.0F, -cosine};
    const core::Vec3 right{cosine, 0.0F, -sine};
    return move.x * right + move.y * forward;
}

core::Vec3 kept_velocity(const core::Vec3& requested, const physics::CharacterState& from,
                         const physics::CharacterState& moved) noexcept {
    const core::Vec3 asked = horizontal(requested);
    const core::Vec3 motion = horizontal(moved.velocity);
    core::Vec3 kept{0.0F, 0.0F, 0.0F};
    const auto keep_longer = [&kept](const core::Vec3& other) {
        if (glm::dot(other, other) > glm::dot(kept, kept)) {
            kept = other;
        }
    };
    // The tick began on one surface and ended on another at the foot and the top of a slope.
    for (const core::Vec3& normal : {from.ground_normal, moved.ground_normal}) {
        const core::Vec3 taken = along_ground(requested, normal) - motion;
        keep_longer(glm::dot(taken, asked) > 0.0F ? asked - taken : asked);
    }
    // The capsule rides over the edge of a step as up a slope of its own, which the height gained
    // tells: on a slope, asked = motion + rise^2 / motion.
    const float rise = (moved.position.y - from.position.y) / kTickSeconds;
    if (const float speed = glm::length(motion); rise > 0.0F && speed > kNoHorizontal) {
        keep_longer(motion * (1.0F + (rise * rise) / (speed * speed)));
    }
    const float limit = glm::length(asked);
    const float length = glm::length(kept);
    return length > limit ? kept * (limit / length) : kept;
}

core::Vec3 character_velocity(const physics::CharacterState& previous,
                              const input::ActionState& actions,
                              const world::CharacterController& controller,
                              float reference_yaw_radians) noexcept {
    constexpr float gravity = physics::kGravityMetersPerSecondSquared;
    const float speed = actions.run ? controller.run_speed : controller.walk_speed;
    core::Vec3 wanted = planar_move_direction(actions.move, reference_yaw_radians) * speed;
    if (controller.acceleration > 0.0F) {
        // As far toward the input's velocity as one tick allows.
        const core::Vec3 current = horizontal(previous.velocity);
        const float gap = glm::length(wanted - current);
        const float step = controller.acceleration * kTickSeconds;
        if (gap > step) {
            wanted = current + (wanted - current) * (step / gap);
        }
    }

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

void CharacterSystem::create(ecs::Entity entity, const world::Transform& transform,
                             const world::CharacterController& controller) {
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
    move_direction_ = core::Vec3{0.0F, 0.0F, 0.0F};
    walked_from_.reset();
}

void CharacterSystem::spawn() {
    reset();

    std::vector<std::uint32_t> indices =
        registry_.pool_for<world::CharacterController>().entities();
    std::ranges::sort(indices);
    std::vector<ecs::Entity> candidates;
    candidates.reserve(indices.size());
    for (const std::uint32_t index : indices) {
        candidates.push_back(ecs::Entity{index, registry_.generation_of(index)});
    }

    const auto chosen = std::ranges::find_if(candidates, [&](ecs::Entity entity) {
        return world::classify_character(registry_, entity).has_value();
    });
    for (const ecs::Entity entity : candidates) {
        if (chosen != candidates.end() && entity == *chosen) {
            continue;
        }
        if (const auto classified = world::classify_character(registry_, entity); !classified) {
            AURORE_LOG_WARN("Simulation", "Ignoring the character of {}: {}",
                            describe(registry_, entity),
                            world::character_ineligibility_message(classified.error()));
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
    if (registry_.has<world::RigidBody>(entity) || registry_.has<world::Collider>(entity)) {
        AURORE_LOG_WARN("Simulation",
                        "The character of {} also has a Rigid Body or Collider: it moves as a "
                        "character and is not a physics body",
                        describe(registry_, entity));
    }
    const auto components = *world::classify_character(registry_, entity);
    create(entity, *components.transform, *components.controller);
}

void CharacterSystem::before_tick(const input::ActionState& tick_actions) {
    if (entity_ == ecs::kNullEntity) {
        return;
    }
    const auto classified = world::classify_character(registry_, entity_);
    if (!classified) {
        AURORE_LOG_WARN(
            "Simulation", "{} is no longer the character: {}", describe(registry_, entity_),
            registry_.valid(entity_) ? world::character_ineligibility_message(classified.error())
                                     : std::string_view("the entity was deleted."));
        reset();
        return;
    }
    const world::Transform& transform = *classified->transform;
    const world::CharacterController& controller = *classified->controller;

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

    physics::CharacterState state = backend_.get_character_state(character_);
    const bool on_ground = state.ground == physics::GroundState::OnGround;
    const physics::CharacterState now = state;
    if (on_ground && walked_from_.has_value()) {
        const core::Vec3 kept = kept_velocity(requested_, *walked_from_, state);
        state.velocity = {kept.x, state.velocity.y, kept.z};
    }
    requested_ = character_velocity(state, tick_actions, controller_, reference_yaw_);
    // At rest it presses straight onto the ground: a downward velocity would slide it down a slope.
    const bool rests =
        on_ground && horizontal(requested_) == core::Vec3{0.0F} && requested_.y < 0.0F;
    backend_.set_character_velocity(character_,
                                    rests ? requested_.y * state.ground_normal : requested_);
    walked_from_ = on_ground ? std::optional(now) : std::nullopt;
    move_direction_ = planar_move_direction(tick_actions.move, reference_yaw_);
}

void CharacterSystem::after_tick() {
    if (entity_ == ecs::kNullEntity || !registry_.has<world::Transform>(entity_)) {
        return;
    }
    const core::Vec3 feet = backend_.get_character_state(character_).position;
    world::Transform& transform = registry_.get<world::Transform>(entity_);
    transform.position = feet;
    written_position_ = feet;
    constexpr float max_step = kCharacterTurnRateDegreesPerSecond * (kPi / 180.0F) * kTickSeconds;
    transform.rotation = character_facing(transform.rotation, move_direction_, max_step);
    move_direction_ = core::Vec3{0.0F, 0.0F, 0.0F};
}

physics::CharacterState CharacterSystem::state() const {
    return entity_ != ecs::kNullEntity ? backend_.get_character_state(character_)
                                       : physics::CharacterState{};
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
