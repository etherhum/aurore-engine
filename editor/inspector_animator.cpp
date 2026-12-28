#include <aurore/animation/clip.hpp>
#include <aurore/world/animator.hpp>

#include <algorithm>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "animation_preview.hpp"
#include "animator_authoring.hpp"
#include "edit_history.hpp"
#include "inspector_panel.hpp"
#include "inspector_sections.hpp"
#include "kit/widgets.hpp"
#include "material_authoring.hpp"

namespace aurore::editor {

namespace {

constexpr std::string_view kNoClip = "(none)";

// Why the Animator moves nothing, or nothing when it does.
[[nodiscard]] std::optional<std::string>
animator_problem(const ecs::Registry& registry, const SceneAssets& assets, ecs::Entity entity) {
    if (animated_model(registry, assets, entity).has_value()) {
        return std::nullopt;
    }
    return skinned_model(registry, assets, entity).has_value()
               ? "Not used: this is a part of a model. Its parent needs the Animator."
               : "Not used: neither the entity nor its children have a skinned model.";
}

// At which speed of the character the feet of `clip` stay in place.
[[nodiscard]] std::string gait_line(const animation::Clip& clip) {
    return clip.gait.speed > 0.0F
               ? std::format("{}: feet in place at {:.2f} m/s", clip.name, clip.gait.speed)
               : clip.name + ": no steps on the spot";
}

} // namespace

bool draw_animator_inspector(ecs::Registry& registry, std::span<const ecs::Entity> entities,
                             EditHistory& history, MaterialInspectorContext& context) {
    const ecs::Entity main = entities.back();
    const std::optional<SkinnedModel> model = animated_model(registry, context.assets, main);
    if (model.has_value()) {
        kit::text_muted("Model: " + asset_label(context.assets, model->mesh));
    } else if (const auto problem = animator_problem(registry, context.assets, main)) {
        kit::paragraph(*problem, kit::style().warning);
    }
    const std::vector<animation::Clip>* const clips =
        model.has_value() ? context.assets.find_animation(model->mesh).clips : nullptr;

    bool changed = false;
    for (const world::AnimatorRole& role : world::kAnimatorRoles) {
        const std::string name = registry.get<world::Animator>(main).*role.clip;
        const bool mixed = std::ranges::any_of(entities, [&](ecs::Entity entity) {
            return registry.get<world::Animator>(entity).*role.clip != name;
        });
        const bool missing = model.has_value() && clip_missing(context.assets, model->mesh, name);
        const auto choose = [&](std::string_view clip) {
            const EditHistory::Group step(history);
            for (const ecs::Entity entity : entities) {
                changed |= set_animator_clip(registry, history, entity, role, clip);
            }
        };
        std::string shown = name.empty() ? std::string(kNoClip) : name;
        if (missing) {
            shown += " (not in the model)";
        }
        if (const kit::Scope list = kit::combo(role.label, mixed ? kit::kMixed : shown)) {
            if (kit::option(kNoClip, !mixed && name.empty())) {
                choose({});
            }
            if (clips != nullptr) {
                for (const animation::Clip& clip : *clips) {
                    if (kit::option(clip.name, !mixed && clip.name == name)) {
                        choose(clip.name);
                    }
                }
            }
        }
        const world::AnimatorRole& fallback = world::kAnimatorRoles.at(role.fallback);
        kit::tooltip(fallback.clip == role.clip
                         ? std::string("Held outside Play. Without a clip the model is at rest.")
                         : std::string("Without a clip, that of ") + fallback.label + " plays.");
    }
    if (clips != nullptr) {
        for (const std::string& name :
             {registry.get<world::Animator>(main).walk, registry.get<world::Animator>(main).run}) {
            const auto clip = std::ranges::find(*clips, name, &animation::Clip::name);
            if (clip != clips->end()) {
                kit::text_muted(gait_line(*clip));
            }
        }
    }
    if (kit::button("Remove Animator")) {
        const EditHistory::Group step(history);
        for (const ecs::Entity entity : entities) {
            changed |= remove_animator(registry, history, entity);
        }
    }
    return changed;
}

void draw_animation_section(const ecs::Registry& registry, std::span<const ecs::Entity> entities,
                            MaterialInspectorContext& context) {
    if (context.animation_preview == nullptr || entities.empty()) {
        return;
    }
    AnimationPreview& preview = *context.animation_preview;
    const std::optional<SkinnedModel> main =
        skinned_model(registry, context.assets, entities.back());
    if (!main.has_value()) {
        return;
    }
    const std::vector<animation::Clip>& clips = *context.assets.find_animation(main->mesh).clips;
    if (clips.empty() || !kit::section("Animation")) {
        return;
    }
    const kit::Scope id = kit::ids("Animation");
    if (context.edit_refusal.has_value()) {
        kit::hint("A clip can be previewed when Play has stopped.");
        return;
    }
    // Of a group, every model with the same file follows.
    const auto change = [&](const auto& action) {
        for (const ecs::Entity entity : entities) {
            const std::optional<SkinnedModel> model =
                skinned_model(registry, context.assets, entity);
            if (model.has_value() && model->mesh == main->mesh) {
                action(*model);
            }
        }
    };
    const AnimationPreview::Shown* const shown = preview.find(main->entity);
    const auto clip = shown != nullptr
                          ? std::ranges::find(clips, shown->clip, &animation::Clip::name)
                          : clips.end();
    const bool playing = shown != nullptr && shown->playing;
    float time =
        shown != nullptr && clip != clips.end() ? preview.time_of(*shown, clip->duration) : 0.0F;

    if (const kit::Scope list =
            kit::combo("Preview", clip != clips.end() ? std::string_view(clip->name) : kNoClip)) {
        if (kit::option(kNoClip, clip == clips.end())) {
            change([&](const SkinnedModel& model) { preview.rest(model.entity); });
            return;
        }
        for (const animation::Clip& each : clips) {
            if (kit::option(each.name, clip != clips.end() && each.name == clip->name)) {
                change([&](const SkinnedModel& model) { preview.play(model, each.name); });
                return;
            }
        }
    }
    if (clip == clips.end()) {
        return;
    }
    if (kit::slider("Time (s)", time,
                    {.limits = kit::Limits{.min = 0.0F, .max = clip->duration}, .decimals = 2})) {
        change([&](const SkinnedModel& model) { preview.hold(model, clip->name, time); });
        return;
    }
    if (kit::button(playing ? "Pause" : "Play clip")) {
        change([&](const SkinnedModel& model) {
            if (playing) {
                preview.hold(model, clip->name, time);
            } else {
                preview.play(model, clip->name, time);
            }
        });
    }
    kit::hint("Only a preview: it is not saved, and ends with Play or another selection.");
}

} // namespace aurore::editor
