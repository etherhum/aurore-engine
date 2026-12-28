#include "character_animation.hpp"

#include <aurore/ecs/view.hpp>
#include <aurore/world/animator.hpp>

#include <algorithm>
#include <cstddef>

#include "animation_preview.hpp"
#include "animator_authoring.hpp"

namespace aurore::editor {

namespace {

[[nodiscard]] const animation::Clip* clip_of(const std::vector<animation::Clip>& clips,
                                             const world::Animator& animator, std::size_t role) {
    while (true) {
        const world::AnimatorRole& played = world::kAnimatorRoles.at(role);
        const auto found = std::ranges::find(clips, animator.*played.clip, &animation::Clip::name);
        if (found != clips.end()) {
            return &*found;
        }
        if (played.fallback == role) {
            return nullptr;
        }
        role = played.fallback;
    }
}

} // namespace

std::optional<animation::CharacterClips>
character_clips(const ecs::Registry& registry, const SceneAssets& assets, ecs::Entity entity) {
    const std::optional<SkinnedModel> model = animated_model(registry, assets, entity);
    if (!model.has_value()) {
        return std::nullopt;
    }
    const std::vector<animation::Clip>& clips = *assets.find_animation(model->mesh).clips;
    const auto& animator = registry.get<world::Animator>(entity);
    const animation::CharacterClips played{.ground = {.idle = clip_of(clips, animator, 0),
                                                      .walk = clip_of(clips, animator, 1),
                                                      .run = clip_of(clips, animator, 2)},
                                           .jump = clip_of(clips, animator, 3),
                                           .fall = clip_of(clips, animator, 4),
                                           .land = clip_of(clips, animator, 5)};
    const auto all = {played.ground.idle, played.ground.walk, played.ground.run,
                      played.jump,        played.fall,        played.land};
    return std::ranges::any_of(all, [](const animation::Clip* clip) { return clip != nullptr; })
               ? std::optional(played)
               : std::nullopt;
}

std::vector<PosedModel> play_poses(const ecs::Registry& registry, const SceneAssets& assets,
                                   const simulation::AnimationStates& states, float alpha) {
    std::vector<PosedModel> poses;
    for (const auto& [entity, animator] : ecs::ConstView<world::Animator>(registry)) {
        if (const auto clips = character_clips(registry, assets, entity)) {
            const SkinnedModel model = *animated_model(registry, assets, entity);
            const animation::Skeleton& skeleton = *assets.find_animation(model.mesh).skeleton;
            const simulation::AnimationStates::Ticks ticks = states.of(entity);
            poses.push_back(posed_model(
                model, skeleton,
                animation::character_pose(skeleton, *clips, ticks.previous, ticks.current, alpha)));
        }
    }
    return poses;
}

} // namespace aurore::editor
