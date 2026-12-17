// Spec 0030-input-actions T001a (R5, ADR-0027 section 5): the simulation tick clock reproduces
// the backend's fixed step, and every tick gets its own input-action snapshot under the R5
// rules. Recorded input sequences drive a real InputSystem with supplied frame deltas (the fake
// clock). Window-free and ImGui-free.

#include <aurore/input/actions.hpp>
#include <aurore/physics/physics_backend.hpp>
#include <aurore/platform/input.hpp>
#include <aurore/simulation/tick_clock.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>

using aurore::input::ActionState;
using aurore::input::resolve_keyboard_mouse;
using aurore::input::TickActionBuffer;
using aurore::physics::BodyDesc;
using aurore::physics::BoxShape;
using aurore::physics::MotionType;
using aurore::physics::PhysicsBackend;
using aurore::platform::InputSystem;
using aurore::platform::Key;
using aurore::simulation::TickClock;

namespace {

constexpr float kTick = 1.0F / 60.0F;

// Runs one frame and returns the snapshots of the ticks it ran.
std::vector<ActionState> run_frame(TickClock& clock, float delta, const ActionState& frame) {
    std::vector<ActionState> ticks;
    const int count =
        clock.advance(delta, frame, [&](const ActionState& actions) { ticks.push_back(actions); });
    REQUIRE(count == static_cast<int>(ticks.size()));
    return ticks;
}

int count_ticks(TickClock& clock, float delta) {
    return clock.advance(delta, ActionState{}, [](const ActionState&) {});
}

// One recorded frame: its delta and the input events seen during it.
struct Frame {
    float delta = 0.0F;
    bool space_down = false;
    bool space_up = false;
    float mouse_dx = 0.0F;
};

// Plays a recorded sequence through the real platform and action layers into a clock.
std::vector<ActionState> play(const std::vector<Frame>& frames) {
    InputSystem input;
    TickClock clock;
    std::vector<ActionState> ticks;
    for (const Frame& frame : frames) {
        input.begin_frame();
        if (frame.space_down) {
            input.on_key_event(Key::Space, true);
        }
        if (frame.space_up) {
            input.on_key_event(Key::Space, false);
        }
        if (frame.mouse_dx != 0.0F) {
            input.on_mouse_relative(frame.mouse_dx, 0.0F);
        }
        const auto frame_ticks =
            run_frame(clock, frame.delta, resolve_keyboard_mouse(input.state()));
        ticks.insert(ticks.end(), frame_ticks.begin(), frame_ticks.end());
    }
    return ticks;
}

int count_pressed(const std::vector<ActionState>& ticks) {
    int pressed = 0;
    for (const ActionState& tick : ticks) {
        pressed += tick.jump.pressed ? 1 : 0;
    }
    return pressed;
}

BodyDesc falling_box() {
    BodyDesc desc;
    desc.motion_type = MotionType::Dynamic;
    desc.position = {0.0F, 100.0F, 0.0F};
    desc.shape = BoxShape{};
    return desc;
}

} // namespace

TEST_CASE("TickClock counts the backend's fixed ticks, clamp and cap", "[simulation][tick_clock]") {
    TickClock clock;
    CHECK(count_ticks(clock, 0.0F) == 0);
    CHECK(count_ticks(clock, 0.25F) == 15);
    // Clamped to 0.25 s: still 15, no catch-up debt afterwards.
    CHECK(count_ticks(clock, 1.0F) == 15);
    CHECK(count_ticks(clock, 0.0F) == 0);
    // A remainder below one tick is kept until it completes one.
    CHECK(count_ticks(clock, 0.015625F) == 0);
    CHECK(count_ticks(clock, 0.0009765625F) == 0);
    CHECK(count_ticks(clock, 0.0009765625F) == 1);
    // A remainder plus a clamped frame still caps at 15 ticks.
    TickClock capped;
    CHECK(count_ticks(capped, 0.015625F) == 0);
    CHECK(count_ticks(capped, 1.0F) == 15);
    CHECK(capped.total_ticks() == 15);
    CHECK(clock.total_ticks() == 31);
}

