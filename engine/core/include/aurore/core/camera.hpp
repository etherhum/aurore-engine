#pragma once

#include <aurore/core/math.hpp>

namespace aurore::core {

// Minimal camera producing a combined view-projection matrix (spec 0003
// R6, T009). RHI-free — no Vulkan/rendering types, only the hand-rolled
// math above. A full input-driven camera controller is explicitly out of
// scope for M3 (spec 0003 non-goals); callers may still drive
// position/target from input or a trivial time-based orbit themselves.
struct Camera {
    Vec3 position{0.0F, 0.0F, 3.0F};
    Vec3 target{0.0F, 0.0F, 0.0F};
    Vec3 up{0.0F, 1.0F, 0.0F};
    float fov_radians = 60.0F * 3.14159265358979323846F / 180.0F;
    float aspect = 16.0F / 9.0F;
    float near_plane = 0.1F;
    float far_plane = 100.0F;

    [[nodiscard]] Mat4 view_projection() const noexcept {
        return perspective(fov_radians, aspect, near_plane, far_plane) *
              look_at(position, target, up);
    }
};

} // namespace aurore::core
