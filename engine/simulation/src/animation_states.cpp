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
                                 const core::Vec3& velocity, const ClipSource& clips) {
    std::unordered_map<ecs::Entity, Record, EntityHash> records;
    const float ground_speed = std::hypot(velocity.x, velocity.z);
    for (const auto& [entity, animator] : ecs::ConstView<world::Animator>(registry)) {
        const std::optional<animation::LocomotionClips> played =
            clips ? clips(registry, entity) : std::nullopt;
        if (!played.has_value()) {
            continue;
        }
        const float scale = scale_with(registry, entity, character).value_or(0.0F);
        const float speed = scale > 0.0F ? ground_speed / scale : 0.0F;
        const auto known = records_.find(entity);
        const animation::LocomotionState last =
            known != records_.end() ? known->second.current : animation::LocomotionState{};
        records.emplace(entity,
                        Record{.previous = last,
                               .current = animation::advance(last, *played, speed, kTickSeconds)});
    }
    records_ = std::move(records);
}

animation::LocomotionState AnimationStates::state(ecs::Entity entity, float alpha) const {
    const auto known = records_.find(entity);
    return known != records_.end()
               ? animation::blend(known->second.previous, known->second.current, alpha)
               : animation::LocomotionState{};
}

} // namespace aurore::simulation
