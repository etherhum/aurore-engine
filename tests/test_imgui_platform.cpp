// The editor's ImGui bridge on a Mac (0049:T002): the window's SDL events reach ImGui through the
// private hook, a captured mouse keeps them away, and the engine receives them in both cases.
// SDL's dummy video driver: no display.

#include <aurore/platform/input.hpp>
#include <aurore/platform/window.hpp>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_video.h>
#include <catch2/catch_test_macros.hpp>
#include <imgui.h>
#include <memory>
#include <optional>
#include <string_view>

#include "../editor/imgui_platform.hpp"
#include "../editor/kit/input.hpp"

using namespace aurore;
using platform::Key;

namespace {

class Editor {
public:
    Editor() {
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        window_ = platform::Window::create({.width = 640, .height = 480}, input_);
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        // No renderer: ImGui needs an atlas only.
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        bridge_.emplace(*window_, blocked);
        frame();
    }
    ~Editor() {
        close_bridge();
        ImGui::DestroyContext();
    }
    Editor(const Editor&) = delete;
    Editor& operator=(const Editor&) = delete;

    void close_bridge() {
        bridge_.reset();
    }
    void pump() {
        input_.begin_frame();
        window_->pump_events();
    }
    void frame() {
        pump();
        bridge_->new_frame();
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0.0F, 0.0F});
        ImGui::SetNextWindowSize({400.0F, 100.0F});
        ImGui::Begin("Test");
        if (focus_text) {
            ImGui::SetKeyboardFocusHere();
            focus_text = false;
        }
        ImGui::InputText("text", text, sizeof(text));
        if (ImGui::Button("button")) {
            ++clicks;
        }
        button_center = {(ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) / 2.0F,
                         (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) / 2.0F};
        ImGui::End();
        shortcut = ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_P, false);
        ImGui::EndFrame();
    }
    // ImGui may spread one pump's events over several frames.
    void frames() {
        for (int i = 0; i < 4; ++i) {
            frame();
        }
    }
    [[nodiscard]] const platform::InputState& input() const {
        return input_.state();
    }

    bool blocked = false;
    bool focus_text = false;
    bool shortcut = false;
    int clicks = 0;
    ImVec2 button_center;
    char text[32] = {};

private:
    platform::InputSystem input_;
    std::unique_ptr<platform::Window> window_;
    std::optional<editor::ImGuiPlatform> bridge_;
};

SDL_WindowID window_id() {
    int count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    REQUIRE(count == 1);
    const SDL_WindowID id = SDL_GetWindowID(windows[0]);
    SDL_free(windows);
    return id;
}

void push_key(SDL_Scancode scancode, SDL_Keycode key, bool down, SDL_Keymod mods) {
    SDL_Event event{};
    event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    event.key.windowID = window_id();
    event.key.scancode = scancode;
    event.key.key = key;
    event.key.mod = mods;
    event.key.down = down;
    REQUIRE(SDL_PushEvent(&event));
}

void push_motion(float x, float y) {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.windowID = window_id();
    event.motion.x = x;
    event.motion.y = y;
    REQUIRE(SDL_PushEvent(&event));
}

void push_button(bool down) {
    SDL_Event event{};
    event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.windowID = window_id();
    event.button.button = SDL_BUTTON_LEFT;
    event.button.down = down;
    REQUIRE(SDL_PushEvent(&event));
}

void push_text(const char* text) {
    SDL_Event event{};
    event.type = SDL_EVENT_TEXT_INPUT;
    event.text.windowID = window_id();
    event.text.text = text;
    REQUIRE(SDL_PushEvent(&event));
}

} // namespace

TEST_CASE("The Mac bridge gives ImGui the mouse, the keys and the text", "[editor][ui]") {
    Editor editor;
    push_motion(120.0F, 40.0F);
    editor.frames();
    CHECK(ImGui::GetIO().MousePos.x == 120.0F);
    CHECK(ImGui::GetIO().MousePos.y == 40.0F);
    CHECK(editor.input().mouse_x() == 120.0F);

    push_button(true);
    editor.frame();
    CHECK(ImGui::GetIO().MouseDown[0]);
    CHECK(editor.input().is_mouse_down(platform::MouseButton::Left));
    push_button(false);
    editor.frames();
    CHECK_FALSE(ImGui::GetIO().MouseDown[0]);

    // Cmd is what ImGui calls Ctrl on a Mac; the real Ctrl key is not.
    push_key(SDL_SCANCODE_LGUI, SDLK_LGUI, true, SDL_KMOD_LGUI);
    editor.frame();
    push_key(SDL_SCANCODE_P, SDLK_P, true, SDL_KMOD_LGUI);
    editor.frame();
    CHECK(editor.shortcut);
    CHECK(editor.input().is_down(Key::Command));
    CHECK(editor.input().was_pressed(Key::P));
    push_key(SDL_SCANCODE_P, SDLK_P, false, SDL_KMOD_LGUI);
    push_key(SDL_SCANCODE_LGUI, SDLK_LGUI, false, SDL_KMOD_NONE);
    editor.frames();
    push_key(SDL_SCANCODE_LCTRL, SDLK_LCTRL, true, SDL_KMOD_LCTRL);
    editor.frame();
    push_key(SDL_SCANCODE_P, SDLK_P, true, SDL_KMOD_LCTRL);
    editor.frame();
    CHECK_FALSE(editor.shortcut);
    push_key(SDL_SCANCODE_P, SDLK_P, false, SDL_KMOD_LCTRL);
    push_key(SDL_SCANCODE_LCTRL, SDLK_LCTRL, false, SDL_KMOD_NONE);
    editor.frames();

    editor.focus_text = true;
    editor.frames();
    REQUIRE(ImGui::GetIO().WantTextInput);
    push_text("z\u00E9\u6771");
    editor.frames();
    CHECK(std::string_view(editor.text) == "z\u00E9\u6771");

    ImGui::SetClipboardText("copi\u00E9");
    CHECK(std::string_view(ImGui::GetClipboardText()) == "copi\u00E9");
}

