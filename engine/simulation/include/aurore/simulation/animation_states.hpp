#pragma once

#include <aurore/animation/locomotion.hpp>
#include <aurore/core/math.hpp>
#include <aurore/ecs/entity.hpp>

#include <cstddef>
#include <functional>
#include <optional>
#include <unordered_map>

namespace aurore::ecs {
class Registry;
}

namespace aurore::simulation {

// How each entity with a world::Animator moves in Play (ADR-0057 Decision 7), with the ticks of
// the simulation. Runtime only: it never changes the registry, and nothing here is saved.
class AnimationStates final {
public:
    // The clips that the Animator of an entity plays; none while its model is not loaded.
    using ClipSource =
        std::function<std::optional<animation::LocomotionClips>(const ecs::Registry&, ecs::Entity)>;

    // After a tick, in which `character` moved at `velocity`. An Animator on it or below it walks
    // and runs at that speed over the ground; every other one plays its idle.
    void after_tick(const ecs::Registry& registry, ecs::Entity character,
                    const core::Vec3& velocity, const ClipSource& clips);

    // Between the last two ticks, `alpha` as for DisplayPoses. The first frame of the idle for an
    // entity that has seen no tick.
    [[nodiscard]] animation::LocomotionState state(ecs::Entity entity, float alpha) const;

    // Forgets everything (Play start and Stop).
    void reset() noexcept {
        records_.clear();
    }

private:
    struct EntityHash {
        std::size_t operator()(ecs::Entity entity) const noexcept;
    };
    struct Record {
        animation::LocomotionState previous;
        animation::LocomotionState current;
    };
    std::unordered_map<ecs::Entity, Record, EntityHash> records_;
};

} // namespace aurore::simulation
