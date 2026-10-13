#pragma once

#include <cstdint>

namespace aurore::physics {

// Opaque identifier, valid only in its creating backend until destruction.
// Zero is invalid; backend IDs and sequence details remain private.
struct BodyHandle {
    std::uint64_t value = 0;
};

} // namespace aurore::physics
