#pragma once

#include <cstdint>

namespace aurore::ecs {

// Persistent identity (ADR-0040). Zero means absent. Registry owns the component
// and its reverse index, while Entity remains the transient, generation-checked handle.
struct EntityGuid {
    std::uint64_t value = 0;

    friend constexpr bool operator==(const EntityGuid&, const EntityGuid&) noexcept = default;
};

// Entity handle: a packed index + generation counter (M10, spec 0010 R1).
// Mirrors this project's existing handle-type conventions (e.g.
// aurore::rhi::Handle<Tag>/ImageHandle) - a strongly-typed, small,
// trivially-copyable value, not a raw integer or a bare index.
//
// `index` identifies a slot in Registry's entity table; `generation` is
// bumped each time that slot's index is recycled after destruction, so a
// stale Entity captured before destruction can be detected as invalid
// (Registry::valid()) even after its index has been reused by a new
// entity - see plan.md's "Data layout" and the T005 Registry tests for
// the stale-handle-detection property this exists to support.
//
// Known, accepted limitation (plan.md "Risks"): a std::uint32_t
// generation counter can in principle wrap around under extreme,
// long-lived per-index recycling churn, at which point stale-handle
// detection for that specific index becomes unreliable. Not mitigated in
// this milestone - documented, not silently ignored.
struct Entity {
    std::uint32_t index = 0;
    std::uint32_t generation = 0;

    friend constexpr bool operator==(const Entity&, const Entity&) noexcept = default;
};

// Sentinel representing "no entity". Distinct from any entity ever
// produced by Registry::create() (which starts index recycling from 0
// with generation 0, but never assigns index == 0xFFFFFFFFu).
inline constexpr Entity kNullEntity{0xFFFFFFFFu, 0};

} // namespace aurore::ecs
