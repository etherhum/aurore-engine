#pragma once

#include <aurore/input/actions.hpp>
#include <aurore/physics/physics_backend.hpp>

#include <cstdint>
#include <utility>

namespace aurore::simulation {

// The one simulation clock (ADR-0027 section 5, amending ADR-0013): it owns the fixed step that
// PhysicsBackend::step applies internally, with the same arithmetic, so a caller that runs one
// backend tick (PhysicsBackend::step_one_tick, PhysicsSync::tick) per clock tick simulates
// exactly what step(frame_delta) would:
// - ticks of physics::kFixedTickSeconds (1/60 s); the fractional remainder is kept;
// - a frame delta above kMaxFrameSeconds (0.25 s) is clamped and the excess discarded;
// - at most kMaxTicksPerFrame (15) ticks per frame, with no catch-up debt.
// Each tick also gets one input-action snapshot (input::TickActionBuffer's rules, spec R5).
// Single-threaded; no physics, ECS or editor dependency beyond the tick length.
class TickClock {
public:
    static constexpr double kMaxFrameSeconds = 0.25;
    static constexpr int kMaxTicksPerFrame = 15;

    // One frame: adds `frame_actions`, then calls `on_tick(const input::ActionState&)` once per
    // due tick, in order, each with its own snapshot. Returns the number of ticks run (0 to 15).
    // A negative or nonfinite delta throws std::invalid_argument and changes nothing. If
    // `on_tick` throws, the exception propagates, that frame's later ticks do not run and their
    // time is discarded (the owner stops the simulation; Play resets the clock at its next start).
    // The tick that threw is not counted.
    template <typename OnTick>
    int advance(double frame_delta_seconds, const input::ActionState& frame_actions,
                OnTick&& on_tick) {
        const int due = consume_due_ticks(frame_delta_seconds);
        actions_.add_frame(frame_actions);
        for (int tick = 0; tick < due; ++tick) {
            on_tick(actions_.take_tick());
            ++total_ticks_;
        }
        return due;
    }

    // Exactly one tick now, whatever time has accumulated (the editor's Step while paused). The
    // accumulated remainder is unchanged.
    template <typename OnTick>
    void run_one_tick(const input::ActionState& frame_actions, OnTick&& on_tick) {
        actions_.add_frame(frame_actions);
        std::forward<OnTick>(on_tick)(actions_.take_tick());
        ++total_ticks_;
    }

    // Ticks run since construction or reset().
    [[nodiscard]] std::uint64_t total_ticks() const noexcept {
        return total_ticks_;
    }

    // How far the accumulated time is into the next tick, as a fraction of a tick in [0, 1]: the
    // blend weight of the display poses between the last two tick states (ADR-0030 section 5).
    // A frame clamped at kMaxTicksPerFrame can leave more than a tick accumulated; that gives 1.
    [[nodiscard]] float remainder_fraction() const noexcept;

    // Back to no time, no ticks and no pending input.
    void reset() noexcept;

private:
    // Validates and clamps the delta, adds it, and removes the due ticks' time.
    [[nodiscard]] int consume_due_ticks(double frame_delta_seconds);

    double accumulated_seconds_ = 0.0;
    std::uint64_t total_ticks_ = 0;
    input::TickActionBuffer actions_;
};

} // namespace aurore::simulation
