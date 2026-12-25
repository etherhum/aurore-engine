// 0051:T005: the keyboard over the editor's windows. Each key gives its command where it belongs,
// and none while something else has the keyboard.

#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <imgui.h>
#include <optional>
#include <string_view>

#include "../editor/edit_history.hpp"
#include "../editor/hierarchy_panel.hpp"
#include "../editor/keymap.hpp"
#include "../editor/keys.hpp"
#include "../editor/kit/frame.hpp"
#include "../editor/kit/input.hpp"
#include "../editor/kit/menus.hpp"
#include "../editor/kit/widgets.hpp"
#include "../editor/selection_state.hpp"
#include "../editor/view_toolbar.hpp"

namespace editor = aurore::editor;
namespace kit = editor::kit;
using editor::MenuCommand;

namespace {

constexpr ImVec2 kInView = {100.0F, 300.0F};
constexpr ImVec2 kInHierarchy = {500.0F, 300.0F};
constexpr ImVec2 kInOther = {900.0F, 300.0F};
constexpr ImGuiKey kDeleteKey =
    editor::kKeySystem == editor::KeySystem::Mac ? ImGuiKey_Backspace : ImGuiKey_Delete;

// The view, the Hierarchy and a window with a text field and a number, side by side.
struct Desk {
    aurore::scene_io::Scene scene;
    editor::SelectionState selection;
    editor::EditHistory history;
    std::optional<MenuCommand> command;
    std::array<char, 32> text{};
    float number = 1.0F;
    bool playing = false;
    editor::SnapSteps steps;
    bool menu_open = false;
    bool submenu_open = false;
    kit::Rect field;
    kit::Rect drag;
    ImVec2 pointer = kInOther;

    Desk() {
        kit::create_context(nullptr, AURORE_EDITOR_FONTS_DIR);
        ImGuiIO& io = ImGui::GetIO();
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.DisplaySize = ImVec2(1200.0F, 600.0F);
        io.DeltaTime = 1.0F / 60.0F;
        frame();
        frame();
    }
    ~Desk() {
        kit::destroy_context();
    }
    Desk(const Desk&) = delete;
    Desk& operator=(const Desk&) = delete;
    Desk(Desk&&) = delete;
    Desk& operator=(Desk&&) = delete;

    void frame(bool down = false) {
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(pointer.x, pointer.y);
        io.AddMouseButtonEvent(0, down);
        kit::begin_frame();
        if (const kit::Scope bar = kit::menu_bar()) {
            const kit::Scope file = kit::menu("File");
            menu_open = static_cast<bool>(file);
            submenu_open = false;
            if (file) {
                const kit::Scope more = kit::menu("More");
                submenu_open = static_cast<bool>(more);
                if (more) {
                    kit::menu_item("Item");
                }
            }
        }
        place(0.0F);
        static_cast<void>(editor::draw_view_toolbar({.playing = playing}, steps));
        ImGui::SetWindowSize(editor::kViewWindow, ImVec2(400.0F, 500.0F)); // not its first size
        place(400.0F);
        static_cast<void>(editor::draw_hierarchy_panel(scene, selection, history));
        place(800.0F);
        {
            const kit::Scope window = kit::window("Other");
            kit::text_field("Text", text);
            field = kit::item_rect();
            kit::drag("Number", number, {.speed = 0.1F});
            drag = kit::item_rect();
        }
        command = editor::pressed_command(playing);
        kit::end_frame();
    }
    static void place(float x) {
        ImGui::SetNextWindowPos(ImVec2(x, 40.0F));
        ImGui::SetNextWindowSize(ImVec2(400.0F, 500.0F));
    }
    void click(ImVec2 at) {
        pointer = at;
        frame();
        frame(true);
        frame();
    }
    static ImVec2 middle(const kit::Rect& rect) {
        return {(rect.min_x + rect.max_x) * 0.5F, (rect.min_y + rect.max_y) * 0.5F};
    }
    // Presses the chord, holds it for a second, and lets go. The command must come once.
    std::optional<MenuCommand> press(ImGuiKey key, ImGuiKeyChord modifiers = ImGuiMod_None,
                                     bool down = false) {
        ImGuiIO& io = ImGui::GetIO();
        const auto hold = [&](bool held) {
            for (const ImGuiKey modifier :
                 {ImGuiMod_Ctrl, ImGuiMod_Shift, ImGuiMod_Alt, ImGuiMod_Super}) {
                if ((modifiers & modifier) != 0) {
                    io.AddKeyEvent(modifier, held);
                }
            }
        };
        hold(true);
        frame(down);
        io.AddKeyEvent(key, true);
        std::optional<MenuCommand> found;
        for (int i = 0; i < 60; ++i) {
            frame(down);
            if (command) {
                CHECK_FALSE(found.has_value());
                found = command;
            }
        }
        io.AddKeyEvent(key, false);
        hold(false);
        frame(down);
        frame(down);
        return found;
    }
};

// ImGui swaps Ctrl and Cmd itself on a Mac: this is Cmd there.
#ifdef __APPLE__
constexpr ImGuiKeyChord kCommand = ImGuiMod_Super;
constexpr ImGuiKeyChord kOther = ImGuiMod_Ctrl;
#else
constexpr ImGuiKeyChord kCommand = ImGuiMod_Ctrl;
constexpr ImGuiKeyChord kOther = ImGuiMod_Super;
#endif

} // namespace