TEST_CASE("The Mac bridge gives the shortcuts their keys", "[editor][ui][keymap]") {
    Editor editor;
    struct Pair {
        SDL_Scancode scancode;
        SDL_Keycode key;
        aurore::editor::kit::Key expected;
    };
    using Shortcut = aurore::editor::kit::Key;
    // The last one is a French keyboard: its W is where a US one has Z.
    for (const Pair& pair : {Pair{SDL_SCANCODE_RETURN, SDLK_RETURN, Shortcut::Enter},
                             {SDL_SCANCODE_ESCAPE, SDLK_ESCAPE, Shortcut::Escape},
                             {SDL_SCANCODE_BACKSPACE, SDLK_BACKSPACE, Shortcut::Backspace},
                             {SDL_SCANCODE_DELETE, SDLK_DELETE, Shortcut::Delete},
                             {SDL_SCANCODE_F2, SDLK_F2, Shortcut::F2},
                             {SDL_SCANCODE_E, SDLK_E, Shortcut::E},
                             {SDL_SCANCODE_Z, SDLK_W, Shortcut::W}}) {
        CAPTURE(pair.key);
        push_key(pair.scancode, pair.key, true, SDL_KMOD_NONE);
        editor.frame();
        CHECK(aurore::editor::kit::key_pressed(pair.expected));
        CHECK(aurore::editor::kit::modifiers() == aurore::editor::kit::Modifiers{});
        push_key(pair.scancode, pair.key, false, SDL_KMOD_NONE);
        editor.frames();
    }
}

TEST_CASE("A quick click on a Mac lands where the mouse was, not where it went next",
          "[editor][ui]") {
    Editor editor;
    editor.frames();
    // All between two frames, as with a slow frame.
    push_motion(editor.button_center.x, editor.button_center.y);
    push_button(true);
    push_button(false);
    push_motion(300.0F, 300.0F);
    editor.frames();
    CHECK(editor.clicks == 1);
    CHECK(ImGui::GetIO().MousePos.x == 300.0F);
}

TEST_CASE("The Mac bridge keeps input from ImGui while the mouse is captured", "[editor][ui]") {
    Editor editor;
    push_motion(10.0F, 20.0F);
    push_button(true);
    editor.frames();
    REQUIRE(ImGui::GetIO().MouseDown[0]);

    editor.blocked = true;
    push_motion(300.0F, 200.0F);
    push_key(SDL_SCANCODE_W, SDLK_W, true, SDL_KMOD_NONE);
    push_text("w");
    editor.frame();
    CHECK(editor.input().is_down(Key::W));
    CHECK(editor.input().mouse_x() == 300.0F);
    CHECK(editor.input().text() == U"w");
    editor.frames();
    CHECK(ImGui::GetIO().MousePos.x == 10.0F);
    CHECK_FALSE(ImGui::IsKeyDown(ImGuiKey_W));
    CHECK(ImGui::GetIO().InputQueueCharacters.empty());

    // The button of the click that captured is released, another click does not arrive.
    push_button(false);
    editor.frames();
    CHECK_FALSE(ImGui::GetIO().MouseDown[0]);
    push_button(true);
    editor.frames();
    CHECK(editor.input().is_mouse_down(platform::MouseButton::Left));
    CHECK_FALSE(ImGui::GetIO().MouseDown[0]);
    push_button(false);

    editor.blocked = false;
    push_motion(30.0F, 40.0F);
    editor.frames();
    CHECK(ImGui::GetIO().MousePos.x == 30.0F);

    // Nothing reaches ImGui once the bridge is gone.
    editor.close_bridge();
    push_motion(50.0F, 60.0F);
    editor.pump();
    CHECK(editor.input().mouse_x() == 50.0F);
}
