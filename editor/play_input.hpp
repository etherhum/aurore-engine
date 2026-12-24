#pragma once

#include <aurore/input/actions.hpp>
#include <aurore/platform/input.hpp>

#include <cstdint>

namespace aurore::editor {

// Play input in the editor (spec 0030-input-actions T003, ADR-0027 sections 3, 6 and 7):
// click-to-capture, the release rules, which devices drive the actions, and the Input panel's
// model. ImGui-free and window-free (Main applies the decisions to the window and ImGui).

// Why a capture ended; logged once per release.
enum class CaptureRelease : std::uint8_t {
    None,
    Escape,     // Escape while captured (it does not stop Play)
    Paused,     // Play paused
    Stopped,    // Play stopped (Stop, Ctrl+P, a backend failure)
    FocusLost,  // the window lost focus (Alt+Tab, a click elsewhere)
    Minimized,  // the window is minimized
    WindowLost, // the window released it itself (moved, resized, closed)
};

[[nodiscard]] const char* capture_release_text(CaptureRelease release) noexcept;

// The facts of one frame, read before the panels are drawn.
struct CaptureFrame {
    bool playing = false;
    bool paused = false;
    bool focused = false;
    bool minimized = false;
    // Escape was pressed this frame and no text field or popup owns it.
    bool escape_pressed = false;
    // The window still holds the capture it was given (false once it released it itself).
    bool window_captured = false;
};

// What Main applies this frame.
struct CaptureUpdate {
    // Release the window's capture (and give ImGui its input back); `release` says why.
    CaptureRelease release = CaptureRelease::None;
    // Escape was pressed while captured: it released (or a release happened anyway) and must not
    // also stop Play or close the editor.
    bool escape_consumed = false;
};

// The capture rule (ADR-0027 section 3): a click in a view while Play runs (not paused) captures;
// Escape while captured releases first (Escape without capture keeps stopping Play, ADR-0026);
// Pause, Stop, focus loss and minimizing always release, and so does the window on its own.
class PlayMouseCapture {
public:
    // Before the panels: the releases. Escape is consumed only when it released the capture.
    [[nodiscard]] CaptureUpdate begin_frame(const CaptureFrame& frame) noexcept;

    // A left click admitted in a view image this frame. Returns true when it captures (Play
    // running, focused, not minimized, not already captured): Main then captures the window to
    // that view and does not treat the click as a pick.
    [[nodiscard]] bool click_in_view(const CaptureFrame& frame) noexcept;

    // The window refused the capture (nothing captured).
    void capture_failed() noexcept {
        captured_ = false;
    }

    [[nodiscard]] bool captured() const noexcept {
        return captured_;
    }

private:
    bool captured_ = false;
};

// Which devices drive the actions this frame (ADR-0027 section 6).
struct ActionRouting {
    // Keyboard and mouse: only while captured.
    bool keyboard_mouse = false;
    // Gamepad: while Play runs and is not paused, unless a text field has keyboard focus.
    bool gamepad = false;
};

[[nodiscard]] ActionRouting route_actions(bool captured, bool playing, bool paused,
                                          bool text_field_focused) noexcept;

// The modifier of the editor's shortcuts. ImGui makes the same choice for its own (io.KeyCtrl is
// Cmd on a Mac).
#ifdef __APPLE__
inline constexpr platform::Key kShortcutKey = platform::Key::Command;
#else
inline constexpr platform::Key kShortcutKey = platform::Key::Control;
#endif

// While captured, ImGui gets no mouse or keyboard input and only Escape and Ctrl+P (Cmd+P on a
// Mac) act on the editor; Ctrl+P is then read from the platform keys (Alt is not tracked there, so
// Ctrl+Alt+P also counts). Outside capture the ImGui shortcuts keep their own gate (ADR-0018
// section 3).
[[nodiscard]] bool captured_play_shortcut(const platform::InputState& input) noexcept;

// This frame's actions from the routed devices: the keyboard/mouse and gamepad bindings combined.
struct FrameActions {
    input::ActionState keyboard_mouse; // zero when not routed
    input::ActionState gamepad;        // zero when not routed
    input::ActionState combined;
};

[[nodiscard]] FrameActions resolve_frame_actions(const platform::InputState& input,
                                                 const ActionRouting& routing,
                                                 float frame_seconds) noexcept;

// The device that last drove an action.
enum class ActionDevice : std::uint8_t { None, KeyboardMouse, Gamepad };

[[nodiscard]] const char* action_device_text(ActionDevice device) noexcept;

// The Input panel's model (ADR-0027 section 7): the latest frame's actions, the device that last
// drove each action, and jump press/release counts so a one-frame edge stays visible. Cleared
// when Play starts.
class InputPanelModel {
public:
    void add_frame(const FrameActions& frame) noexcept;
    void clear() noexcept {
        *this = InputPanelModel{};
    }

    [[nodiscard]] const input::ActionState& latest() const noexcept {
        return latest_;
    }
    [[nodiscard]] ActionDevice move_device() const noexcept {
        return move_device_;
    }
    [[nodiscard]] ActionDevice look_device() const noexcept {
        return look_device_;
    }
    [[nodiscard]] ActionDevice jump_device() const noexcept {
        return jump_device_;
    }
    [[nodiscard]] std::uint32_t jump_presses() const noexcept {
        return jump_presses_;
    }
    [[nodiscard]] std::uint32_t jump_releases() const noexcept {
        return jump_releases_;
    }

private:
    input::ActionState latest_;
    ActionDevice move_device_ = ActionDevice::None;
    ActionDevice look_device_ = ActionDevice::None;
    ActionDevice jump_device_ = ActionDevice::None;
    std::uint32_t jump_presses_ = 0;
    std::uint32_t jump_releases_ = 0;
};

} // namespace aurore::editor
