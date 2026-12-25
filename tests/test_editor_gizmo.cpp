// 0051:T006: the handles over a child that is rotated under a stretched parent, driven by a
// pointer.

#include <aurore/core/camera.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>
#include <aurore/world/world_transform.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <imgui.h>
#include <vector>

#include "../editor/edit_history.hpp"
#include "../editor/entity_ops.hpp"
#include "../editor/gizmo.hpp"
#include "../editor/kit/frame.hpp"
#include "../editor/kit/gizmo.hpp"
#include "../editor/kit/layout.hpp"
#include "../editor/selection_state.hpp"
#include "../editor/tool_state.hpp"

namespace editor = aurore::editor;
namespace kit = editor::kit;
namespace world = aurore::world;
using aurore::core::Mat4;
using aurore::core::Vec3;
using Catch::Approx;
using kit::GizmoTool;

namespace {

constexpr float kSize = 600.0F;
const float kTilt = glm::radians(30.0F);

struct Stage {
    aurore::scene_io::Scene scene;
    editor::SelectionState selection;
    editor::EditHistory history;
    aurore::ecs::Entity parent;
    aurore::ecs::Entity child;
    std::vector<aurore::ecs::Entity> selected; // the child alone, unless a test adds others before
    kit::GizmoOptions options;
    aurore::core::Camera camera{
        .position = {0.0F, 0.0F, 10.0F}, .target = {0.0F, 0.0F, 0.0F}, .aspect = 1.0F};
    Mat4 projection = aurore::core::perspective(camera.fov_radians, camera.aspect,
                                                camera.near_plane, camera.far_plane);
    bool owns_pointer = false;

    Stage() {
        kit::create_context(nullptr, AURORE_EDITOR_FONTS_DIR);
        ImGuiIO& io = ImGui::GetIO();
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.DisplaySize = ImVec2(kSize, kSize);
        io.DeltaTime = 1.0F / 60.0F;
        parent = editor::create_entity(scene, aurore::ecs::kNullEntity);
        child = editor::create_entity(scene, parent);
        selected = {child};
        auto& registry = scene.registry();
        registry.get<world::Transform>(parent).scale = {3.0F, 1.0F, 1.0F};
        world::Transform& own = transform();
        own.position = {0.2F, 0.5F, 0.0F};
        own.rotation = glm::angleAxis(kTilt, Vec3{0.0F, 0.0F, 1.0F});
        own.scale = {1.0F, 2.0F, -0.5F};
        world::propagate_world_transforms(registry);
        frame({50.0F, 50.0F}, false);
        frame({50.0F, 50.0F}, false);
    }
    ~Stage() {
        kit::destroy_context();
    }
    Stage(const Stage&) = delete;
    Stage& operator=(const Stage&) = delete;
    Stage(Stage&&) = delete;
    Stage& operator=(Stage&&) = delete;

    world::Transform& transform() {
        return scene.registry().get<world::Transform>(child);
    }
    Vec3 place() {
        return scene.registry().get<world::WorldTransform>(child).matrix[3];
    }
    void frame(ImVec2 at, bool down) {
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(at.x, at.y);
        io.AddMouseButtonEvent(0, down);
        kit::begin_frame();
        ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
        ImGui::SetNextWindowSize(ImVec2(kSize, kSize));
        {
            const kit::Scope window = kit::window("View");
            owns_pointer = editor::draw_viewport_gizmo(
                scene, selected, camera.view(), projection,
                {.min_x = 0.0F, .min_y = 0.0F, .max_x = kSize, .max_y = kSize}, options, history);
        }
        kit::end_frame();
        world::propagate_world_transforms(scene.registry());
    }
    // `distance` units from the child on the screen, at `angle` from the right, counterclockwise.
    ImVec2 around(float angle, float distance) {
        const glm::vec4 clip = projection * camera.view() * glm::vec4(place(), 1.0F);
        return {(((clip.x / clip.w) + 1.0F) * 0.5F * kSize) + (std::cos(angle) * distance),
                (((clip.y / clip.w) + 1.0F) * 0.5F * kSize) - (std::sin(angle) * distance)};
    }
    void drag(ImVec2 from, ImVec2 to) {
        frame(from, false);
        frame(from, false);
        REQUIRE(owns_pointer);
        frame(from, true);
        for (int i = 1; i <= 10; ++i) {
            const float part = static_cast<float>(i) / 10.0F;
            frame({from.x + ((to.x - from.x) * part), from.y + ((to.y - from.y) * part)}, true);
        }
        frame(to, false);
        frame({50.0F, 50.0F}, false);
    }
};

bool near(const Vec3& a, const Vec3& b, float limit = 1e-3F) {
    return glm::length(a - b) < limit;
}
bool near(const glm::quat& a, const glm::quat& b) {
    return std::abs(glm::dot(a, b)) > 0.99999F;
}

} // namespace

