#include "animation_preview.hpp"

#include <aurore/animation/bounds.hpp>
#include <aurore/animation/sampling.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/animator.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

#include "animator_authoring.hpp"
#include "command_registry.hpp"
#include "entity_commands.hpp"

namespace aurore::editor {

namespace {

// The model of an entity that has a skinned mesh itself.
[[nodiscard]] std::optional<SkinnedModel>
model_of_part(const ecs::Registry& registry, const SceneAssets& assets, ecs::Entity entity) {
    if (!registry.valid(entity) || !registry.has<world::MeshRenderer>(entity)) {
        return std::nullopt;
    }
    const core::AssetId mesh = registry.get<world::MeshRenderer>(entity).mesh;
    if (assets.find_animation(mesh).skeleton == nullptr) {
        return std::nullopt;
    }
    const std::vector<assets::ModelNode>* nodes = assets.find_nodes(mesh);
    const bool has_parts =
        nodes != nullptr && !nodes->empty() && nodes->front().sub_meshes.size() > 1;
    if (has_parts && registry.has<world::Parent>(entity)) {
        return SkinnedModel{.entity = registry.get<world::Parent>(entity).parent, .mesh = mesh};
    }
    return SkinnedModel{.entity = entity, .mesh = mesh};
}

[[nodiscard]] const animation::Clip* find_clip(const SceneAssets::Animation& animation,
                                               std::string_view name) {
    if (animation.clips == nullptr) {
        return nullptr;
    }
    const auto found = std::ranges::find(*animation.clips, name, &animation::Clip::name);
    return found != animation.clips->end() ? &*found : nullptr;
}

[[nodiscard]] PosedModel pose(const SkinnedModel& model, const animation::Skeleton& skeleton,
                              const animation::Clip& clip, float time) {
    return posed_model(model, skeleton, animation::sample(skeleton, clip, time));
}

} // namespace

PosedModel posed_model(const SkinnedModel& model, const animation::Skeleton& skeleton,
                       std::span<const animation::JointTransform> pose) {
    std::vector<core::Mat4> joints = animation::skin_matrices(skeleton, pose);
    const animation::Box bounds = animation::moved_bounds(skeleton, joints);
    return {
        .entity = model.entity, .mesh = model.mesh, .joints = std::move(joints), .bounds = bounds};
}

std::optional<SkinnedModel> skinned_model(const ecs::Registry& registry, const SceneAssets& assets,
                                          ecs::Entity entity) {
    if (std::optional<SkinnedModel> own = model_of_part(registry, assets, entity)) {
        return own;
    }
    if (registry.valid(entity) && registry.has<world::Children>(entity)) {
        for (const ecs::Entity child : registry.get<world::Children>(entity).children) {
            if (std::optional<SkinnedModel> model = model_of_part(registry, assets, child)) {
                return model;
            }
        }
    }
    return std::nullopt;
}

void AnimationPreview::follow(std::span<const ecs::Entity> selection, std::uint64_t scene_epoch,
                              double seconds) {
    if (scene_epoch != scene_epoch_ || !std::ranges::equal(selection, selection_)) {
        shown_.clear();
        selection_.assign(selection.begin(), selection.end());
        scene_epoch_ = scene_epoch;
    }
    seconds_ = seconds;
}

const AnimationPreview::Shown* AnimationPreview::find(ecs::Entity entity) const noexcept {
    const auto found = std::ranges::find_if(
        shown_, [&](const Shown& shown) { return shown.model.entity == entity; });
    return found != shown_.end() ? &*found : nullptr;
}

float AnimationPreview::time_of(const Shown& shown, float duration) const noexcept {
    return shown.playing ? animation::loop_time(shown.time + (seconds_ - shown.since), duration)
                         : std::clamp(shown.time, 0.0F, duration);
}

void AnimationPreview::play(const SkinnedModel& model, std::string_view clip, float time) {
    show({.model = model,
          .clip = std::string(clip),
          .playing = true,
          .time = time,
          .since = seconds_});
}

void AnimationPreview::hold(const SkinnedModel& model, std::string_view clip, float time) {
    show({.model = model, .clip = std::string(clip), .playing = false, .time = time});
}

void AnimationPreview::show(Shown shown) {
    rest(shown.model.entity);
    shown_.push_back(std::move(shown));
}

void AnimationPreview::rest(ecs::Entity entity) {
    std::erase_if(shown_, [&](const Shown& shown) { return shown.model.entity == entity; });
}

std::vector<PosedModel> AnimationPreview::poses(const ecs::Registry& registry,
                                                const SceneAssets& assets) const {
    std::vector<PosedModel> poses;
    for (const Shown& shown : shown_) {
        const SceneAssets::Animation animation = assets.find_animation(shown.model.mesh);
        const animation::Clip* const clip = find_clip(animation, shown.clip);
        if (clip == nullptr || !registry.valid(shown.model.entity)) {
            continue;
        }
        poses.push_back(
            pose(shown.model, *animation.skeleton, *clip, time_of(shown, clip->duration)));
    }
    for (const auto& [entity, animator] : ecs::ConstView<world::Animator>(registry)) {
        const std::optional<SkinnedModel> model = animated_model(registry, assets, entity);
        if (!model.has_value() || std::ranges::contains(poses, entity, &PosedModel::entity)) {
            continue;
        }
        const SceneAssets::Animation animation = assets.find_animation(model->mesh);
        if (const animation::Clip* const idle = find_clip(animation, animator.idle)) {
            poses.push_back(pose(*model, *animation.skeleton, *idle, 0.0F));
        }
    }
    return poses;
}

void register_animation_commands(CommandRegistry& commands, std::function<scene_io::Scene&()> scene,
                                 const SceneAssets& assets,
                                 std::function<AnimationPreview&()> preview,
                                 std::function<bool()> playing) {
    commands.add(Command{
        .spec = {.name = "animation.preview",
                 .label = "Preview Animation",
                 .description = "Shows a clip of a skinned model until the selection changes",
                 .arguments = {{.name = "guid",
                                .type = ArgumentType::String,
                                .required = true,
                                .description = "The entity of the model, or of a part of it"},
                               {.name = "clip",
                                .type = ArgumentType::String,
                                .required = true,
                                .description = "The name of the clip; empty ends the preview"},
                               {.name = "time",
                                .type = ArgumentType::Number,
                                .required = false,
                                .description = "Holds the clip here (s) instead of playing it"}}},
        .disabled_reason = [playing = std::move(playing)]() -> std::optional<std::string> {
            return playing() ? std::optional<std::string>("Not while playing") : std::nullopt;
        },
        .execute =
            [scene = std::move(scene), &assets,
             preview = std::move(preview)](const nlohmann::json& arguments) {
                const ecs::Registry& registry = scene().registry();
                const ecs::Entity entity = lookup_command_entity(registry, arguments);
                if (!registry.valid(entity)) {
                    return CommandResult::invalid_arguments("Unknown or invalid entity GUID");
                }
                const std::optional<SkinnedModel> model = skinned_model(registry, assets, entity);
                if (!model.has_value()) {
                    return CommandResult::failed("The entity has no skinned model");
                }
                const auto name = arguments.at("clip").get<std::string>();
                if (name.empty()) {
                    preview().rest(model->entity);
                    return CommandResult::success("The preview has ended");
                }
                const SceneAssets::Animation animation = assets.find_animation(model->mesh);
                const animation::Clip* const clip = find_clip(animation, name);
                if (clip == nullptr) {
                    CommandResult result =
                        CommandResult::failed("The model has no clip named \"" + name + "\"");
                    nlohmann::json names = nlohmann::json::array();
                    for (const animation::Clip& each : *animation.clips) {
                        names.push_back(each.name);
                    }
                    result.data["clips"] = std::move(names);
                    return result;
                }
                if (arguments.contains("time")) {
                    const auto time = arguments.at("time").get<double>();
                    if (!std::isfinite(time) || time < 0.0 || time > double{clip->duration}) {
                        return CommandResult::failed("The time is outside the clip, which lasts " +
                                                     std::to_string(clip->duration) + " s");
                    }
                    preview().hold(*model, name, static_cast<float>(time));
                } else {
                    preview().play(*model, name);
                }
                return CommandResult::success("Animation: " + name,
                                              {{"clip", name}, {"duration", clip->duration}});
            }});
}

} // namespace aurore::editor
