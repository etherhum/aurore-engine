#include "aurore/animation/bounds.hpp"

#include <algorithm>
#include <cstddef>

#include "aurore/animation/skeleton.hpp"

namespace aurore::animation {

Box moved_bounds(const Skeleton& skeleton, std::span<const core::Mat4> skin_matrices) {
    Box bounds;
    const std::size_t count = std::min(skeleton.joints.size(), skin_matrices.size());
    for (std::size_t i = 0; i < count; ++i) {
        const Box& box = skeleton.joints[i].vertices;
        if (box.empty()) {
            continue;
        }
        const core::Mat4& matrix = skin_matrices[i];
        const core::Vec3 center{matrix * glm::vec4((box.min + box.max) * 0.5F, 1.0F)};
        const core::Vec3 half = (box.max - box.min) * 0.5F;
        const core::Vec3 reach = (glm::abs(core::Vec3(matrix[0])) * half.x) +
                                 (glm::abs(core::Vec3(matrix[1])) * half.y) +
                                 (glm::abs(core::Vec3(matrix[2])) * half.z);
        if (!core::is_finite(center) || !core::is_finite(reach)) {
            return {};
        }
        bounds.add(center - reach);
        bounds.add(center + reach);
    }
    return bounds;
}

} // namespace aurore::animation
