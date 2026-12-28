#include <aurore/animation/character_motion.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/physics/character.hpp>
#include <aurore/simulation/animation_states.hpp>
#include <aurore/world/animator.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <optional>

using namespace aurore;
using Catch::Approx;
using simulation::AnimationStates;

namespace {

// Steps of 2 m at 2 m/s, and an idle of 4 s.
const animation::Clip kIdle{.name = "idle", .duration = 4.0F};
const animation::Clip kWalk{.name = "walk", .duration = 1.0F, .gait = {.speed = 2.0F}};

std::optional<animation::CharacterClips> clips(const ecs::Registry& /*registry*/,
                                               ecs::Entity /*entity*/) {
    return animation::CharacterClips{.ground = {.idle = &kIdle, .walk = &kWalk, .run = &kWalk}};
}

ecs::Entity model(ecs::Registry& registry, float scale) {
    const ecs::Entity entity = registry.create();
    registry.emplace<world::Transform>(entity, world::Transform{.scale = core::Vec3{scale}});
    registry.emplace<world::Animator>(entity, world::Animator{});
    return entity;
}

} // namespace

TEST_CASE("a model walks with the character that it stands on", "[simulation][animation]") {
    ecs::Registry registry;
    const ecs::Entity character = model(registry, 1.0F);
    const ecs::Entity below = model(registry, 2.0F);
    world::set_parent(registry, below, character);
    const ecs::Entity other = model(registry, 1.0F);

    AnimationStates states;
    const auto now = [&](ecs::Entity entity) { return states.of(entity).current; };
    CHECK(now(character) == animation::CharacterMotion{});
    constexpr int kTicks = 15;
    const physics::CharacterState body{.velocity = {0.0F, -9.0F, 2.0F},
                                       .ground = physics::GroundState::OnGround};
    for (int tick = 0; tick < kTicks; ++tick) {
        states.after_tick(registry, character, body, clips);
    }
    // The speed downwards adds nothing to the steps.
    CHECK(now(character).ground.cycle == Approx(0.25F)); // 0.5 m of 2 m
    CHECK(now(character).ground.moving == 1.0F);
    CHECK(now(below).ground.cycle == Approx(0.125F)); // twice as large, half the steps
    CHECK(now(other).ground.moving == 0.0F);
    CHECK(now(other).ground.idle == Approx(0.25F / 4.0F));
    // The tick before.
    CHECK(states.of(character).previous.ground.cycle == Approx(0.25F - (1.0F / 60.0F)));

    // In the air the character alone is there.
    states.after_tick(registry, character, {.ground = physics::GroundState::InAir}, clips);
    CHECK(now(character).air > 0.0F);
    CHECK(now(below).air > 0.0F);
    CHECK(now(other).air == 0.0F);

    // Without its model it is forgotten, and so is everything at a reset.
    states.after_tick(registry, character, body, [&](const ecs::Registry& all, ecs::Entity entity) {
        return entity == character ? std::nullopt : clips(all, entity);
    });
    CHECK(now(character) == animation::CharacterMotion{});
    CHECK(now(other).ground.idle > 0.0F);
    states.reset();
    CHECK(now(other) == animation::CharacterMotion{});
}
