#include <aurore/input/actions.hpp>

#include <algorithm>
#include <cmath>

namespace aurore::input {

namespace {

using platform::GamepadAxis;
using platform::GamepadButton;
using platform::InputState;
using platform::Key;

// The longest frame the stick look integrates, like the tick clock's clamp
// (ADR-0013): a stall does not turn into a huge look.
constexpr float kMaxFrameSeconds = 0.25F;

float key_axis(const InputState& state, Key negative, Key positive) noexcept {
    float value = 0.0F;
    if (state.is_down(positive)) {
        value += 1.0F;
    }
    if (state.is_down(negative)) {
        value -= 1.0F;
    }
    return value;
}

// Scales `value` down to length 1 when it is longer; shorter values are
// kept, so an analog input below full deflection is not amplified.
Axis2 clamp_to_unit_length(Axis2 value) noexcept {
    const float length = std::hypot(value.x, value.y);
    if (length <= 1.0F) {
        return value;
    }
    return Axis2{.x = value.x / length, .y = value.y / length};
}

// No held state and no edge: the device did nothing with this button.
bool is_idle(const ButtonAction& button) noexcept {
    return !button.held && !button.pressed && !button.released;
}

// Whether the button was held before this snapshot's edges: a press means
// it was up before, unless it was also released and is held again (released
// then pressed); without a press, a release or a hold means it was down.
bool was_held_before(const ButtonAction& button) noexcept {
    if (button.pressed) {
        return button.released && button.held;
    }
    return button.held || button.released;
}

ButtonAction combine_button(const ButtonAction& first, const ButtonAction& second) noexcept {
    if (is_idle(second)) {
        return first;
    }
    if (is_idle(first)) {
        return second;
    }
    const bool held_before = was_held_before(first) || was_held_before(second);
    const bool held_now = first.held || second.held;
    const bool pressed = !held_before && (first.pressed || second.pressed);
    const bool released = !held_now && (held_before || first.pressed || second.pressed);
    return ButtonAction{.held = held_now, .pressed = pressed, .released = released};
}

} // namespace

ActionState resolve_keyboard_mouse(const InputState& state) noexcept {
    ActionState actions;
    actions.move = clamp_to_unit_length(
        Axis2{.x = key_axis(state, Key::A, Key::D), .y = key_axis(state, Key::S, Key::W)});
    // Raw Input's +y is toward the user; look's +y is up.
    actions.look = Axis2{.x = state.mouse_delta_x(), .y = -state.mouse_delta_y()};
    actions.jump = ButtonAction{.held = state.is_down(Key::Space),
                                .pressed = state.was_pressed(Key::Space),
                                .released = state.was_released(Key::Space)};
    actions.run = state.is_down(Key::Shift);
    return actions;
}

Axis2 apply_radial_dead_zone(Axis2 stick, float dead_zone) noexcept {
    const float length = std::hypot(stick.x, stick.y);
    if (!(length > dead_zone) || !std::isfinite(length) || dead_zone >= 1.0F) {
        return Axis2{};
    }
    const float scaled = std::min((length - dead_zone) / (1.0F - dead_zone), 1.0F);
    return Axis2{.x = stick.x / length * scaled, .y = stick.y / length * scaled};
}

ActionState resolve_gamepad(const InputState& state, float frame_seconds) noexcept {
    ActionState actions;
    if (!state.gamepad_connected()) {
        return actions;
    }
    actions.move = apply_radial_dead_zone(Axis2{.x = state.gamepad_axis(GamepadAxis::LeftX),
                                                .y = state.gamepad_axis(GamepadAxis::LeftY)},
                                          kStickDeadZone);
    const float seconds =
        std::isfinite(frame_seconds) ? std::clamp(frame_seconds, 0.0F, kMaxFrameSeconds) : 0.0F;
    const Axis2 look_stick =
        apply_radial_dead_zone(Axis2{.x = state.gamepad_axis(GamepadAxis::RightX),
                                     .y = state.gamepad_axis(GamepadAxis::RightY)},
                               kStickDeadZone);
    const float look_scale = kStickLookCountsPerSecond * seconds;
    actions.look = Axis2{.x = look_stick.x * look_scale, .y = look_stick.y * look_scale};
    actions.jump = ButtonAction{.held = state.is_gamepad_down(GamepadButton::South),
                                .pressed = state.was_gamepad_pressed(GamepadButton::South),
                                .released = state.was_gamepad_released(GamepadButton::South)};
    actions.run = state.is_gamepad_down(GamepadButton::East);
    return actions;
}

ActionState combine(const ActionState& first, const ActionState& second) noexcept {
    ActionState combined;
    combined.move = clamp_to_unit_length(
        Axis2{.x = first.move.x + second.move.x, .y = first.move.y + second.move.y});
    combined.look = Axis2{.x = first.look.x + second.look.x, .y = first.look.y + second.look.y};
    combined.jump = combine_button(first.jump, second.jump);
    combined.run = first.run || second.run;
    return combined;
}

void TickActionBuffer::add_frame(const ActionState& frame) noexcept {
    latest_ = frame;
    pending_look_.x += frame.look.x;
    pending_look_.y += frame.look.y;
    pending_pressed_ = pending_pressed_ || frame.jump.pressed;
    pending_released_ = pending_released_ || frame.jump.released;
}

ActionState TickActionBuffer::take_tick() noexcept {
    ActionState snapshot;
    snapshot.move = latest_.move;
    snapshot.run = latest_.run;
    snapshot.look = pending_look_;
    snapshot.jump = ButtonAction{
        .held = latest_.jump.held, .pressed = pending_pressed_, .released = pending_released_};
    pending_look_ = Axis2{};
    pending_pressed_ = false;
    pending_released_ = false;
    return snapshot;
}

void TickActionBuffer::clear() noexcept {
    *this = TickActionBuffer{};
}

} // namespace aurore::input
