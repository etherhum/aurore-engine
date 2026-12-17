#pragma once

#include <aurore/input/actions.hpp>
#include <aurore/physics/physics_backend.hpp>
#include <aurore/simulation/physics_sync.hpp>
#include <aurore/simulation/tick_clock.hpp>

namespace aurore::test {

// One frame clock in front of one backend: simulation::TickClock grants the due fixed ticks of a
// frame delta and each runs PhysicsBackend::step_one_tick() (ADR-0027 section 5). It is the one
// fixed-step accumulator since 0043:T001 removed PhysicsBackend::step(float) (ADR-0042), and it
// keeps that call's arithmetic: 1/60 s ticks, the remainder kept, frames clamped to 0.25 s, at
// most 15 ticks a frame, and a negative or nonfinite delta rejected without change.
class BackendFrames {
public:
    explicit BackendFrames(physics::PhysicsBackend& backend) noexcept : backend_(&backend) {}

    // Returns the number of ticks run.
    int step(float frame_delta_seconds) {
        return clock_.advance(frame_delta_seconds, input::ActionState{},
                              [this](const input::ActionState&) { backend_->step_one_tick(); });
    }

private:
    physics::PhysicsBackend* backend_;
    simulation::TickClock clock_;
};

// The same for a PhysicsSync, as the editor's Play session runs it (PlaySession::advance): one
// PhysicsSync::tick() per due tick, and reconcile() when the frame runs none, so static edits
// still apply at once (ADR-0013).
class SyncFrames {
public:
    explicit SyncFrames(simulation::PhysicsSync& sync) noexcept : sync_(&sync) {}

    // Returns the number of ticks run.
    int step(float frame_delta_seconds) {
        const int ticks = clock_.advance(frame_delta_seconds, input::ActionState{},
                                         [this](const input::ActionState&) { sync_->tick(); });
        if (ticks == 0) {
            sync_->reconcile();
        }
        return ticks;
    }

private:
    simulation::PhysicsSync* sync_;
    simulation::TickClock clock_;
};

} // namespace aurore::test