TEST_CASE("local axes follow a rotated child of a stretched parent", "[editor][ui][gizmo]") {
    Stage stage;
    stage.options = {.tool = GizmoTool::Move, .local = true};
    const world::Transform before = stage.transform();
    const Vec3 from = stage.place();
    stage.drag(stage.around(kTilt, 35.0F), stage.around(kTilt, 95.0F));

    // Along the child's own X axis as it shows: tilted by 30 degrees, not flattened by the parent.
    const Vec3 way = stage.place() - from;
    CHECK(glm::length(way) > 0.2F);
    CHECK(near(glm::normalize(way), {std::cos(kTilt), std::sin(kTilt), 0.0F}));
    // Moving changes nothing else.
    CHECK(stage.transform().rotation == before.rotation);
    CHECK(stage.transform().scale == before.scale);
    CHECK(stage.history.undo_count() == 1);
    REQUIRE(stage.history.undo(stage.scene, stage.selection));
    CHECK(near(stage.transform().position, before.position, 1e-6F));

    // The same place on the screen is no handle along the world's axes.
    stage.options.local = false;
    world::propagate_world_transforms(stage.scene.registry());
    stage.frame(stage.around(kTilt, 60.0F), false);
    stage.frame(stage.around(kTilt, 60.0F), false);
    CHECK_FALSE(stage.owns_pointer);
    const Vec3 again = stage.place();
    stage.drag(stage.around(0.0F, 35.0F), stage.around(0.0F, 95.0F));
    CHECK(near(glm::normalize(stage.place() - again), {1.0F, 0.0F, 0.0F}));
}

TEST_CASE("a rotation turns the child only, along its own axis and in steps",
          "[editor][ui][gizmo]") {
    Stage stage;
    editor::ToolState tools{.tool = GizmoTool::Rotate, .local_axes = true};
    const bool held = GENERATE(true, false);
    tools.snap = !held;
    stage.options = editor::gizmo_options(tools, held);
    CHECK(stage.options.snap == 15.0F);
    const world::Transform before = stage.transform();
    // The ring that faces the camera, wherever the library draws it.
    float radius = 30.0F;
    for (int step = 0; step < 60 && !stage.owns_pointer; ++step) {
        radius += 2.0F;
        stage.frame(stage.around(1.2F, radius), false);
        stage.frame(stage.around(1.2F, radius), false);
    }
    CAPTURE(radius);
    stage.drag(stage.around(1.2F, radius), stage.around(1.2F + glm::radians(41.0F), radius));

    const world::Transform after = stage.transform();
    CHECK(near(after.rotation, glm::angleAxis(glm::radians(75.0F), Vec3{0.0F, 0.0F, 1.0F})));
    CHECK(after.position == before.position);
    CHECK(after.scale == before.scale); // the parent's stretch does not leak into it
    CHECK(stage.history.undo_count() == 1);
}

TEST_CASE("moving and scaling go in steps from where the drag began", "[editor][ui][gizmo]") {
    Stage stage;
    editor::ToolState tools{.local_axes = true};
    CHECK(editor::gizmo_options(tools, false).snap == 0.0F);
    stage.options = editor::gizmo_options(tools, true);
    const Vec3 from = stage.place();
    stage.drag(stage.around(kTilt, 35.0F), stage.around(kTilt, 135.0F));
    const float steps = glm::length(stage.place() - from) / 0.5F;
    CHECK(steps > 0.9F);
    CHECK(steps == Approx(std::round(steps)).margin(0.002));

    tools.tool = GizmoTool::Scale;
    stage.options = editor::gizmo_options(tools, true);
    const world::Transform before = stage.transform();
    stage.drag(stage.around(kTilt, 35.0F), stage.around(kTilt, 60.0F));
    const world::Transform after = stage.transform();
    const float tenths = after.scale.x / before.scale.x * 10.0F;
    CHECK(tenths > 10.9F);
    CHECK(tenths == Approx(std::round(tenths)).margin(0.002));
    // The other two keep their size, and a mirrored one stays mirrored.
    CHECK(after.scale.y == Approx(2.0F));
    CHECK(after.scale.z == Approx(-0.5F));
    CHECK(after.rotation == before.rotation);
    CHECK(after.position == before.position);
}

