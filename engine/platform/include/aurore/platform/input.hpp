#pragma once

#include <cstddef>

namespace aurore::platform {

// Keys covered by the M1 input abstraction. Intentionally minimal (spec
// 0001-platform-layer, R3 + non-goals): gamepad/controller input and an
// exhaustive keyboard mapping are added later, when a feature needs them.
enum class Key {
    Unknown = 0,
    W,
    A,
    S,
    D,
    G, // spec 0009 T013 - lighting_demo's shadow on/off toggle.
    H, // spec 0008 T012 - lighting_demo's per-cluster light-count heatmap toggle.
    J, // spec 0011 T007 - scene_demo's Scene::save() trigger.
    K, // spec 0011 T007 - scene_demo's Scene::load() trigger.
    Space,
    Escape,
    Up,
    Down,
    Left,
    Right,
    Count,
};

enum class MouseButton {
    Left = 0,
    Right,
    Middle,
    Count,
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

    [[nodiscard]] const InputState& state() const noexcept {
        return state_;
    }

private:
    InputState state_;
};

} // namespace aurore::platform