TEST_CASE("A backend driven by the clock matches the same number of explicit ticks",
          "[simulation][tick_clock][physics]") {
    // The clock is the only fixed-step accumulator (0043:T001, ADR-0042): the frames it grants are
    // exactly its counted ticks, so a backend it drives matches one ticked that many times.
    auto clocked = PhysicsBackend::create();
    auto ticked = PhysicsBackend::create();
    const auto clocked_body = clocked->create_body(falling_box());
    const auto ticked_body = ticked->create_body(falling_box());
    TickClock clock;
    // Binary-exact and inexact deltas, zero, half ticks, near-tick frames and clamped frames.
    const std::array deltas{0.25F,     1.0F,       kTick / 2.0F,  0.0F,   kTick / 2.0F, 0.03125F,
                            0.015625F, 0.0078125F, 0.0009765625F, 0.016F, 0.017F,       0.5F,
                            0.0333F,   0.1F,       kTick,         kTick,  0.25F};
    std::uint64_t explicit_ticks = 0;
    for (const float delta : deltas) {
        static_cast<void>(clock.advance(delta, ActionState{},
                                        [&](const ActionState&) { clocked->step_one_tick(); }));
        for (; explicit_ticks < clock.total_ticks(); ++explicit_ticks) {
            ticked->step_one_tick();
        }
        const auto expected = ticked->get_transform(ticked_body);
        const auto actual = clocked->get_transform(clocked_body);
        CHECK(actual.position == expected.position);
        CHECK(actual.rotation == expected.rotation);
    }
    CHECK(clock.total_ticks() > 0);
}

TEST_CASE("TickClock rejects an invalid delta without changing anything",
          "[simulation][tick_clock]") {
    TickClock clock;
    CHECK(count_ticks(clock, kTick / 2.0F) == 0);
    const ActionState jump_press{.move = {}, .look = {}, .jump = {.held = true, .pressed = true}};
    for (const float invalid : {-0.001F, std::numeric_limits<float>::quiet_NaN(),
                                std::numeric_limits<float>::infinity()}) {
        bool called = false;
        CHECK_THROWS_AS(
            clock.advance(invalid, jump_press, [&](const ActionState&) { called = true; }),
            std::invalid_argument);
        CHECK_FALSE(called);
    }
    // The half tick is still there and the rejected frames' input never arrived.
    const auto ticks = run_frame(clock, kTick / 2.0F, ActionState{});
    REQUIRE(ticks.size() == 1);
    CHECK_FALSE(ticks[0].jump.pressed);
    CHECK(clock.total_ticks() == 1);
}

TEST_CASE("TickClock runs one explicit tick without touching the remainder",
          "[simulation][tick_clock]") {
    TickClock clock;
    CHECK(count_ticks(clock, kTick / 2.0F) == 0);
    int ran = 0;
    clock.run_one_tick(ActionState{}, [&](const ActionState&) { ++ran; });
    CHECK(ran == 1);
    CHECK(clock.total_ticks() == 1);
    CHECK(count_ticks(clock, kTick / 2.0F) == 1);
    CHECK(clock.total_ticks() == 2);
    clock.reset();
    CHECK(clock.total_ticks() == 0);
    CHECK(count_ticks(clock, kTick / 2.0F) == 0); // the remainder went with reset()
}

TEST_CASE("A press that starts and ends between two ticks reaches exactly one tick",
          "[simulation][tick_clock][input]") {
    const auto ticks = play({
        {.delta = kTick / 4.0F, .space_down = true},
        {.delta = kTick / 4.0F, .space_up = true},
        {.delta = kTick / 4.0F},
        {.delta = kTick / 2.0F},
        {.delta = 0.1F},
    });
    REQUIRE(ticks.size() >= 2);
    CHECK(ticks[0].jump.pressed);
    CHECK(ticks[0].jump.released);
    CHECK_FALSE(ticks[0].jump.held);
    CHECK(count_pressed(ticks) == 1);
    for (std::size_t i = 1; i < ticks.size(); ++i) {
        CHECK_FALSE(ticks[i].jump.released);
    }
}

TEST_CASE("A held button reads held on every tick and pressed on the first only",
          "[simulation][tick_clock][input]") {
    const auto ticks = play({
        {.delta = 0.05F, .space_down = true}, // 3 ticks in the press frame
        {.delta = 0.0F},                      // no tick
        {.delta = 0.1F},                      // 6 ticks
        {.delta = kTick, .space_up = true},
    });
    REQUIRE(ticks.size() == 10);
    CHECK(ticks[0].jump.pressed);
    CHECK(count_pressed(ticks) == 1);
    for (std::size_t i = 0; i < 9; ++i) {
        CHECK(ticks[i].jump.held);
        CHECK_FALSE(ticks[i].jump.released);
    }
    CHECK_FALSE(ticks[9].jump.held);
    CHECK(ticks[9].jump.released);
}