TEST_CASE("the select tool has no handles", "[editor][ui][gizmo]") {
    Stage stage;
    stage.options = {.tool = GizmoTool::None};
    for (const float distance : {0.0F, 35.0F, 60.0F}) {
        stage.frame(stage.around(0.0F, distance), false);
        stage.frame(stage.around(0.0F, distance), false);
        CHECK_FALSE(stage.owns_pointer);
        stage.frame(stage.around(0.0F, distance), true);
        CHECK_FALSE(stage.owns_pointer);
        stage.frame(stage.around(0.0F, distance), false);
    }
    CHECK(stage.history.undo_count() == 0);
    CHECK(editor::gizmo_options({.tool = GizmoTool::None, .snap = true}, true).snap == 0.0F);
}

TEST_CASE("the handles take a group along around the main entity", "[editor][ui][gizmo][group]") {
    Stage stage;
    auto& registry = stage.scene.registry();
    // A root of its own, and a grandchild that follows the child without a change of its own.
    const aurore::ecs::Entity other = editor::create_entity(stage.scene, aurore::ecs::kNullEntity);
    const aurore::ecs::Entity grandchild = editor::create_entity(stage.scene, stage.child);
    registry.get<world::Transform>(other).position = {-1.5F, 1.25F, 0.5F};
    registry.get<world::Transform>(other).scale = {2.0F, 2.0F, 2.0F};
    registry.get<world::Transform>(grandchild).position = {0.1F, 0.2F, 0.3F};
    stage.selected = {other, grandchild, stage.child};
    stage.selection.select_all(registry, stage.selected);
    stage.frame({50.0F, 50.0F}, false);
    const auto at = [&](aurore::ecs::Entity entity) {
        return Vec3(registry.get<world::WorldTransform>(entity).matrix[3]);
    };
    const auto same = [](const world::Transform& a, const world::Transform& b) {
        return a.position == b.position && a.rotation == b.rotation && a.scale == b.scale;
    };
    const world::Transform child_before = stage.transform();
    const world::Transform other_before = registry.get<world::Transform>(other);
    const world::Transform grandchild_before = registry.get<world::Transform>(grandchild);
    const Vec3 pivot = stage.place();
    const Vec3 arm = at(other) - pivot;

    SECTION("a move") {
        stage.options = {.tool = GizmoTool::Move, .local = true};
        stage.drag(stage.around(kTilt, 35.0F), stage.around(kTilt, 95.0F));
        CHECK(glm::length(stage.place() - pivot) > 0.2F);
        CHECK(near(at(other) - stage.place(), arm, 1e-5F));
        CHECK(registry.get<world::Transform>(other).rotation == other_before.rotation);
    }
    SECTION("a rotation") {
        stage.options = {.tool = GizmoTool::Rotate, .local = true, .snap = 15.0F};
        float radius = 30.0F;
        for (int step = 0; step < 60 && !stage.owns_pointer; ++step) {
            radius += 2.0F;
            stage.frame(stage.around(1.2F, radius), false);
            stage.frame(stage.around(1.2F, radius), false);
        }
        stage.drag(stage.around(1.2F, radius), stage.around(1.2F + glm::radians(41.0F), radius));
        const glm::quat turn = glm::angleAxis(glm::radians(45.0F), Vec3{0.0F, 0.0F, 1.0F});
        CHECK(stage.place() == pivot);
        CHECK(near(at(other) - pivot, turn * arm));
        CHECK(near(registry.get<world::Transform>(other).rotation, turn));
        CHECK(registry.get<world::Transform>(other).scale == other_before.scale);
    }
    SECTION("a scaling") {
        stage.options = {.tool = GizmoTool::Scale, .local = true, .snap = 0.1F};
        stage.drag(stage.around(kTilt, 35.0F), stage.around(kTilt, 60.0F));
        const float factor = stage.transform().scale.x / child_before.scale.x;
        CHECK(factor > 1.09F);
        CHECK(stage.place() == pivot);
        const Vec3 axis{std::cos(kTilt), std::sin(kTilt), 0.0F};
        CHECK(near(at(other) - pivot, arm + (axis * glm::dot(arm, axis) * (factor - 1.0F))));
        CHECK(near(registry.get<world::Transform>(other).scale, {2.0F * factor, 2.0F, 2.0F}));
        CHECK(registry.get<world::Transform>(other).rotation == other_before.rotation);
    }
    CHECK(same(registry.get<world::Transform>(grandchild), grandchild_before));
    CHECK(stage.history.undo_count() == 1);
    REQUIRE(stage.history.undo(stage.scene, stage.selection));
    CHECK(same(stage.transform(), child_before));
    CHECK(same(registry.get<world::Transform>(other), other_before));
    CHECK(stage.selection.all(registry).size() == 3);
}
