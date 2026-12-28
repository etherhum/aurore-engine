#pragma once

#include <aurore/platform/input.hpp>

namespace aurore::input {

// A two-axis action value.
struct Axis2 {
    float x = 0.0F;
    float y = 0.0F;
};

// A button action: held while any bound input is down; pressed/released on
// the snapshot where it started/stopped (both can be true when a press
// starts and ends within one snapshot).
struct ButtonAction {
    bool held = false;
    bool pressed = false;
    bool released = false;
};

// The named actions (spec 0030-input-actions R1, ADR-0027 section 1). Code
// that drives a character reads these, never raw keys. No ECS, physics,
// editor or ImGui concept belongs in this module.
struct ActionState {
    // Planar movement: +x right, +y forward. Its length never exceeds 1,
    // so a diagonal is not faster than a straight move.
    Axis2 move;
    // Look delta since the previous snapshot: +x right, +y up. From the
    // mouse it is the relative motion in mouse device counts (Raw Input),
    // independent of the cursor position; from the right stick it is the
    // same unit (kStickLookCountsPerSecond); turning it into an angle
    // (sensitivity) belongs to the camera.
    Axis2 look;
    ButtonAction jump;
    // Held to run (ADR-0057 Decision 6). A state like `move`: nothing needs its edges.
    bool run = false;
};

// Resolves the fixed default keyboard and mouse bindings (ADR-0027 section
// 4) from one platform snapshot: `move` from W/A/S/D (opposite keys
// cancel, diagonals normalized to length 1), `look` from the relative
// mouse motion, `jump` from Space, `run` from either Shift. Pure: same snapshot, same actions.
[[nodiscard]] ActionState resolve_keyboard_mouse(const platform::InputState& state) noexcept;

// The stick dead zone (spec R3, ADR-0027 section 2): a stick deflected less
// than this fraction of its range reads exactly zero. 0.24 is XInput's
// documented left-stick value (7849 / 32767), used for both sticks.
inline constexpr float kStickDeadZone = 0.24F;

// How fast a fully deflected right stick looks, in mouse device counts per
// second, so `look` keeps one unit (a delta since the previous snapshot) for
// both devices; the camera's sensitivity then applies to both alike.
inline constexpr float kStickLookCountsPerSecond = 1000.0F;

// Circular (radial) dead zone: inside `dead_zone` the stick reads zero;
// outside, the length is rescaled from [dead_zone, 1] to [0, 1] with the
// direction kept, and anything past 1 (square-gated pads) is clamped to 1.
[[nodiscard]] Axis2 apply_radial_dead_zone(Axis2 stick, float dead_zone) noexcept;

// Resolves the fixed default gamepad bindings (ADR-0027 section 4) from one
// platform snapshot: `move` from the left stick, `look` from the right stick
// (both through kStickDeadZone; look integrated over `frame_seconds` at
// kStickLookCountsPerSecond, a non-finite or negative duration counting as
// 0 and a longer one as 0.25 s like the tick clock), `jump` from the south
// face button, `run` from the east one. A disconnected gamepad resolves to no action.
[[nodiscard]] ActionState resolve_gamepad(const platform::InputState& state,
                                          float frame_seconds) noexcept;

// Combines the actions of two devices for one frame (both devices drive the
// same actions at once, ADR-0027 section 4): `move` is the sum clamped to
// length 1, `look` the sum. `jump` is held while either device holds it; it
// reads pressed when it starts from neither device holding it and released
// when the last holder lets go. A device with no jump activity leaves the
// other's jump unchanged. `run` is held while either device holds it.
[[nodiscard]] ActionState combine(const ActionState& first, const ActionState& second) noexcept;

// Turns per-frame actions into per-tick snapshots (spec R5, ADR-0027 section 5). Frames and
// fixed ticks do not line up: a frame may run zero, one or several ticks. The owner adds every
// frame's actions, then takes one snapshot for each tick the frame runs:
// - `move`, `run` and `jump.held` are states: every tick reads the latest frame's value;
// - `jump.pressed`/`released` are edges: each reaches exactly one tick, the first taken after
//   the frame that saw it, even when a press starts and ends between two ticks;
// - `look` is a delta: the motion added since the previous tick goes to the next tick only, so
//   it is neither lost nor counted twice;
// - a frame that runs no tick keeps everything for the next one.
// Time-free: the tick clock decides how many snapshots a frame takes.
class TickActionBuffer {
public:
    void add_frame(const ActionState& frame) noexcept;
    [[nodiscard]] ActionState take_tick() noexcept;
    // Forgets everything (Play starts or stops).
    void clear() noexcept;

private:
    ActionState latest_;
    Axis2 pending_look_;
    bool pending_pressed_ = false;
    bool pending_released_ = false;
};

} // namespace aurore::input
