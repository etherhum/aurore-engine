// The editor's ImGui bridge on Windows (0051:T012): ImGui works in window units, on a scaled
// display too.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <aurore/platform/input.hpp>
#include <aurore/platform/native_window.hpp>
#include <aurore/platform/window.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <imgui.h>
#include <memory>
#include <optional>

#include "../editor/imgui_platform.hpp"

using namespace aurore;

namespace {

class Editor {
public:
    Editor()
        : window_(platform::Window::create({.width = 640, .height = 480, .hidden = true}, input_)) {
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        // No renderer: ImGui needs an atlas only.
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        bridge_.emplace(*window_, blocked_);
        frame();
    }
    ~Editor() {
        bridge_.reset();
        ImGui::DestroyContext();
    }
    Editor(const Editor&) = delete;
    Editor& operator=(const Editor&) = delete;

    // Straight to the window procedure: nothing else comes between a message and the frame.
    void send(UINT message, WPARAM wparam, LPARAM lparam) const {
        SendMessageW(static_cast<HWND>(window_->native_window().window), message, wparam, lparam);
    }
    void scale(UINT dpi) const {
        RECT outer{0, 0, 960, 720};
        send(WM_DPICHANGED, MAKEWPARAM(dpi, dpi), reinterpret_cast<LPARAM>(&outer));
    }
    void frame() {
        bridge_->new_frame();
        ImGui::NewFrame();
        ImGui::EndFrame();
    }
    [[nodiscard]] const platform::InputState& input() const {
        return input_.state();
    }
    [[nodiscard]] platform::WindowGeometry geometry() const {
        return window_->geometry();
    }

private:
    bool blocked_ = false;
    platform::InputSystem input_;
    std::unique_ptr<platform::Window> window_;
    std::optional<editor::ImGuiPlatform> bridge_;
};

} // namespace

TEST_CASE("The Windows bridge gives ImGui window units on a scaled display", "[editor][ui]") {
    Editor editor;
    const ImGuiIO& io = ImGui::GetIO();
    editor.send(WM_MOUSEMOVE, 0, MAKELPARAM(300, 150));
    editor.frame();
    CHECK(io.DisplayFramebufferScale.x == 1.0F);
    CHECK(io.DisplaySize.x == static_cast<float>(editor.geometry().pixels.width));
    CHECK(io.MousePos.x == 300.0F);
    CHECK(io.MousePos.y == 150.0F);

    editor.scale(144);
    editor.send(WM_MOUSEMOVE, 0, MAKELPARAM(300, 150));
    editor.frame();
    const platform::WindowGeometry geometry = editor.geometry();
    REQUIRE(geometry.logical != geometry.pixels);
    CHECK(io.DisplaySize.x == static_cast<float>(geometry.logical.width));
    CHECK(io.DisplaySize.y == static_cast<float>(geometry.logical.height));
    // The interface covers the window's pixels and never more.
    const float width = io.DisplaySize.x * io.DisplayFramebufferScale.x;
    CHECK(width == Catch::Approx(static_cast<float>(geometry.pixels.width)));
    // ImGui rounds a position down to a whole unit.
    CHECK(io.MousePos.x == Catch::Approx(200.0F).margin(1.0));
    CHECK(io.MousePos.y == Catch::Approx(100.0F).margin(1.0));
    CHECK(editor.input().mouse_x() == 300.0F); // the engine works in pixels

    // A click lands where the pointer is in units, also with everything between two frames.
    editor.send(WM_MOUSEMOVE, 0, MAKELPARAM(90, 60));
    editor.send(WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(90, 60));
    editor.frame();
    CHECK(io.MouseDown[0]);
    CHECK(io.MouseClickedPos[0].x == Catch::Approx(60.0F).margin(1.0));
    CHECK(io.MouseClickedPos[0].y == Catch::Approx(40.0F).margin(1.0));
    editor.send(WM_LBUTTONUP, 0, MAKELPARAM(90, 60));
    editor.frame();

    // Back to a display at 100%.
    editor.scale(96);
    editor.send(WM_MOUSEMOVE, 0, MAKELPARAM(300, 150));
    editor.frame();
    CHECK(io.DisplayFramebufferScale.x == 1.0F);
    CHECK(io.MousePos.x == 300.0F);
}