TEST_CASE("each key gives its command where it belongs", "[editor][ui][keymap]") {
    Desk desk;
    using enum MenuCommand;
    desk.click(kInView);
    CHECK(desk.press(ImGuiKey_Q) == ToolSelect);
    CHECK(desk.press(ImGuiKey_W) == ToolMove);
    CHECK(desk.press(ImGuiKey_X) == ToggleLocalAxes);
    CHECK(desk.press(ImGuiKey_E) == ToolRotate);
    CHECK(desk.press(ImGuiKey_R) == ToolScale);
    CHECK(desk.press(ImGuiKey_F) == FrameSelected);
    CHECK_FALSE(desk.press(ImGuiKey_T));
    CHECK(desk.press(ImGuiKey_S, kCommand) == SaveScene);
    CHECK(desk.press(ImGuiKey_S, kCommand | ImGuiMod_Shift) == SaveSceneAs);
    CHECK(desk.press(ImGuiKey_O, kCommand) == LoadScene);
    CHECK(desk.press(ImGuiKey_N, kCommand) == NewScene);
    CHECK(desk.press(ImGuiKey_Z, kCommand) == Undo);
    CHECK(desk.press(ImGuiKey_Z, kCommand | ImGuiMod_Shift) == Redo);
    CHECK(desk.press(ImGuiKey_Y, kCommand) == Redo);
    CHECK(desk.press(ImGuiKey_D, kCommand) == Duplicate);
    CHECK(desk.press(ImGuiKey_A, kCommand) == SelectAll);
    CHECK(desk.press(ImGuiKey_P, kCommand) == Play);
    // Not with a modifier too many, or with the other system's.
    CHECK_FALSE(desk.press(ImGuiKey_W, ImGuiMod_Shift));
    CHECK_FALSE(desk.press(ImGuiKey_W, ImGuiMod_Alt));
    CHECK_FALSE(desk.press(ImGuiKey_W, kOther));
    CHECK_FALSE(desk.press(ImGuiKey_S, kOther));
    CHECK_FALSE(desk.press(ImGuiKey_S, kCommand | ImGuiMod_Alt));

    CHECK(desk.press(kDeleteKey) == Delete);
    CHECK(desk.press(ImGuiKey_F2) == Rename);
    CHECK_FALSE(desk.press(ImGuiKey_Enter));
    desk.click(kInHierarchy);
    CHECK(desk.press(kDeleteKey) == Delete);
    CHECK(desk.press(ImGuiKey_F2) == Rename);
    CHECK(desk.press(ImGuiKey_W) == ToolMove);
    // Another window has the keyboard: it is not the entity that would go.
    desk.click(kInOther);
    CHECK_FALSE(desk.press(kDeleteKey));
    CHECK_FALSE(desk.press(ImGuiKey_F2));
    CHECK(desk.press(ImGuiKey_W) == ToolMove);

    CHECK_FALSE(desk.press(ImGuiKey_Escape)); // never quits (0051:T007)
    desk.playing = true;
    CHECK(desk.press(ImGuiKey_P, kCommand) == Stop);
    CHECK(desk.press(ImGuiKey_Escape) == Stop);
}

