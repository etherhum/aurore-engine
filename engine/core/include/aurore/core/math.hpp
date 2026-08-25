#pragma once

#include <cmath>

namespace aurore::core {

// Minimal hand-rolled 3D vector/matrix math sufficient for a single
// static/orbiting camera (spec 0003 R6, T009). Deliberately NOT a
// general-purpose math library: a proper one (e.g. glm) is a new
// dependency requiring human approval per Constitution Section 7 and was
// out of scope for this feature — see spec 0003's as-built notes. This
// should be replaced by (or built on top of) a real math library as a
// fast-follow decision once M4+ needs (animation, physics, more complex
// camera/transform math) outgrow this minimum.
struct Vec3 {
    float x = 0.0F;
    float y = 0.0F;
    float z = 0.0F;

    [[nodiscard]] friend constexpr Vec3 operator+(const Vec3& a, const Vec3& b) noexcept {
        return {a.x + b.x, a.y + b.y, a.z + b.z};
    }
    [[nodiscard]] friend constexpr Vec3 operator-(const Vec3& a, const Vec3& b) noexcept {
        return {a.x - b.x, a.y - b.y, a.z - b.z};
    }
    [[nodiscard]] friend constexpr Vec3 operator*(const Vec3& v, float s) noexcept {
        return {v.x * s, v.y * s, v.z * s};
    }
};

[[nodiscard]] constexpr float dot(const Vec3& a, const Vec3& b) noexcept {
    return (a.x * b.x) + (a.y * b.y) + (a.z * b.z);
}

[[nodiscard]] constexpr Vec3 cross(const Vec3& a, const Vec3& b) noexcept {
    return {
        (a.y * b.z) - (a.z * b.y),
        (a.z * b.x) - (a.x * b.z),
        (a.x * b.y) - (a.y * b.x),
    };
}

[[nodiscard]] inline Vec3 normalize(const Vec3& v) noexcept {
    const float len = std::sqrt(dot(v, v));
    if (len <= 0.0F) {
        return v;
    }
    return v * (1.0F / len);
}

// Column-major 4x4 float matrix (m[col * 4 + row]) — matches GLSL's
// default mat4 layout, so this can be memcpy'd directly into a push
// constant/uniform buffer.
struct Mat4 {
    float m[16] = {
        1.0F, 0.0F, 0.0F, 0.0F, //
        0.0F, 1.0F, 0.0F, 0.0F, //
        0.0F, 0.0F, 1.0F, 0.0F, //
        0.0F, 0.0F, 0.0F, 1.0F, //
    };

    [[nodiscard]] static constexpr Mat4 identity() noexcept { return Mat4{}; }

    [[nodiscard]] friend constexpr Mat4 operator*(const Mat4& a, const Mat4& b) noexcept {
        Mat4 result{};
        for (int col = 0; col < 4; ++col) {
            for (int row = 0; row < 4; ++row) {
                float sum = 0.0F;
                for (int k = 0; k < 4; ++k) {
                    sum += a.m[(k * 4) + row] * b.m[(col * 4) + k];
                }
                result.m[(col * 4) + row] = sum;
            }
        }
        return result;
    }
};

// Right-handed view matrix looking from `eye` toward `target`.
[[nodiscard]] inline Mat4 look_at(const Vec3& eye, const Vec3& target, const Vec3& up) noexcept {
    const Vec3 f = normalize(target - eye);
    const Vec3 s = normalize(cross(f, up));
    const Vec3 u = cross(s, f);

    Mat4 result{};
    result.m[(0 * 4) + 0] = s.x;
    result.m[(1 * 4) + 0] = s.y;
    result.m[(2 * 4) + 0] = s.z;
    result.m[(0 * 4) + 1] = u.x;
    result.m[(1 * 4) + 1] = u.y;
    result.m[(2 * 4) + 1] = u.z;
    result.m[(0 * 4) + 2] = -f.x;
    result.m[(1 * 4) + 2] = -f.y;
    result.m[(2 * 4) + 2] = -f.z;
    result.m[(3 * 4) + 0] = -dot(s, eye);
    result.m[(3 * 4) + 1] = -dot(u, eye);
    result.m[(3 * 4) + 2] = dot(f, eye);
    result.m[(0 * 4) + 3] = 0.0F;
    result.m[(1 * 4) + 3] = 0.0F;
    result.m[(2 * 4) + 3] = 0.0F;
    result.m[(3 * 4) + 3] = 1.0F;
    return result;
}

// Right-handed perspective projection targeting Vulkan clip space
// (depth range 0..1, Y flipped relative to OpenGL — see the negated
// m[1*4+1] below, the standard Vulkan-projection fixup).
[[nodiscard]] inline Mat4 perspective(float fov_radians, float aspect, float near_plane,
                                      float far_plane) noexcept {
    const float tan_half_fov = std::tan(fov_radians * 0.5F);

    Mat4 result{};
    for (float& v : result.m) {
        v = 0.0F;
    }
    result.m[(0 * 4) + 0] = 1.0F / (aspect * tan_half_fov);
    result.m[(1 * 4) + 1] = -(1.0F / tan_half_fov);
    result.m[(2 * 4) + 2] = far_plane / (near_plane - far_plane);
    result.m[(2 * 4) + 3] = -1.0F;
    result.m[(3 * 4) + 2] = -(far_plane * near_plane) / (far_plane - near_plane);
    return result;
}

} // namespace aurore::core