TEST_CASE("Relative mouse motion is neither lost nor counted twice across ticks",
          "[simulation][tick_clock][input]") {
    const std::vector<Frame> frames{
        {.delta = kTick / 4.0F, .mouse_dx = 3.0F}, // no tick: kept
        {.delta = kTick / 4.0F, .mouse_dx = 4.0F}, // no tick: kept
        {.delta = kTick / 2.0F, .mouse_dx = 5.0F}, // one tick: gets 12
        {.delta = 0.05F, .mouse_dx = 9.0F},        // three ticks: the first gets 9
        {.delta = 0.0F, .mouse_dx = -2.0F},        // no tick: kept
        {.delta = kTick, .mouse_dx = 1.0F},        // one tick: gets -1
    };
    const auto ticks = play(frames);
    REQUIRE(ticks.size() == 5);
    CHECK(ticks[0].look.x == 12.0F);
    CHECK(ticks[1].look.x == 9.0F);
    CHECK(ticks[2].look.x == 0.0F);
    CHECK(ticks[3].look.x == 0.0F);
    CHECK(ticks[4].look.x == -1.0F);
    float frame_total = 0.0F;
    for (const Frame& frame : frames) {
        frame_total += frame.mouse_dx;
    }
    float tick_total = 0.0F;
    for (const ActionState& tick : ticks) {
        tick_total += tick.look.x;
    }
    CHECK(tick_total == frame_total);
}

TEST_CASE("A frame that runs no tick keeps its movement and edges for the next tick",
          "[simulation][tick_clock][input]") {
    TickClock clock;
    const ActionState forward_jump{
        .move = {.x = 0.0F, .y = 1.0F}, .look = {}, .jump = {.held = true, .pressed = true}};
    CHECK(run_frame(clock, 0.0F, forward_jump).empty());
    const ActionState still_held{
        .move = {.x = 0.0F, .y = 1.0F}, .look = {}, .jump = {.held = true}};
    const auto ticks = run_frame(clock, kTick, still_held);
    REQUIRE(ticks.size() == 1);
    CHECK(ticks[0].move.y == 1.0F);
    CHECK(ticks[0].jump.pressed);
    CHECK(ticks[0].jump.held);
}

TEST_CASE("The same recorded input sequence gives the same tick snapshots",
          "[simulation][tick_clock][input]") {
    const std::vector<Frame> frames{
        {.delta = 0.007F, .space_down = true, .mouse_dx = 1.5F},
        {.delta = 0.031F, .mouse_dx = -0.25F},
        {.delta = 0.0F, .space_up = true},
        {.delta = 0.3F, .mouse_dx = 7.0F},
        {.delta = 0.012F, .space_down = true, .space_up = true},
        {.delta = 0.021F},
    };
    const auto first = play(frames);
    const auto second = play(frames);
    REQUIRE(first.size() == second.size());
    for (std::size_t i = 0; i < first.size(); ++i) {
        CHECK(first[i].look.x == second[i].look.x);
        CHECK(first[i].move.y == second[i].move.y);
        CHECK(first[i].jump.pressed == second[i].jump.pressed);
        CHECK(first[i].jump.held == second[i].jump.held);
        CHECK(first[i].jump.released == second[i].jump.released);
    }
    CHECK(count_pressed(first) == 2);
}

TEST_CASE("TickActionBuffer clear forgets pending edges and motion", "[input][tick_clock]") {
    TickActionBuffer buffer;
    buffer.add_frame(ActionState{
        .move = {.x = 1.0F, .y = 0.0F}, .look = {.x = 4.0F, .y = 2.0F}, .jump = {.pressed = true}});
    buffer.clear();
    const ActionState snapshot = buffer.take_tick();
    CHECK(snapshot.move.x == 0.0F);
    CHECK(snapshot.look.x == 0.0F);
    CHECK(snapshot.look.y == 0.0F);
    CHECK_FALSE(snapshot.jump.pressed);
}
