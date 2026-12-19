#pragma once

#include <stdexcept>

namespace aurore::rhi {

// The GPU device was lost (a driver reset or crash, a removed adapter): ADR-0043 Decision 7. Any
// Device call that reaches the GPU may throw it. The device cannot be used again: release it and
// create a new one, or exit.
class DeviceLostError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

} // namespace aurore::rhi
