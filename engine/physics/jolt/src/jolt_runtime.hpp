#pragma once

namespace aurore::physics {

// Each lease keeps process-global registration alive until its resources are gone.
// Acquiring/releasing leases is serialized; each backend owns its own Jolt world.
class JoltRuntime final {
public:
    JoltRuntime();
    ~JoltRuntime();

    JoltRuntime(const JoltRuntime&) = delete;
    JoltRuntime& operator=(const JoltRuntime&) = delete;
    JoltRuntime(JoltRuntime&&) = delete;
    JoltRuntime& operator=(JoltRuntime&&) = delete;
};

} // namespace aurore::physics
