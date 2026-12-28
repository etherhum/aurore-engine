#pragma once

#include <cstddef>
#include <string_view>

namespace aurore::platform {

// Keys covered by the M1 input abstraction. Intentionally minimal (spec
// 0001-platform-layer, R3 + non-goals): an exhaustive keyboard mapping is
// added later, when a feature needs it. Gamepads use GamepadButton and
// GamepadAxis below (spec 0030-input-actions T002).
enum class Key {
    Unknown = 0,
    W,
    A,
    S,
    D,
    G, // spec 0009 T013 - lighting_demo's shadow on/off toggle.
    H, // spec 0008 T012 - lighting_demo's per-cluster light-count heatmap toggle.
    J, // spec 0011 T007 - the retired scene_demo sample's Scene::save() trigger.
    K, // spec 0011 T007 - the retired scene_demo sample's Scene::load() trigger.
    Space,
    Escape,
    Up,
    Down,
    Left,
    Right,
    P,       // spec 0030 T003 - Ctrl+P stops Play while the mouse is captured (ImGui gets no keys).
    Control, // spec 0030 T003 - either Ctrl key, for Ctrl+P above.
    Command, // spec 0049 T002 - either Cmd key, for Cmd+P on a Mac. Never down on Windows.
    Shift,   // spec 0054 T005 - either Shift key: the action `run`.
    Count,
};

enum class MouseButton {
    Left = 0,
    Right,
    Middle,
    Count,
};

// Gamepad buttons read by the engine (spec 0030-input-actions T002, ADR-0027
// sections 2 and 4). Intentionally minimal, like Key: a button is added when
// an action needs it. South is the bottom face button (A on an Xbox pad) and East the right one
// (B).
enum class GamepadButton {
    South = 0,
    East,
    Count,
};

// Gamepad stick axes, each in [-1, 1] as the device reports it (no dead zone:
// the action layer applies it). +x is right, +y is up (stick pushed away
// from the player).
enum class GamepadAxis {
    LeftX = 0,
    LeftY,
    RightX,
    RightY,
    Count,
};

// One poll of the gamepad, as the platform backend reads it once per frame.
// A backend without a gamepad (none connected, or no gamepad runtime) gives
// the default value: disconnected, axes at zero, buttons up.
struct GamepadReading {
    static constexpr std::size_t axis_count = static_cast<std::size_t>(GamepadAxis::Count);
    static constexpr std::size_t button_count = static_cast<std::size_t>(GamepadButton::Count);

    bool connected = false;
    float axes[axis_count] = {};
    bool buttons[button_count] = {};
};

// What a gamepad reading changed about the connection, so the platform logs
// each connection and disconnection exactly once.
enum class GamepadChange {
    None,
    Connected,
    Disconnected,
};

// A per-frame snapshot of input state. Produced by InputSystem; consumers
// never see raw platform events/messages.
class InputState {
public:
    [[nodiscard]] bool is_down(Key key) const noexcept {
        return down_[index(key)];
    }
    [[nodiscard]] bool was_pressed(Key key) const noexcept {
        return pressed_[index(key)];
    }
    [[nodiscard]] bool was_released(Key key) const noexcept {
        return released_[index(key)];
    }

    [[nodiscard]] bool is_mouse_down(MouseButton button) const noexcept {
        return mouse_down_[mouse_index(button)];
    }

    [[nodiscard]] float mouse_x() const noexcept {
        return mouse_x_;
    }
    [[nodiscard]] float mouse_y() const noexcept {
        return mouse_y_;
    }

    // Accumulated scroll wheel delta for the current frame (spec
    // 0013-editor-inspector-gizmos T004b - the editor's orbit camera
    // needs zoom; no prior consumer needed this). Positive = away from
    // the user (scroll up/forward), matching WM_MOUSEWHEEL's own sign
    // convention. Reset to 0 every frame by InputSystem::begin_frame().
    [[nodiscard]] float mouse_scroll_delta() const noexcept {
        return mouse_scroll_delta_;
    }

