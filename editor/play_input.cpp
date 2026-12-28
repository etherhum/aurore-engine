#include "play_input.hpp"

namespace aurore::editor {

namespace {

bool is_moving(const input::Axis2& value) noexcept {
    return value.x != 0.0F || value.y != 0.0F;
}

bool is_jumping(const input::ButtonAction& jump) noexcept {
    return jump.held || jump.pressed || jump.released;
}

} // namespace

const char* capture_release_text(CaptureRelease release) noexcept {
    switch (release) {
    case CaptureRelease::Escape:
        return "Escape";
    case CaptureRelease::Paused:
        return "Play paused";
    case CaptureRelease::Stopped:
        return "Play stopped";
    case CaptureRelease::FocusLost:
        return "focus lost";
    case CaptureRelease::Minimized:
        return "window minimized";
    case CaptureRelease::WindowLost:
        return "window moved, resized or closed";
    case CaptureRelease::None:
        break;
    }
    return "none";
}

CaptureUpdate PlayMouseCapture::begin_frame(const CaptureFrame& frame) noexcept {
    CaptureUpdate update;
    if (!captured_) {
        return update;
    }
    if (!frame.playing) {
        update.release = CaptureRelease::Stopped;
    } else if (frame.paused) {
        update.release = CaptureRelease::Paused;
    } else if (!frame.focused) {
        update.release = CaptureRelease::FocusLost;
    } else if (frame.minimized) {
        update.release = CaptureRelease::Minimized;
    } else if (!frame.window_captured) {
        update.release = CaptureRelease::WindowLost;
    } else if (frame.escape_pressed) {
        update.release = CaptureRelease::Escape;
    }
    if (update.release != CaptureRelease::None) {
        captured_ = false;
    }
    return update;
}

bool PlayMouseCapture::click_in_view(const CaptureFrame& frame) noexcept {
    if (captured_ || !frame.playing || frame.paused || !frame.focused || frame.minimized) {
        return false;
    }
    captured_ = true;
    return true;
}

ActionRouting route_actions(bool captured, bool playing, bool paused,
                            bool text_field_focused) noexcept {
    const bool running = playing && !paused;
    return ActionRouting{.keyboard_mouse = running && captured,
                         .gamepad = running && !text_field_focused};
}

FrameActions resolve_frame_actions(const platform::InputState& input, const ActionRouting& routing,
                                   float frame_seconds) noexcept {
    FrameActions frame;
    if (routing.keyboard_mouse) {
        frame.keyboard_mouse = input::resolve_keyboard_mouse(input);
    }
    if (routing.gamepad) {
        frame.gamepad = input::resolve_gamepad(input, frame_seconds);
    }
    frame.combined = input::combine(frame.keyboard_mouse, frame.gamepad);
    return frame;
}

const char* action_device_text(ActionDevice device) noexcept {
    switch (device) {
    case ActionDevice::KeyboardMouse:
        return "keyboard/mouse";
    case ActionDevice::Gamepad:
        return "gamepad";
    case ActionDevice::None:
        break;
    }
    return "none";
}

void InputPanelModel::add_frame(const FrameActions& frame) noexcept {
    latest_ = frame.combined;
    // The gamepad is checked second: when both drive an action in one frame, it is named.
    if (is_moving(frame.keyboard_mouse.move)) {
        move_device_ = ActionDevice::KeyboardMouse;
    }
    if (is_moving(frame.gamepad.move)) {
        move_device_ = ActionDevice::Gamepad;
    }
    if (is_moving(frame.keyboard_mouse.look)) {
        look_device_ = ActionDevice::KeyboardMouse;
    }
    if (is_moving(frame.gamepad.look)) {
        look_device_ = ActionDevice::Gamepad;
    }
    if (is_jumping(frame.keyboard_mouse.jump)) {
        jump_device_ = ActionDevice::KeyboardMouse;
    }
    if (is_jumping(frame.gamepad.jump)) {
        jump_device_ = ActionDevice::Gamepad;
    }
    if (frame.keyboard_mouse.run) {
        run_device_ = ActionDevice::KeyboardMouse;
    }
    if (frame.gamepad.run) {
        run_device_ = ActionDevice::Gamepad;
    }
    if (frame.combined.jump.pressed) {
        ++jump_presses_;
    }
    if (frame.combined.jump.released) {
        ++jump_releases_;
    }
}

} // namespace aurore::editor
