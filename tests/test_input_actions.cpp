// Spec 0030-input-actions T001 and T002 (ADR-0027 sections 1, 2, 4 and 8):
// the fixed default keyboard, mouse and gamepad bindings of the named
// actions, resolved from the platform's per-frame snapshot, the stick dead
// zone and the combination of both devices. Window-free and ImGui-free; the
// gamepad is a fake device (polled readings).

#include <aurore/input/actions.hpp>
#include <aurore/platform/input.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <initializer_list>

using aurore::input::ActionState;
using aurore::input::apply_radial_dead_zone;
using aurore::input::Axis2;
using aurore::input::ButtonAction;
using aurore::input::combine;
using aurore::input::kStickDeadZone;
using aurore::input::kStickLookCountsPerSecond;
using aurore::input::resolve_gamepad;
using aurore::input::resolve_keyboard_mouse;
using aurore::input::TickActionBuffer;
using aurore::platform::GamepadAxis;
using aurore::platform::GamepadButton;
using aurore::platform::GamepadReading;
using aurore::platform::InputSystem;
using aurore::platform::Key;
using aurore::platform::MouseButton;

namespace {

ActionState press_and_resolve(std::initializer_list<Key> keys) {
    InputSystem input;
    input.begin_frame();
    for (const Key key : keys) {
        input.on_key_event(key, true);
    }
    return resolve_keyboard_mouse(input.state());
}

struct Sticks {
    float left_x = 0.0F;
    float left_y = 0.0F;
    float right_x = 0.0F;
    float right_y = 0.0F;
};

GamepadReading pad(Sticks sticks, bool south = false) {
    GamepadReading reading;
    reading.connected = true;
    reading.axes[static_cast<std::size_t>(GamepadAxis::LeftX)] = sticks.left_x;
    reading.axes[static_cast<std::size_t>(GamepadAxis::LeftY)] = sticks.left_y;
    reading.axes[static_cast<std::size_t>(GamepadAxis::RightX)] = sticks.right_x;
    reading.axes[static_cast<std::size_t>(GamepadAxis::RightY)] = sticks.right_y;
    reading.buttons[static_cast<std::size_t>(GamepadButton::South)] = south;
    return reading;
}

ActionState poll_and_resolve(const GamepadReading& reading, float frame_seconds = 1.0F / 60.0F) {
    InputSystem input;
    input.begin_frame();
    input.on_gamepad(reading);
    return resolve_gamepad(input.state(), frame_seconds);
}

ButtonAction button(bool held, bool pressed, bool released) {
    return ButtonAction{.held = held, .pressed = pressed, .released = released};
}

ActionState with_jump(ButtonAction jump) {
    ActionState actions;
    actions.jump = jump;
    return actions;
}

} // namespace

TEST_CASE("Input actions read zero with nothing pressed", "[input][actions]") {
    const InputSystem input;
    const ActionState actions = resolve_keyboard_mouse(input.state());

    REQUIRE(actions.move.x == 0.0F);
    REQUIRE(actions.move.y == 0.0F);
    REQUIRE(actions.look.x == 0.0F);
    REQUIRE(actions.look.y == 0.0F);
    REQUIRE_FALSE(actions.jump.held);
    REQUIRE_FALSE(actions.jump.pressed);
    REQUIRE_FALSE(actions.jump.released);
}

TEST_CASE("Input action move follows WASD", "[input][actions]") {
    const ActionState forward = press_and_resolve({Key::W});
    REQUIRE(forward.move.x == 0.0F);
    REQUIRE(forward.move.y == 1.0F);

    const ActionState back = press_and_resolve({Key::S});
    REQUIRE(back.move.y == -1.0F);

    const ActionState left = press_and_resolve({Key::A});
    REQUIRE(left.move.x == -1.0F);
    REQUIRE(left.move.y == 0.0F);

    const ActionState right = press_and_resolve({Key::D});
    REQUIRE(right.move.x == 1.0F);

    // Opposite keys cancel on their axis.
    const ActionState cancelled = press_and_resolve({Key::W, Key::S, Key::D});
    REQUIRE(cancelled.move.x == 1.0F);
    REQUIRE(cancelled.move.y == 0.0F);

    // Keys bound to nothing do not move.
    const ActionState unbound = press_and_resolve({Key::Up, Key::Left, Key::G});
    REQUIRE(unbound.move.x == 0.0F);
    REQUIRE(unbound.move.y == 0.0F);
}

