#include "aurore/simulation/animation_states.hpp"

#include <aurore/ecs/registry.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/physics/physics_backend.hpp>
#include <aurore/world/animator.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>

#include <cmath>
#include <cstdint>
#include <utility>

namespace aurore::simulation {

namespace {

constexpr auto kTickSeconds = static_cast<float>(physics::kFixedTickSeconds);

// The size of a model that stands on `entity`, if it moves with `character`: a larger one makes
// longer steps. nullopt for a model that does not.
[[nodiscard]] std::optional<float> scale_with(const ecs::Registry& registry, ecs::Entity entity,
                                              ecs::Entity character) {
    float scale = 1.0F;
    bool below = false;
    while (registry.valid(entity)) {
        below = below || entity == character;
        if (registry.has<world::Transform>(entity)) {
            scale *= std::abs(registry.get<world::Transform>(entity).scale.z);
        }
        entity = registry.has<world::Parent>(entity) ? registry.get<world::Parent>(entity).parent
                                                     : ecs::kNullEntity;
    }
    return below ? std::optional(scale) : std::nullopt;
}

} // namespace

std::size_t AnimationStates::EntityHash::operator()(ecs::Entity entity) const noexcept {
    const auto identity = (static_cast<std::uint64_t>(entity.generation) << 32) | entity.index;
    return std::hash<std::uint64_t>{}(identity);
}

void AnimationStates::after_tick(const ecs::Registry& registry, ecs::Entity character,
                                 const physics::CharacterState& body, const ClipSource& clips) {
    std::unordered_map<ecs::Entity, Ticks, EntityHash> records;
    for (const auto& [entity, animator] : ecs::ConstView<world::Animator>(registry)) {
        const std::optional<animation::CharacterClips> played =
            clips ? clips(registry, entity) : std::nullopt;
        if (!played.has_value()) {
            continue;
        }
        animation::BodyMotion motion;
        if (const float scale = scale_with(registry, entity, character).value_or(0.0F);
            scale > 0.0F) {
            motion = {.speed = std::hypot(body.velocity.x, body.velocity.z) / scale,
                      .rise = body.velocity.y,
                      .in_air = body.ground == physics::GroundState::InAir};
        }
        const animation::CharacterMotion last = of(entity).current;
        records.emplace(entity,
                        Ticks{.previous = last,
                              .current = animation::advance(last, *played, motion, kTickSeconds)});
    }
    records_ = std::move(records);
}

AnimationStates::Ticks AnimationStates::of(ecs::Entity entity) const {
    const auto known = records_.find(entity);
    return known != records_.end() ? known->second : Ticks{};
}

} // namespace aurore::simulation
