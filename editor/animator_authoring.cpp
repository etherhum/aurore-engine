#include "animator_authoring.hpp"

#include <aurore/animation/clip.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/ecs/view.hpp>

#include <algorithm>

#include "edit_history.hpp"
#include "material_authoring.hpp"

namespace aurore::editor {

namespace {

// Gives the entity `animator` (nullopt: none) as one entry.
void apply_and_record(ecs::Registry& registry, EditHistory& history, ecs::Entity entity,
                      std::optional<world::Animator> animator) {
    const PhysicsState before = capture_physics(registry, entity);
    PhysicsState after = before;
    after.animator = std::move(animator);
    apply_physics(registry, entity, after);
    history.record_physics(entity, before, after);
}

[[nodiscard]] bool has_animator(const ecs::Registry& registry, ecs::Entity entity) {
    return registry.valid(entity) && registry.has<world::Animator>(entity);
}

} // namespace

bool add_animator(ecs::Registry& registry, EditHistory& history, ecs::Entity entity) {
    if (!registry.valid(entity) || has_animator(registry, entity)) {
        return false;
    }
    apply_and_record(registry, history, entity, world::Animator{});
    return true;
}

bool remove_animator(ecs::Registry& registry, EditHistory& history, ecs::Entity entity) {
    if (!has_animator(registry, entity)) {
        return false;
    }
    apply_and_record(registry, history, entity, std::nullopt);
    return true;
}

bool set_animator_clip(ecs::Registry& registry, EditHistory& history, ecs::Entity entity,
                       const world::AnimatorRole& role, std::string_view clip) {
    if (!has_animator(registry, entity)) {
        return false;
    }
    world::Animator animator = registry.get<world::Animator>(entity);
    if (animator.*role.clip == clip) {
        return false;
    }
    animator.*role.clip = clip;
    apply_and_record(registry, history, entity, std::move(animator));
    return true;
}

std::optional<SkinnedModel> animated_model(const ecs::Registry& registry, const SceneAssets& assets,
                                           ecs::Entity entity) {
    if (!has_animator(registry, entity)) {
        return std::nullopt;
    }
    std::optional<SkinnedModel> model = skinned_model(registry, assets, entity);
    return model.has_value() && model->entity == entity ? model : std::nullopt;
}

bool clip_missing(const SceneAssets& assets, core::AssetId mesh, std::string_view clip) {
    const std::vector<animation::Clip>* const clips = assets.find_animation(mesh).clips;
    return !clip.empty() && clips != nullptr &&
           !std::ranges::contains(*clips, clip, &animation::Clip::name);
}

std::size_t MissingClips::report(const ecs::Registry& registry, const SceneAssets& assets) {
    std::size_t logged = 0;
    for (const auto& [entity, animator] : ecs::ConstView<world::Animator>(registry)) {
        const std::optional<SkinnedModel> model = animated_model(registry, assets, entity);
        if (!model.has_value()) {
            continue;
        }
        for (const world::AnimatorRole& role : world::kAnimatorRoles) {
            const std::string& clip = animator.*role.clip;
            if (!clip_missing(assets, model->mesh, clip)) {
                continue;
            }
            std::pair<core::AssetId, std::string> missing{model->mesh, clip};
            if (std::ranges::contains(reported_, missing)) {
                continue;
            }
            AURORE_LOG_WARN("Editor",
                            "The model {} has no clip named \"{}\" ({} of entity {}); the name is "
                            "kept and another clip plays",
                            asset_label(assets, model->mesh), clip, role.label, entity.index);
            reported_.push_back(std::move(missing));
            ++logged;
        }
    }
    return logged;
}

} // namespace aurore::editor