TEST_CASE("Input action move is not faster on a diagonal", "[input][actions]") {
    const ActionState diagonal = press_and_resolve({Key::W, Key::D});
    const float length = std::hypot(diagonal.move.x, diagonal.move.y);

    REQUIRE(length == Catch::Approx(1.0F));
    REQUIRE(diagonal.move.x == Catch::Approx(1.0F / std::sqrt(2.0F)));
    REQUIRE(diagonal.move.y == Catch::Approx(1.0F / std::sqrt(2.0F)));

    const ActionState back_left = press_and_resolve({Key::S, Key::A});
    REQUIRE(std::hypot(back_left.move.x, back_left.move.y) == Catch::Approx(1.0F));
    REQUIRE(back_left.move.x < 0.0F);
    REQUIRE(back_left.move.y < 0.0F);
}

TEST_CASE("Input action look follows relative mouse motion, not the cursor", "[input][actions]") {
    InputSystem input;
    input.begin_frame();
    input.on_mouse_move(100.0F, 100.0F);
    input.on_mouse_relative(6.0F, 4.0F); // right and toward the user (down)

    const ActionState moved = resolve_keyboard_mouse(input.state());
    REQUIRE(moved.look.x == 6.0F);
    REQUIRE(moved.look.y == -4.0F); // look +y is up

    // A large cursor jump with no raw motion does not look anywhere.
    input.begin_frame();
    input.on_mouse_move(900.0F, 10.0F);
    const ActionState jumped = resolve_keyboard_mouse(input.state());
    REQUIRE(jumped.look.x == 0.0F);
    REQUIRE(jumped.look.y == 0.0F);

    // Motion keeps flowing with the cursor stuck at a screen edge.
    input.begin_frame();
    input.on_mouse_move(0.0F, 0.0F);
    input.on_mouse_relative(-25.0F, 0.0F);
    input.on_mouse_move(0.0F, 0.0F);
    input.on_mouse_relative(-25.0F, 0.0F);
    const ActionState at_edge = resolve_keyboard_mouse(input.state());
    REQUIRE(at_edge.look.x == -50.0F);

    // Mouse buttons do not drive any action.
    input.begin_frame();
    input.on_mouse_button(MouseButton::Left, true);
    const ActionState clicked = resolve_keyboard_mouse(input.state());
    REQUIRE_FALSE(clicked.jump.held);
    REQUIRE(clicked.look.x == 0.0F);
}

TEST_CASE("Input action jump follows Space with pressed, held and released", "[input][actions]") {
    InputSystem input;

    input.begin_frame();
    input.on_key_event(Key::Space, true);
    const ActionState pressed = resolve_keyboard_mouse(input.state());
    REQUIRE(pressed.jump.pressed);
    REQUIRE(pressed.jump.held);
    REQUIRE_FALSE(pressed.jump.released);

    input.begin_frame();
    const ActionState held = resolve_keyboard_mouse(input.state());
    REQUIRE_FALSE(held.jump.pressed);
    REQUIRE(held.jump.held);
    REQUIRE_FALSE(held.jump.released);

    input.begin_frame();
    input.on_key_event(Key::Space, false);
    const ActionState released = resolve_keyboard_mouse(input.state());
    REQUIRE_FALSE(released.jump.pressed);
    REQUIRE_FALSE(released.jump.held);
    REQUIRE(released.jump.released);

    // A tap that starts and ends within one frame is still seen.
    input.begin_frame();
    input.on_key_event(Key::Space, true);
    input.on_key_event(Key::Space, false);
    const ActionState tapped = resolve_keyboard_mouse(input.state());
    REQUIRE(tapped.jump.pressed);
    REQUIRE(tapped.jump.released);
    REQUIRE_FALSE(tapped.jump.held);
}

