#include <aurore/animation/locomotion.hpp>
#include <aurore/ecs/registry.hpp>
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

std::optional<animation::LocomotionClips> clips(const ecs::Registry& /*registry*/,
                                                ecs::Entity /*entity*/) {
    return animation::LocomotionClips{.idle = &kIdle, .walk = &kWalk, .run = &kWalk};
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
    CHECK(states.state(character, 1.0F) == animation::LocomotionState{});
    // The fall adds nothing to the steps.
    constexpr int kTicks = 15;
    for (int tick = 0; tick < kTicks; ++tick) {
        states.after_tick(registry, character, {0.0F, -9.0F, 2.0F}, clips);
    }
    CHECK(states.state(character, 1.0F).cycle == Approx(0.25F)); // 0.5 m of 2 m
    CHECK(states.state(character, 1.0F).moving == 1.0F);
    CHECK(states.state(below, 1.0F).cycle == Approx(0.125F)); // twice as large, half the steps
    CHECK(states.state(other, 1.0F).moving == 0.0F);
    CHECK(states.state(other, 1.0F).idle == Approx(0.25F / 4.0F));
    // Between the ticks.
    CHECK(states.state(character, 0.5F).cycle == Approx(0.25F - (0.5F / 60.0F)));

    // Without its model it is forgotten, and so is everything at a reset.
    states.after_tick(registry, character, {2.0F, 0.0F, 0.0F},
                      [&](const ecs::Registry& all, ecs::Entity entity) {
                          return entity == character ? std::nullopt : clips(all, entity);
                      });
    CHECK(states.state(character, 1.0F) == animation::LocomotionState{});
    CHECK(states.state(other, 1.0F).idle > 0.0F);
    states.reset();
    CHECK(states.state(other, 1.0F) == animation::LocomotionState{});
}
