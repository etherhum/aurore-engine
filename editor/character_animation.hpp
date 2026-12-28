#pragma once

// The skinned models of the scene in Play (ADR-0057 Decision 7): their clips by the names of the
// Animator, and their poses from the states of the simulation.

#include <aurore/animation/character_motion.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/simulation/animation_states.hpp>

#include <optional>
#include <vector>

#include "scene_assets.hpp"
#include "scene_draws.hpp"

namespace aurore::editor {

// What the Animator of `entity` plays: a role without a clip in the model has that of its fallback.
// nullopt when it moves no loaded model or names no clip of it.
[[nodiscard]] std::optional<animation::CharacterClips>
character_clips(const ecs::Registry& registry, const SceneAssets& assets, ecs::Entity entity);

// Every model that has them, at `alpha` between the last two ticks.
[[nodiscard]] std::vector<PosedModel> play_poses(const ecs::Registry& registry,
                                                 const SceneAssets& assets,
                                                 const simulation::AnimationStates& states,
                                                 float alpha);

} // namespace aurore::editor