TEST_CASE("Input action run is held on Shift or on the east button, and every tick reads it",
          "[input][actions][gamepad]") {
    InputSystem input;
    input.begin_frame();
    REQUIRE_FALSE(resolve_keyboard_mouse(input.state()).run);
    input.on_key_event(Key::Shift, true);
    REQUIRE(resolve_keyboard_mouse(input.state()).run);
    REQUIRE_FALSE(resolve_gamepad(input.state(), 0.01F).run);
    input.begin_frame();
    REQUIRE(resolve_keyboard_mouse(input.state()).run); // still held

    GamepadReading reading = pad(Sticks{.left_y = 1.0F});
    reading.buttons[static_cast<std::size_t>(GamepadButton::East)] = true;
    input.on_gamepad(reading);
    input.on_key_event(Key::Shift, false);
    const ActionState keyboard = resolve_keyboard_mouse(input.state());
    const ActionState gamepad = resolve_gamepad(input.state(), 0.01F);
    REQUIRE_FALSE(keyboard.run);
    REQUIRE(gamepad.run);
    REQUIRE_FALSE(gamepad.jump.held);
    REQUIRE(combine(keyboard, gamepad).run); // either device
    REQUIRE(combine(gamepad, keyboard).run);
    REQUIRE_FALSE(combine(keyboard, keyboard).run);

    TickActionBuffer buffer;
    buffer.add_frame(gamepad);
    REQUIRE(buffer.take_tick().run);
    REQUIRE(buffer.take_tick().run);
    buffer.add_frame(keyboard);
    REQUIRE_FALSE(buffer.take_tick().run);

    input.begin_frame();
    input.on_focus_lost();
    REQUIRE_FALSE(resolve_gamepad(input.state(), 0.01F).run);
}

TEST_CASE("Input actions hold nothing after focus loss", "[input][actions]") {
    InputSystem input;
    input.begin_frame();
    input.on_key_event(Key::W, true);
    input.on_key_event(Key::D, true);
    input.on_key_event(Key::Space, true);

    input.begin_frame();
    input.on_focus_lost();
    const ActionState lost = resolve_keyboard_mouse(input.state());
    REQUIRE(lost.move.x == 0.0F);
    REQUIRE(lost.move.y == 0.0F);
    REQUIRE_FALSE(lost.jump.held);
    REQUIRE(lost.jump.released);

    input.begin_frame();
    const ActionState refocused = resolve_keyboard_mouse(input.state());
    REQUIRE(refocused.move.x == 0.0F);
    REQUIRE(refocused.move.y == 0.0F);
    REQUIRE_FALSE(refocused.jump.held);
    REQUIRE_FALSE(refocused.jump.released);
}

TEST_CASE("Stick dead zone reads a resting stick as zero", "[input][actions][gamepad]") {
    // Rest noise inside the circle, in any direction, reads exactly zero.
    for (const Axis2 noise : {Axis2{.x = 0.1F, .y = -0.05F}, Axis2{.x = -0.16F, .y = 0.16F},
                              Axis2{.x = 0.0F, .y = 0.239F}, Axis2{}}) {
        const Axis2 out = apply_radial_dead_zone(noise, kStickDeadZone);
        REQUIRE(out.x == 0.0F);
        REQUIRE(out.y == 0.0F);
    }

    // Circular, not per axis: (0.2, 0.2) has length 0.283, past the zone.
    const Axis2 diagonal = apply_radial_dead_zone(Axis2{.x = 0.2F, .y = 0.2F}, kStickDeadZone);
    REQUIRE(diagonal.x > 0.0F);
    REQUIRE(diagonal.x == Catch::Approx(diagonal.y));

    // Rescaled from the zone's edge to full deflection, direction kept.
    const Axis2 full = apply_radial_dead_zone(Axis2{.x = 0.0F, .y = -1.0F}, kStickDeadZone);
    REQUIRE(full.x == 0.0F);
    REQUIRE(full.y == Catch::Approx(-1.0F));
    const float half_way = kStickDeadZone + ((1.0F - kStickDeadZone) / 2.0F);
    const Axis2 half = apply_radial_dead_zone(Axis2{.x = half_way, .y = 0.0F}, kStickDeadZone);
    REQUIRE(half.x == Catch::Approx(0.5F));

    // Invalid input or zone reads zero rather than propagating.
    for (const Axis2 invalid :
         {Axis2{.x = std::nanf(""), .y = 0.5F}, Axis2{.x = INFINITY, .y = 0.0F}}) {
        const Axis2 out = apply_radial_dead_zone(invalid, kStickDeadZone);
        REQUIRE(out.x == 0.0F);
        REQUIRE(out.y == 0.0F);
    }
    REQUIRE(apply_radial_dead_zone(Axis2{.x = 1.0F, .y = 0.0F}, 1.0F).x == 0.0F);

    // A square-gated corner past length 1 is clamped to 1.
    const Axis2 corner = apply_radial_dead_zone(Axis2{.x = 1.0F, .y = 1.0F}, kStickDeadZone);
    REQUIRE(std::hypot(corner.x, corner.y) == Catch::Approx(1.0F));
}

