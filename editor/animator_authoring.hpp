#pragma once

// The Animator of a character in the editor (ADR-0057 Decision 3): the operations of the Inspector,
// each applied and recorded as one PhysicsEdit, and what is wrong with the clips that it names.
// ImGui-free; the widgets live in inspector_animator.cpp.

#include <aurore/core/asset_id.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/world/animator.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "animation_preview.hpp"
#include "scene_assets.hpp"

namespace aurore::editor {

class EditHistory;

// Each returns false and records nothing when there is nothing to do: an invalid entity, the
// component already there or absent, or the same name.
bool add_animator(ecs::Registry& registry, EditHistory& history, ecs::Entity entity);
bool remove_animator(ecs::Registry& registry, EditHistory& history, ecs::Entity entity);
bool set_animator_clip(ecs::Registry& registry, EditHistory& history, ecs::Entity entity,
                       const world::AnimatorRole& role, std::string_view clip);

// The model that the Animator of `entity` moves: its own mesh or that of its children. nullopt
// without an Animator, without a skinned model, while the model loads, and on a part of a model.
[[nodiscard]] std::optional<SkinnedModel>
animated_model(const ecs::Registry& registry, const SceneAssets& assets, ecs::Entity entity);

// Whether the loaded model `mesh` has clips but none named `clip`. An empty name is never missing.
[[nodiscard]] bool clip_missing(const SceneAssets& assets, core::AssetId mesh,
                                std::string_view clip);

// Logs each name that an Animator gives and its model does not have, once per editor session. To
// be called every frame: a model arrives some time after its scene.
class MissingClips {
public:
    // How many it logged now.
    std::size_t report(const ecs::Registry& registry, const SceneAssets& assets);

private:
    std::vector<std::pair<core::AssetId, std::string>> reported_;
};

} // namespace aurore::editor
