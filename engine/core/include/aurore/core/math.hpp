#pragma once

// Thin glm-based math wrapper. glm was adopted (2026-08-26, human
// approval per Constitution Section 7) to replace M3's minimal
// hand-rolled math type — see PROJECT_STATUS.md and spec 0003's
// "as built" notes for the history of that decision. This header exists
// so the rest of the engine depends on `aurore::core::{Vec3,Mat4}` and a
// small set of helpers rather than including glm headers directly
// everywhere, keeping the door open to swap the underlying math library
// again later without touching call sites.
//
// Vulkan clip-space convention: GLM_FORCE_DEPTH_ZERO_TO_ONE is set
// PUBLICly by engine/core's CMakeLists.txt (propagates to every
// consumer) so glm::perspective() produces a 0..1 depth range matching
// Vulkan (not OpenGL's -1..1). glm's projection Y axis still needs the
// standard Vulkan flip, applied in perspective() below.

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace aurore::core {

using Vec3 = glm::vec3;

// Column-major 4x4 float matrix — matches GLSL's default mat4 layout,
// so `glm::value_ptr(mat)` can be memcpy'd directly into a push
// constant/uniform buffer.
using Mat4 = glm::mat4;

[[nodiscard]] inline float dot(const Vec3& a, const Vec3& b) noexcept {
    return glm::dot(a, b);
}

[[nodiscard]] inline Vec3 cross(const Vec3& a, const Vec3& b) noexcept {
    return glm::cross(a, b);
}

[[nodiscard]] inline Vec3 normalize(const Vec3& v) noexcept {
    return glm::normalize(v);
}

// Right-handed view matrix looking from `eye` toward `target`.
[[nodiscard]] inline Mat4 look_at(const Vec3& eye, const Vec3& target, const Vec3& up) noexcept {
    return glm::lookAt(eye, target, up);
}

// Right-handed perspective projection targeting Vulkan clip space
// (depth range 0..1 via GLM_FORCE_DEPTH_ZERO_TO_ONE, Y flipped relative
// to glm/OpenGL's convention — the standard Vulkan-projection fixup).
[[nodiscard]] inline Mat4 perspective(float fov_radians, float aspect, float near_plane,
                                      float far_plane) noexcept {
    Mat4 result = glm::perspective(fov_radians, aspect, near_plane, far_plane);
    result[1][1] *= -1.0F;
    return result;
}

} // namespace aurore::core
