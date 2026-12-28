#include <aurore/animation/clip.hpp>

#include <algorithm>
#include <optional>
#include <string_view>
#include <vector>

#include "animation_preview.hpp"
#include "inspector_panel.hpp"
#include "inspector_sections.hpp"
#include "kit/widgets.hpp"

namespace aurore::editor {

namespace {

constexpr std::string_view kAtRest = "At rest";

} // namespace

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
            kit::combo("Preview", clip != clips.end() ? std::string_view(clip->name) : kAtRest)) {
        if (kit::option(kAtRest, clip == clips.end())) {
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
