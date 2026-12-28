#pragma once

#include <aurore/animation/skeleton.hpp>
#include <aurore/core/asset_id.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "scene_assets.hpp"
#include "scene_draws.hpp"

namespace aurore::scene_io {
class Scene;
}

namespace aurore::editor {

class CommandRegistry;

// A skinned model in the scene: the entity that stands for all of it, and its mesh.
struct SkinnedModel {
    ecs::Entity entity = ecs::kNullEntity;
    core::AssetId mesh;
};
// The model that `entity`, its parent or a child of it belongs to. A model with several materials
// is an entity whose children have the mesh; one with a single part is the entity with the mesh.
[[nodiscard]] std::optional<SkinnedModel>
skinned_model(const ecs::Registry& registry, const SceneAssets& assets, ecs::Entity entity);

// `model` in `pose`, for the renderer.
[[nodiscard]] PosedModel posed_model(const SkinnedModel& model, const animation::Skeleton& skeleton,
                                     std::span<const animation::JointTransform> pose);

// The clips that the editor shows outside Play (0054:T002). It is state of the editor: never saved
// and without undo. All of it ends with Play, another selection or another scene. A model without
// one holds the idle of its Animator.
class AnimationPreview {
public:
    struct Shown {
        SkinnedModel model;
        std::string clip;
        bool playing = false; // repeats, else it holds `time`
        float time = 0.0F;    // s in the clip, where it holds or at `since`
        double since = 0.0;   // the scene's clock when it began to play
    };

    // Once per frame and before a change: the selection, the scene and its clock as they are now.
    void follow(std::span<const ecs::Entity> selection, std::uint64_t scene_epoch, double seconds);
    void clear() noexcept {
        shown_.clear();
    }

    // The clip on show of the model that stands on `entity`, nullptr without one.
    [[nodiscard]] const Shown* find(ecs::Entity entity) const noexcept;
    // Its time in the clip, which lasts `duration`.
    [[nodiscard]] float time_of(const Shown& shown, float duration) const noexcept;

    // From `time` on, or held there. It replaces what the model showed.
    void play(const SkinnedModel& model, std::string_view clip, float time = 0.0F);
    void hold(const SkinnedModel& model, std::string_view clip, float time);
    void rest(ecs::Entity entity);

    // The poses now, outside Play (play_poses): the clips on show, and the first frame of the idle
    // of every other model that has an Animator. A model or a clip that is gone has none.
    [[nodiscard]] std::vector<PosedModel> poses(const ecs::Registry& registry,
                                                const SceneAssets& assets) const;

private:
    void show(Shown shown);

    std::vector<Shown> shown_;
    std::vector<ecs::Entity> selection_;
    std::uint64_t scene_epoch_ = 0;
    double seconds_ = 0.0;
};

// "animation.preview": shows a clip of the model at "guid", playing, or held at "time". An empty
// "clip" ends the preview. Refused in Play. `preview` returns it after its follow().
void register_animation_commands(CommandRegistry& commands, std::function<scene_io::Scene&()> scene,
                                 const SceneAssets& assets,
                                 std::function<AnimationPreview&()> preview,
                                 std::function<bool()> playing);

} // namespace aurore::editor
