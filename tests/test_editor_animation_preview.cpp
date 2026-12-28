#include <aurore/scene_io/scene.hpp>
#include <aurore/scene_renderer/skinning_logic.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>
#include <aurore/world/world_transform.hpp>

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cmath>
#include <filesystem>
#include <format>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "../editor/animation_preview.hpp"
#include "../editor/asset_import.hpp"
#include "../editor/command_registry.hpp"
#include "../editor/demo_color.hpp"
#include "../editor/edit_history.hpp"
#include "../editor/frame_selection.hpp"
#include "../editor/scene_assets.hpp"
#include "../editor/scene_draws.hpp"
#include "../editor/selection_state.hpp"
#include "counting_device.hpp"
#include "project_test_support.hpp"

using namespace aurore;
using namespace aurore::editor;
using Catch::Approx;
using Catch::Matchers::ContainsSubstring;
using ecs::Entity;

namespace {

// The committed character twice in one scene.
struct Session {
    test::TempDir project{"aurore_animation_preview_"};
    test::CountingDevice device;
    assets::AssetDatabase database;
    residency::ResidencyManager gpu{device, database, core::jobs::engine_pool()};
    SceneAssets assets{database, gpu};
    scene_io::Scene scene;
    SelectionState selection;
    EditHistory history;
    AnimationPreview preview;
    CommandRegistry commands;
    double seconds = 0.0;
    bool playing = false;
    Entity first;
    Entity second;

    Session() {
        test::write_project(project.root, "Preview");
        database.open_project(assets::load_project(project.root).value());
        const std::filesystem::path source = std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) /
                                             "Assets/Characters/Mannequin/UAL1_Standard.glb";
        const auto imported = import_model(assets, scene, selection, history, source);
        REQUIRE(imported.ok);
        first = imported.root;
        // The same model again, as an entity with its two parts.
        ecs::Registry& registry = scene.registry();
        second = registry.create();
        registry.emplace<world::Transform>(second, world::Transform{});
        for (const Entity part : std::vector(registry.get<world::Children>(first).children)) {
            const Entity copy = registry.create();
            registry.emplace<world::Transform>(copy, world::Transform{});
            registry.emplace<world::MeshRenderer>(
                copy, world::MeshRenderer(registry.get<world::MeshRenderer>(part)));
            registry.emplace<DemoColor>(copy, DemoColor{});
            world::set_parent(registry, copy, second);
        }
        world::propagate_world_transforms(registry);
        selection.select(registry, first);
        register_animation_commands(
            commands, [this]() -> scene_io::Scene& { return scene; }, assets,
            [this]() -> AnimationPreview& { return now(); }, [this] { return playing; });
    }
    AnimationPreview& now() {
        preview.follow(selection.all(scene.registry()), selection.scene_epoch(), seconds);
        return preview;
    }
    [[nodiscard]] SkinnedModel model(Entity entity) {
        const auto found = skinned_model(scene.registry(), assets, entity);
        REQUIRE(found.has_value());
        return *found;
    }
    [[nodiscard]] std::vector<PosedModel> poses() {
        return now().poses(scene.registry(), assets);
    }
};

} // namespace

TEST_CASE("the model of an entity is found from it and from each part", "[editor][animation]") {
    Session s;
    ecs::Registry& registry = s.scene.registry();
    CHECK(s.model(s.first).entity == s.first);
    for (const Entity part : registry.get<world::Children>(s.first).children) {
        CHECK(s.model(part).entity == s.first);
    }
    CHECK(s.model(s.second).entity == s.second);
    const Entity other = registry.create();
    CHECK_FALSE(skinned_model(registry, s.assets, other).has_value());
    CHECK_FALSE(skinned_model(registry, s.assets, ecs::kNullEntity).has_value());
}

TEST_CASE("every clip of the character gives a finite pose that moves it", "[editor][animation]") {
    Session s;
    const std::vector<animation::Clip>& clips =
        *s.assets.find_animation(s.model(s.first).mesh).clips;
    CHECK(clips.size() == 43);
    for (const animation::Clip& clip : clips) {
        CAPTURE(clip.name);
        for (const float part : {0.0F, 0.37F, 1.0F}) {
            s.now().hold(s.model(s.first), clip.name, part * clip.duration);
            const std::vector<PosedModel> poses = s.poses();
            REQUIRE(poses.size() == 1);
            CHECK(std::ranges::all_of(poses[0].joints, [](const core::Mat4& joint) {
                return std::isfinite(joint[3].x) && std::isfinite(joint[0].x) &&
                       glm::length(core::Vec3(joint[3])) < 10.0F;
            }));
            CHECK_FALSE(std::ranges::all_of(poses[0].joints, [](const core::Mat4& joint) {
                return joint == core::Mat4{1.0F}; // the stored pose
            }));
        }
    }
}