TEST_CASE("no key acts while text is typed or a value is dragged", "[editor][ui][keymap]") {
    Desk desk;
    desk.click(Desk::middle(desk.field));
    REQUIRE(kit::wants_text());
    for (const ImGuiKey key : {ImGuiKey_W, ImGuiKey_F, ImGuiKey_F2, kDeleteKey}) {
        CHECK_FALSE(desk.press(key));
    }
    CHECK_FALSE(desk.press(ImGuiKey_S, kCommand));
    CHECK_FALSE(desk.press(ImGuiKey_Z, kCommand));
    REQUIRE(kit::wants_text());
    // Escape and Enter end the typing and do nothing else.
    CHECK_FALSE(desk.press(ImGuiKey_Escape));
    CHECK_FALSE(kit::wants_text());
    desk.click(Desk::middle(desk.field));
    REQUIRE(kit::wants_text());
    CHECK_FALSE(desk.press(ImGuiKey_Enter));
    CHECK_FALSE(kit::wants_text());

    desk.pointer = Desk::middle(desk.drag);
    desk.frame();
    desk.frame(true);
    REQUIRE(kit::any_item_active());
    CHECK_FALSE(desk.press(ImGuiKey_W, ImGuiMod_None, true));
    CHECK_FALSE(desk.press(ImGuiKey_Z, kCommand, true));
}

TEST_CASE("no tool is chosen while the right button flies the camera", "[editor][ui][keymap]") {
    Desk desk;
    desk.click(kInView);
    ImGui::GetIO().AddMouseButtonEvent(1, true);
    desk.frame();
    for (const ImGuiKey key : {ImGuiKey_W, ImGuiKey_A, ImGuiKey_S, ImGuiKey_D, ImGuiKey_Q}) {
        CHECK_FALSE(desk.press(key));
    }
    // A key that is still down when the button goes up does nothing either.
    ImGui::GetIO().AddKeyEvent(ImGuiKey_W, true);
    desk.frame();
    ImGui::GetIO().AddMouseButtonEvent(1, false);
    for (int i = 0; i < 30; ++i) {
        desk.frame();
        CHECK_FALSE(desk.command.has_value());
    }
    ImGui::GetIO().AddKeyEvent(ImGuiKey_W, false);
    desk.frame();
    CHECK(desk.press(ImGuiKey_W) == MenuCommand::ToolMove);
}

TEST_CASE("Escape closes the open menu and does nothing else", "[editor][ui][keymap]") {
    Desk desk;
    desk.click(kInView);
    desk.click({20.0F, 8.0F});
    REQUIRE(desk.menu_open);
    CHECK_FALSE(desk.press(ImGuiKey_W));
    CHECK_FALSE(desk.press(ImGuiKey_S, kCommand));
    desk.click({30.0F, 32.0F});
    REQUIRE(desk.submenu_open);

    CHECK_FALSE(desk.press(ImGuiKey_Escape));
    CHECK_FALSE(desk.menu_open);
    CHECK_FALSE(kit::popup_open());
    // The view has the keyboard again.
    CHECK(desk.press(kDeleteKey) == MenuCommand::Delete);
}
