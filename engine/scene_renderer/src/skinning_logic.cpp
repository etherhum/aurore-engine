#include <aurore/scene_renderer/skinning_logic.hpp>

#include <array>
#include <cstddef>

namespace aurore::scene_renderer {

bool is_movable(const SkinnedMesh& mesh) noexcept {
    return mesh.position_buffer.valid() && mesh.attribute_buffer.valid() &&
           mesh.weight_buffer.valid() && mesh.vertex_count > 0 &&
           mesh.vertex_count <= kMaxSkinnedVertices && !mesh.joints.empty();
}

SkinningJoint make_skinning_joint(const core::Mat4& matrix) noexcept {
    SkinningJoint joint{};
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 4; ++column) {
            joint.rows[row][column] = matrix[column][row];
        }
    }
    return joint;
}

MovedVertex move_vertex(std::span<const SkinningJoint> joints, const SkinningWeights& skin,
                        const core::Vec3& position, const core::Vec3& normal,
                        const core::Vec3& tangent) {
    std::array<glm::vec4, 3> rows{glm::vec4(0.0F), glm::vec4(0.0F), glm::vec4(0.0F)};
    for (std::uint32_t i = 0; i < 4; ++i) {
        const SkinningJoint& joint = joints[(skin.joints >> (8U * i)) & 0xFFU];
        for (std::size_t row = 0; row < 3; ++row) {
            const auto& values = joint.rows[row];
            rows[row] += skin.weights[i] * glm::vec4(values[0], values[1], values[2], values[3]);
        }
    }
    const core::Vec3 x(rows[0]);
    const core::Vec3 y(rows[1]);
    const core::Vec3 z(rows[2]);
    const auto unit_or = [](const core::Vec3& direction, const core::Vec3& fallback) {
        const float size = glm::length(direction);
        return size > 1e-20F ? direction / size : fallback;
    };
    const auto transform = [](const core::Vec3& a, const core::Vec3& b, const core::Vec3& c,
                              const core::Vec3& v) {
        return core::Vec3{glm::dot(a, v), glm::dot(b, v), glm::dot(c, v)};
    };
    return {.position = transform(x, y, z, position) + core::Vec3{rows[0].w, rows[1].w, rows[2].w},
            .normal = unit_or(
                transform(glm::cross(y, z), glm::cross(z, x), glm::cross(x, y), normal), normal),
            .tangent = unit_or(transform(x, y, z, tangent), tangent)};
}

} // namespace aurore::scene_renderer