TEST_CASE("two entities with one model are drawn in two poses", "[editor][animation][draws]") {
    Session s;
    s.now().hold(s.model(s.first), "Walk_Loop", 0.1F);
    s.now().hold(s.model(s.second), "Walk_Loop", 0.6F);
    const std::vector<PosedModel> poses = s.poses();
    REQUIRE(poses.size() == 2);
    CHECK(poses[0].joints != poses[1].joints);

    std::vector<scene_renderer::Draw> draws;
    std::vector<scene_renderer::SkinnedMesh> skinned;
    collect_scene_draws(s.scene.registry(), s.assets, ViewMode::Lit, {}, {}, draws);
    REQUIRE(draws.size() == 4);
    pose_scene_draws(s.scene.registry(), s.assets, poses, draws, skinned);
    REQUIRE(skinned.size() == 2);
    CHECK(skinned[0].key != skinned[1].key);
    CHECK(std::ranges::all_of(skinned, scene_renderer::is_movable));
    CHECK(std::ranges::count(draws, 0U, &scene_renderer::Draw::skinned) == 2);
    CHECK(std::ranges::count(draws, 1U, &scene_renderer::Draw::skinned) == 2);

    // Each is culled by the bounds of its own pose.
    for (const scene_renderer::Draw& draw : draws) {
        const animation::Box& bounds = poses.at(draw.skinned).bounds;
        CHECK(draw.bounds.valid);
        CHECK(draw.bounds.min == bounds.min);
        CHECK(draw.bounds.max == bounds.max);
    }

    // At rest the draws are those of a static model.
    s.now().clear();
    collect_scene_draws(s.scene.registry(), s.assets, ViewMode::Lit, {}, {}, draws);
    pose_scene_draws(s.scene.registry(), s.assets, s.poses(), draws, skinned);
    CHECK(skinned.empty());
    CHECK(std::ranges::count(draws, scene_renderer::kNotSkinned, &scene_renderer::Draw::skinned) ==
          4);
    CHECK(draws[0].bounds.valid);
}

TEST_CASE("framing and the box of a group follow the pose", "[editor][animation][frame]") {
    Session s;
    const ecs::Registry& registry = s.scene.registry();
    const FrameCamera camera{
        .vertical_fov_radians = 1.0F, .aspect = 1.0F, .min_distance = 0.1F, .max_distance = 100.0F};
    const auto standing = frame_entity(registry, s.assets, s.first, camera);
    s.now().hold(s.model(s.first), "Death01", 2.0F); // on the ground
    const std::vector<PosedModel> poses = s.poses();
    const auto lying = frame_entity(registry, s.assets, s.first, camera, poses);
    REQUIRE(standing.has_value());
    REQUIRE(lying.has_value());
    CHECK(standing->target.y == Approx(0.91F).margin(0.02));
    CHECK(lying->target.y < 0.5F);

    const Entity part = registry.get<world::Children>(s.first).children.at(0);
    for (const Entity entity : {s.first, part}) {
        const auto box = selection_box(registry, s.assets, entity, poses);
        REQUIRE(box.has_value());
        CHECK(glm::length(box->front() - poses[0].bounds.min) < 1e-5F);
        CHECK(glm::length(box->back() - poses[0].bounds.max) < 1e-5F);
    }
    // The other model stands as before.
    const auto other = selection_box(registry, s.assets, s.second, poses);
    REQUIRE(other.has_value());
    CHECK(other->back().y == Approx(1.829F).margin(0.001));
}

TEST_CASE("a preview plays on the scene's clock and ends with another selection or scene",
          "[editor][animation]") {
    Session s;
    s.seconds = 100.0;
    s.now().play(s.model(s.first), "Walk_Loop", 0.25F);
    const auto time = [&] {
        const AnimationPreview::Shown* const shown = s.now().find(s.first);
        REQUIRE(shown != nullptr);
        return s.preview.time_of(*shown, 1.0F);
    };
    CHECK(time() == Approx(0.25F));
    s.seconds = 100.5;
    CHECK(time() == Approx(0.75F));
    s.seconds = 101.0;
    CHECK(time() == Approx(0.25F)); // it repeats
    s.preview.hold(s.model(s.first), "Walk_Loop", 0.4F);
    s.seconds = 200.0;
    CHECK(time() == 0.4F);

    const std::size_t steps = s.history.undo_count();
    s.selection.select(s.scene.registry(), s.second);
    CHECK(s.now().find(s.first) == nullptr);
    s.preview.play(s.model(s.second), "Walk_Loop");
    CHECK(s.poses().size() == 1);
    s.selection.scene_replaced();
    CHECK(s.poses().empty());
    CHECK(s.history.undo_count() == steps); // no undo
}

TEST_CASE("animation.preview shows a clip, holds it at a time and puts the model at rest",
          "[editor][animation][commands]") {
    Session s;
    const std::string guid =
        std::format("{:016x}", s.scene.registry().get<ecs::EntityGuid>(s.first).value);
    const auto run = [&](nlohmann::json arguments) {
        arguments["guid"] = guid;
        return s.commands.run("animation.preview", arguments);
    };
    const CommandResult played = run({{"clip", "Walk_Loop"}});
    REQUIRE(played.ok());
    CHECK(played.data.at("duration").get<float>() > 0.5F);
    REQUIRE(s.now().find(s.first) != nullptr);
    CHECK(s.preview.find(s.first)->playing);

    REQUIRE(run({{"clip", "Walk_Loop"}, {"time", 0.3}}).ok());
    const std::vector<core::Mat4> held = s.poses().at(0).joints;
    s.seconds = 12.0;
    CHECK(s.poses().at(0).joints == held); // the same time, the same pose

    const CommandResult unknown = run({{"clip", "Fly"}});
    CHECK(unknown.status == CommandStatus::Failed);
    CHECK(unknown.data.at("clips").size() == 43);
    CHECK(run({{"clip", "Walk_Loop"}, {"time", 99.0}}).status == CommandStatus::Failed);
    CHECK(run({{"clip", "Walk_Loop"}, {"time", -1.0}}).status == CommandStatus::Failed);
    CHECK(s.poses().size() == 1); // a refused change leaves what is on show

    s.playing = true;
    CHECK(run({{"clip", "Walk_Loop"}}).status == CommandStatus::Refused);
    s.playing = false;
    REQUIRE(run({{"clip", ""}}).ok());
    CHECK(s.poses().empty());
}
