#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace aurore::physics {

// The most bodies one backend accepts (ADR-0045 Decision 3). The editor refuses Play above it.
inline constexpr std::size_t kMaxBodies = 65536;

// The fixed capacities of one backend, allocated when it is created (ADR-0045 Decision 3). The
// defaults suit up to 1024 bodies that all touch at once.
struct PhysicsSettings {
    // In [1, kMaxBodies]. Creating a body beyond it throws std::runtime_error.
    std::uint32_t max_bodies = 1024;
    // Both positive. A tick that needs more fails with std::runtime_error.
    std::uint32_t max_body_pairs = 65536;
    std::uint32_t max_contact_constraints = 10240;
    // The solver's preallocated workspace (positive); a tick that needs more uses the heap.
    std::uint32_t temp_allocator_bytes = 10U * 1024U * 1024U;
};

// Settings for a scene that starts with `bodies` bodies, `moving_bodies` of them kinematic or
// dynamic, with headroom of half as many again (at least 1024 bodies) for bodies added while
// simulating. Pairs and contacts follow the moving bodies, because two static bodies never touch;
// they stop growing at 16384 moving bodies, which bounds the memory to a few hundred MB.
[[nodiscard]] constexpr PhysicsSettings settings_for_scene(std::size_t bodies,
                                                           std::size_t moving_bodies) noexcept {
    constexpr std::size_t min_bodies = 1024;
    constexpr std::size_t max_contact_bodies = 16384;
    // Jolt's sample ratios (ADR-0013, 0029:T004).
    constexpr std::uint32_t pairs_per_body = 64;
    constexpr std::uint32_t contacts_per_body = 10;
    constexpr std::uint32_t workspace_per_body = 10U * 1024U;

    const std::size_t known = std::min(bodies, kMaxBodies);
    const std::size_t moving = std::min(moving_bodies, known);
    const auto contact_bodies = static_cast<std::uint32_t>(
        std::clamp(moving + (moving / 2), min_bodies, max_contact_bodies));
    return PhysicsSettings{
        .max_bodies = static_cast<std::uint32_t>(
            std::min(known + std::max(min_bodies, known / 2), kMaxBodies)),
        .max_body_pairs = contact_bodies * pairs_per_body,
        .max_contact_constraints = contact_bodies * contacts_per_body,
        .temp_allocator_bytes = contact_bodies * workspace_per_body,
    };
}

} // namespace aurore::physics
