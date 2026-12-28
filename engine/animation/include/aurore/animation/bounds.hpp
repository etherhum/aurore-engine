#pragma once

// engine/animation - the box around a mesh that its joints move (ADR-0057 Decision 5).

#include <aurore/core/math.hpp>

#include <limits>
#include <span>

namespace aurore::animation {

struct Skeleton;

// Along the axes of the model's space. It holds nothing until a point is added.
struct Box {
    core::Vec3 min{std::numeric_limits<float>::infinity()};
    core::Vec3 max{-std::numeric_limits<float>::infinity()};

    [[nodiscard]] bool empty() const noexcept {
        return !(min.x <= max.x && min.y <= max.y && min.z <= max.z);
    }
    void add(const core::Vec3& point) noexcept {
        min = glm::min(min, point);
        max = glm::max(max, point);
    }
};

// A box around every vertex of the model in the pose of `skin_matrices` (sampling.hpp): a moved
// vertex lies between the places where its joints alone would put it. Empty when no joint moves a
// vertex or a matrix is not finite.
[[nodiscard]] Box moved_bounds(const Skeleton& skeleton, std::span<const core::Mat4> skin_matrices);

} // namespace aurore::animation