TEST_CASE("Gamepad drives move, look and jump through the default bindings",
          "[input][actions][gamepad]") {
    const ActionState resting = poll_and_resolve(pad(Sticks{.left_x = 0.1F, .right_y = -0.2F}));
    REQUIRE(resting.move.x == 0.0F);
    REQUIRE(resting.move.y == 0.0F);
    REQUIRE(resting.look.x == 0.0F);
    REQUIRE(resting.look.y == 0.0F);
    REQUIRE_FALSE(resting.jump.held);

    // Left stick pushed away from the player moves forward.
    const ActionState forward = poll_and_resolve(pad(Sticks{.left_y = 1.0F}));
    REQUIRE(forward.move.x == 0.0F);
    REQUIRE(forward.move.y == Catch::Approx(1.0F));

    // Right stick looks; full deflection for one second is the look rate.
    const ActionState looked =
        poll_and_resolve(pad(Sticks{.right_x = 1.0F, .right_y = -1.0F}), 0.1F);
    const float per_axis = (1.0F / std::sqrt(2.0F)) * kStickLookCountsPerSecond * 0.1F;
    REQUIRE(looked.look.x == Catch::Approx(per_axis));
    REQUIRE(looked.look.y == Catch::Approx(-per_axis)); // stick down looks down
    REQUIRE(looked.move.x == 0.0F);

    // Invalid frame durations look nowhere; a stall is capped at 0.25 s.
    const GamepadReading right = pad(Sticks{.right_x = 1.0F});
    REQUIRE(poll_and_resolve(right, -1.0F).look.x == 0.0F);
    REQUIRE(poll_and_resolve(right, std::nanf("")).look.x == 0.0F);
    REQUIRE(poll_and_resolve(right, 5.0F).look.x ==
            Catch::Approx(kStickLookCountsPerSecond * 0.25F));

    // The south face button jumps.
    InputSystem input;
    input.begin_frame();
    input.on_gamepad(pad(Sticks{}, true));
    const ActionState pressed = resolve_gamepad(input.state(), 1.0F / 60.0F);
    REQUIRE(pressed.jump.pressed);
    REQUIRE(pressed.jump.held);
    input.begin_frame();
    input.on_gamepad(pad(Sticks{}, false));
    const ActionState released = resolve_gamepad(input.state(), 1.0F / 60.0F);
    REQUIRE(released.jump.released);
    REQUIRE_FALSE(released.jump.held);

    // No gamepad, no action; keyboard bindings ignore the gamepad.
    const InputSystem idle;
    const ActionState none = resolve_gamepad(idle.state(), 1.0F / 60.0F);
    REQUIRE(none.move.y == 0.0F);
    REQUIRE(none.look.x == 0.0F);
    REQUIRE(resolve_keyboard_mouse(input.state()).move.y == 0.0F);
}