    // Relative mouse motion accumulated during the current frame (spec
    // 0030-input-actions T001, ADR-0027 section 1), in mouse device counts
    // from Win32 Raw Input: unaccelerated, sub-pixel, independent of the
    // cursor position and of the window edges. +x is rightward, +y is
    // toward the user (Raw Input's own sign, like screen coordinates).
    // On a Mac SDL reports it with the system's pointer acceleration, and
    // only the captured mouse moves past the screen edges.
    // Reset to 0 every frame by InputSystem::begin_frame().
    [[nodiscard]] float mouse_delta_x() const noexcept {
        return mouse_delta_x_;
    }
    [[nodiscard]] float mouse_delta_y() const noexcept {
        return mouse_delta_y_;
    }

    // The gamepad (spec 0030-input-actions T002): one device, polled once
    // per frame. While disconnected the axes read 0 and the buttons up.
    // Pressed/released compare this frame's poll with the previous one.
    [[nodiscard]] bool gamepad_connected() const noexcept {
        return gamepad_connected_;
    }
    [[nodiscard]] float gamepad_axis(GamepadAxis axis) const noexcept {
        return gamepad_axes_[static_cast<std::size_t>(axis)];
    }
    [[nodiscard]] bool is_gamepad_down(GamepadButton button) const noexcept {
        return gamepad_down_[static_cast<std::size_t>(button)];
    }
    [[nodiscard]] bool was_gamepad_pressed(GamepadButton button) const noexcept {
        return gamepad_pressed_[static_cast<std::size_t>(button)];
    }
    [[nodiscard]] bool was_gamepad_released(GamepadButton button) const noexcept {
        return gamepad_released_[static_cast<std::size_t>(button)];
    }

    // The text typed during the current frame, in order (spec 0047 R4, ADR-0047 Decision 2):
    // Unicode scalar values without control characters. Separate from the keys: a key
    // never produces text here and text never presses a key. At most max_text_per_frame
    // values are kept per frame; later ones are dropped. Cleared by InputSystem::begin_frame().
    static constexpr std::size_t max_text_per_frame = 32;
    [[nodiscard]] std::u32string_view text() const noexcept {
        return {text_, text_count_};
    }

private:
    friend class InputSystem;

    static constexpr std::size_t key_count = static_cast<std::size_t>(Key::Count);
    static constexpr std::size_t mouse_button_count = static_cast<std::size_t>(MouseButton::Count);

    static std::size_t index(Key key) noexcept {
        return static_cast<std::size_t>(key);
    }
    static std::size_t mouse_index(MouseButton button) noexcept {
        return static_cast<std::size_t>(button);
    }

    bool down_[key_count] = {};
    bool pressed_[key_count] = {};
    bool released_[key_count] = {};
    bool mouse_down_[mouse_button_count] = {};
    float mouse_x_ = 0.0F;
    float mouse_y_ = 0.0F;
    float mouse_scroll_delta_ = 0.0F;
    float mouse_delta_x_ = 0.0F;
    float mouse_delta_y_ = 0.0F;
    bool gamepad_connected_ = false;
    float gamepad_axes_[GamepadReading::axis_count] = {};
    bool gamepad_down_[GamepadReading::button_count] = {};
    bool gamepad_pressed_[GamepadReading::button_count] = {};
    bool gamepad_released_[GamepadReading::button_count] = {};
    char32_t text_[max_text_per_frame] = {};
    std::size_t text_count_ = 0;
};

// Accumulates raw platform events during a frame and exposes a stable
// InputState snapshot. The platform window layer calls the on_*() methods;
// application/gameplay code only ever reads state().
class InputSystem {
public:
    // Clears the transient pressed/released sets. Must be called exactly
    // once per frame, before the platform pumps new events.
    void begin_frame() noexcept {
        for (bool& pressed : state_.pressed_) {
            pressed = false;
        }
        for (bool& released : state_.released_) {
            released = false;
        }
        state_.mouse_scroll_delta_ = 0.0F;
        state_.mouse_delta_x_ = 0.0F;
        state_.mouse_delta_y_ = 0.0F;
        for (bool& pressed : state_.gamepad_pressed_) {
            pressed = false;
        }
        for (bool& released : state_.gamepad_released_) {
            released = false;
        }
        state_.text_count_ = 0;
    }

