#pragma once

#include <aurore/animation/character_motion.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/physics/character.hpp>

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
        std::function<std::optional<animation::CharacterClips>(const ecs::Registry&, ecs::Entity)>;

    // After a tick, which left `character` in the state `body`. An Animator on it or below it moves
    // as it does over the ground and in the air; every other one plays its idle.
    void after_tick(const ecs::Registry& registry, ecs::Entity character,
                    const physics::CharacterState& body, const ClipSource& clips);

    // After the last two ticks, for a display between them.
    struct Ticks {
        animation::CharacterMotion previous{};
        animation::CharacterMotion current{};
    };
    // The first frame of the idle for an entity that has seen no tick.
    [[nodiscard]] Ticks of(ecs::Entity entity) const;

    // Forgets everything (Play start and Stop).
    void reset() noexcept {
        records_.clear();
    }

private:
    struct EntityHash {
        std::size_t operator()(ecs::Entity entity) const noexcept;
    };
    std::unordered_map<ecs::Entity, Ticks, EntityHash> records_;
};

} // namespace aurore::simulation
