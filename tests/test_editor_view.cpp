// 0051:T004: the one view, driven by a pointer. Its toolbar gives commands, and its image takes
// clicks and dropped assets the same way lit and unlit.

#include <aurore/core/camera.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/scene_io/scene.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <imgui.h>
#include <optional>
#include <vector>

#include "../editor/asset_payload.hpp"
#include "../editor/edit_history.hpp"
#include "../editor/kit/drag_drop.hpp"
#include "../editor/kit/frame.hpp"
#include "../editor/kit/menus.hpp"
#include "../editor/kit/widgets.hpp"
#include "../editor/ui/image_registry.hpp"
#include "../editor/view_toolbar.hpp"
#include "../editor/viewport_panel.hpp"
#include "counting_device.hpp"

namespace editor = aurore::editor;
using editor::MenuCommand;
using editor::MenuState;
using editor::ViewMode;

namespace {

constexpr float kWidth = editor::kViewWindowSize.x; // its size in the first frame

// The view's window at the top left, and beside it a widget that an asset is dragged from.
struct View {
    aurore::test::CountingDevice device;
    editor::ui::ImageRegistry images;
    editor::ViewportPanel panel{device, images, std::nullopt};
    aurore::scene_io::Scene scene;
    editor::EditHistory history;
    std::optional<MenuCommand> command;
    editor::SnapSteps steps;
    float width = kWidth;
    int popups = 0;
    std::optional<editor::ViewportTexel> pick;
    std::optional<editor::AssetDropRequest> drop;

    View() {
        editor::kit::create_context(nullptr, AURORE_EDITOR_FONTS_DIR);
        ImGuiIO& io = ImGui::GetIO();
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.DisplaySize = ImVec2(1300.0F, 800.0F);
        io.DeltaTime = 1.0F / 60.0F;
    }
    ~View() {
        editor::kit::destroy_context();
    }
    View(const View&) = delete;
    View& operator=(const View&) = delete;
    View(View&&) = delete;
    View& operator=(View&&) = delete;

    void frame(float x, float y, bool down, const MenuState& state = {}) {
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(x, y);
        io.AddMouseButtonEvent(0, down);
        editor::kit::begin_frame();
        ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
        if (width != kWidth) {
            ImGui::SetWindowSize(editor::kViewWindow, ImVec2(width, 768.0F));
        }
        command = editor::draw_view_toolbar(state, steps);
        const aurore::core::Camera camera{
            .position = {0.0F, 0.0F, 5.0F}, .target = {0.0F, 0.0F, 0.0F}, .aspect = 1.4F};
        panel.draw_panel(scene, aurore::ecs::kNullEntity, camera.view(),
                         aurore::core::perspective(camera.fov_radians, camera.aspect,
                                                   camera.near_plane, camera.far_plane),
                         history, false, editor::editor_mode(state), {}, {.tool = state.tool});
        pick = panel.take_pick_request();
        drop = panel.take_drop_request();
        ImGui::SetNextWindowPos(ImVec2(kWidth + 20.0F, 0.0F));
        ImGui::SetNextWindowSize(ImVec2(200.0F, 200.0F));
        {
            const editor::kit::Scope window = editor::kit::window("Source");
            editor::kit::button("asset");
            if (const editor::kit::Scope source = editor::kit::drag_source(
                    editor::kAssetPayloadType,
                    editor::AssetPayload{.kind = aurore::assets::AssetKind::Mesh})) {
                editor::kit::text("asset");
            }
        }
        editor::kit::end_frame();
    }
    // The commands of the enabled buttons, from left to right.
    std::vector<MenuCommand> toolbar(const MenuState& state) {
        std::vector<MenuCommand> found;
        for (int step = 0; step < 130; ++step) {
            const float x = 10.0F + (static_cast<float>(step) * 6.0F);
            constexpr float kToolbar = 45.0F;
            frame(x, kToolbar, false, state);
            frame(x, kToolbar, true, state);
            CHECK_FALSE(pick.has_value()); // the buttons are not the image
            frame(x, kToolbar, false, state);
            if (command && (found.empty() || found.back() != *command)) {
                found.push_back(*command);
            }
            if (editor::kit::popup_open()) { // the steps of Snap: over the buttons on its right
                ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true);
                frame(x, kToolbar, false, state);
                ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false);
                frame(x, kToolbar, false, state);
                ++popups;
            }
        }
        return found;
    }
};

} // namespace

TEST_CASE("the view's toolbar gives the command of the button under the pointer", "[editor][ui]") {
    View view;
    using enum MenuCommand;
    // Below this the names of the Play buttons do not fit: their icons stay.
    view.width = GENERATE(kWidth, 460.0F);
    const auto expected = [](MenuCommand mode, const std::vector<MenuCommand>& play) {
        std::vector all{mode,      ToolSelect,      ToolMove,  ToolRotate,
                        ToolScale, ToggleLocalAxes, ToggleSnap};
        all.insert(all.end(), play.begin(), play.end());
        return all;
    };
    CHECK(view.toolbar({}) == expected(ViewUnlit, {Play}));
    CHECK(view.toolbar({.lit = false, .local_axes = true}) == expected(ViewLit, {Play}));
    CHECK(view.toolbar({.playing = true}) == expected(ViewUnlit, {Pause, Stop}));
    CHECK(view.toolbar({.playing = true, .paused = true}) ==
          expected(ViewUnlit, {Play, Step, Stop}));
    CHECK(view.popups > 0);
    CHECK(view.steps == editor::SnapSteps{});
}

TEST_CASE("the view takes clicks and dropped assets, lit and unlit", "[editor][ui]") {
    View view;
    CHECK(view.panel.mode() == ViewMode::Lit); // at each start
    const ViewMode mode = GENERATE(ViewMode::Lit, ViewMode::Unlit);
    view.panel.set_mode(mode);
    constexpr float kX = 350.0F;
    constexpr float kY = 300.0F;
    view.frame(kX, kY, false);
    view.frame(kX, kY, false);
    REQUIRE(view.panel.is_visible());
    const editor::ViewportImageRegion image = view.panel.image_region();

    view.frame(kX, kY, true);
    REQUIRE(view.pick.has_value());
    CHECK(static_cast<float>(view.pick->x) == kX - image.min.x);
    CHECK(static_cast<float>(view.pick->y) == kY - image.min.y);
    view.frame(kX, kY, false);
    CHECK_FALSE(view.pick.has_value());

    constexpr float kSourceX = kWidth + 45.0F;
    constexpr float kSourceY = 45.0F;
    view.frame(kSourceX, kSourceY, false);
    view.frame(kSourceX, kSourceY, true);
    view.frame(kSourceX - 20.0F, kSourceY, true);
    view.frame(kX, kY, true);
    view.frame(kX, kY, true);
    CHECK_FALSE(view.drop.has_value());
    view.frame(kX, kY, false);
    REQUIRE(view.drop.has_value());
    CHECK(view.drop->cursor.x == kX);
    CHECK(view.drop->cursor.y == kY);
    CHECK_FALSE(view.pick.has_value()); // a drop selects nothing
}