    void on_key_event(Key key, bool is_down) noexcept {
        if (key == Key::Unknown) {
            return;
        }

        const std::size_t idx = InputState::index(key);
        const bool was_down = state_.down_[idx];
        state_.down_[idx] = is_down;

        if (is_down && !was_down) {
            state_.pressed_[idx] = true;
        } else if (!is_down && was_down) {
            state_.released_[idx] = true;
        }
    }

    // One typed character (see InputState::text()). Control characters, surrogates and values
    // beyond U+10FFFF are ignored, as is anything past the frame's capacity.
    void on_text(char32_t code_point) noexcept {
        const bool control = code_point < 0x20U || (code_point >= 0x7FU && code_point < 0xA0U);
        const bool surrogate = code_point >= 0xD800U && code_point <= 0xDFFFU;
        if (control || surrogate || code_point > 0x10FFFFU ||
            state_.text_count_ == InputState::max_text_per_frame) {
            return;
        }
        state_.text_[state_.text_count_++] = code_point;
    }

    void on_mouse_move(float x, float y) noexcept {
        state_.mouse_x_ = x;
        state_.mouse_y_ = y;
    }

    void on_mouse_button(MouseButton button, bool is_down) noexcept {
        state_.mouse_down_[InputState::mouse_index(button)] = is_down;
    }

    void on_mouse_scroll(float delta) noexcept {
        state_.mouse_scroll_delta_ += delta;
    }

    // Relative motion from one raw mouse report; several reports in a
    // frame add up (see InputState::mouse_delta_x()).
    void on_mouse_relative(float dx, float dy) noexcept {
        state_.mouse_delta_x_ += dx;
        state_.mouse_delta_y_ += dy;
    }

    // The window lost keyboard focus (ADR-0027 section 1): the OS will not
    // deliver the key-up/button-up messages of anything still held, so
    // every held key reads released this frame and every key and mouse
    // button reads up. The cursor position is kept. The gamepad's sticks
    // read 0 and its held buttons read released (it stays connected); the
    // backend polls it idle while in the background, so a button still held
    // when the window comes back reads pressed again on that frame.
    void on_focus_lost() noexcept {
        for (std::size_t idx = 0; idx < InputState::key_count; ++idx) {
            if (state_.down_[idx]) {
                state_.down_[idx] = false;
                state_.released_[idx] = true;
            }
        }
        for (bool& button : state_.mouse_down_) {
            button = false;
        }
        release_gamepad_input();
    }

    // This frame's gamepad poll (spec 0030-input-actions T002). Buttons that
    // went down/up since the previous poll read pressed/released; a
    // disconnected reading leaves the axes at 0 and releases every held
    // button. Returns the connection change so the caller logs it once.
    GamepadChange on_gamepad(const GamepadReading& reading) noexcept {
        const bool was_connected = state_.gamepad_connected_;
        state_.gamepad_connected_ = reading.connected;
        if (!reading.connected) {
            release_gamepad_input();
        } else {
            for (std::size_t idx = 0; idx < GamepadReading::axis_count; ++idx) {
                state_.gamepad_axes_[idx] = reading.axes[idx];
            }
            for (std::size_t idx = 0; idx < GamepadReading::button_count; ++idx) {
                const bool is_down = reading.buttons[idx];
                const bool was_down = state_.gamepad_down_[idx];
                state_.gamepad_down_[idx] = is_down;
                if (is_down && !was_down) {
                    state_.gamepad_pressed_[idx] = true;
                } else if (!is_down && was_down) {
                    state_.gamepad_released_[idx] = true;
                }
            }
        }
        if (reading.connected == was_connected) {
            return GamepadChange::None;
        }
        return reading.connected ? GamepadChange::Connected : GamepadChange::Disconnected;
    }

    [[nodiscard]] const InputState& state() const noexcept {
        return state_;
    }

private:
    // Sticks to 0 and every held gamepad button released; the connection is
    // kept (focus loss, disconnection).
    void release_gamepad_input() noexcept {
        for (float& axis : state_.gamepad_axes_) {
            axis = 0.0F;
        }
        for (std::size_t idx = 0; idx < GamepadReading::button_count; ++idx) {
            if (state_.gamepad_down_[idx]) {
                state_.gamepad_down_[idx] = false;
                state_.gamepad_released_[idx] = true;
            }
        }
    }

    InputState state_;
};

} // namespace aurore::platform