TEST_CASE("Keyboard and gamepad drive the same actions at once", "[input][actions][gamepad]") {
    InputSystem input;
    input.begin_frame();
    input.on_key_event(Key::W, true);
    input.on_mouse_relative(10.0F, 0.0F);
    input.on_gamepad(pad(Sticks{.left_x = 1.0F, .right_x = 1.0F}));
    const ActionState both =
        combine(resolve_keyboard_mouse(input.state()), resolve_gamepad(input.state(), 0.01F));

    // move: W plus a full right stick is a diagonal, not faster than 1.
    REQUIRE(std::hypot(both.move.x, both.move.y) == Catch::Approx(1.0F));
    REQUIRE(both.move.x == Catch::Approx(both.move.y));
    // look: mouse counts plus the stick's counts for the frame.
    REQUIRE(both.look.x == Catch::Approx(10.0F + (kStickLookCountsPerSecond * 0.01F)));

    // Combining with an idle device changes nothing.
    const ActionState keyboard = resolve_keyboard_mouse(input.state());
    const ActionState alone = combine(ActionState{}, keyboard);
    REQUIRE(alone.move.y == keyboard.move.y);
    REQUIRE(alone.look.x == keyboard.look.x);
}

TEST_CASE("Combined jump has one press and one release across devices",
          "[input][actions][gamepad]") {
    const ButtonAction idle = button(false, false, false);
    const ButtonAction pressed = button(true, true, false);
    const ButtonAction held = button(true, false, false);
    const ButtonAction released = button(false, false, true);
    const ButtonAction tapped = button(false, true, true);

    // Space held, then the pad button is pressed: no second press.
    const ActionState second_press = combine(with_jump(held), with_jump(pressed));
    REQUIRE(second_press.jump.held);
    REQUIRE_FALSE(second_press.jump.pressed);

    // Space let go while the pad still holds: still held, no release.
    const ActionState hand_over = combine(with_jump(released), with_jump(held));
    REQUIRE(hand_over.jump.held);
    REQUIRE_FALSE(hand_over.jump.released);

    // The last holder lets go: one release.
    const ActionState last = combine(with_jump(idle), with_jump(released));
    REQUIRE(last.jump.released);
    REQUIRE_FALSE(last.jump.held);
    const ActionState both_let_go = combine(with_jump(released), with_jump(released));
    REQUIRE(both_let_go.jump.released);
    REQUIRE_FALSE(both_let_go.jump.pressed);

    // Both pressed in the same frame: one press.
    const ActionState together = combine(with_jump(pressed), with_jump(pressed));
    REQUIRE(together.jump.pressed);
    REQUIRE(together.jump.held);

    // A tap while the other device holds: still held, no press, no release.
    const ActionState tap_on_hold = combine(with_jump(tapped), with_jump(held));
    REQUIRE(tap_on_hold.jump.held);
    REQUIRE_FALSE(tap_on_hold.jump.pressed);
    REQUIRE_FALSE(tap_on_hold.jump.released);

    // A tap on one device with the other idle is kept whole.
    const ActionState tap = combine(with_jump(tapped), with_jump(idle));
    REQUIRE(tap.jump.pressed);
    REQUIRE(tap.jump.released);
    REQUIRE_FALSE(tap.jump.held);
}

TEST_CASE("Stick look across frames reaches the ticks once", "[input][actions][gamepad]") {
    // Three 5 ms frames with a full right stick and no tick, then one tick:
    // the tick gets the whole 15 ms of look, the next tick none (spec R5).
    TickActionBuffer buffer;
    InputSystem input;
    for (int frame = 0; frame < 3; ++frame) {
        input.begin_frame();
        input.on_gamepad(pad(Sticks{.right_x = 1.0F}));
        buffer.add_frame(resolve_gamepad(input.state(), 0.005F));
    }
    REQUIRE(buffer.take_tick().look.x == Catch::Approx(kStickLookCountsPerSecond * 0.015F));
    REQUIRE(buffer.take_tick().look.x == 0.0F);
}
TEST_CASE("Gamepad actions read idle after focus loss", "[input][actions][gamepad]") {
    InputSystem input;
    input.begin_frame();
    input.on_gamepad(pad(Sticks{.left_y = 1.0F, .right_x = 1.0F}, true));

    input.begin_frame();
    input.on_focus_lost();
    const ActionState lost = resolve_gamepad(input.state(), 1.0F / 60.0F);
    REQUIRE(lost.move.y == 0.0F);
    REQUIRE(lost.look.x == 0.0F);
    REQUIRE_FALSE(lost.jump.held);
    REQUIRE(lost.jump.released);
}