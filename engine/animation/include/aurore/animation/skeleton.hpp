#pragma once

// engine/animation - the joints of a skinned model (ADR-0057). It knows no entity, file or GPU.

#include <aurore/animation/bounds.hpp>
#include <aurore/core/math.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace aurore::animation {

// A vertex names its joints with one byte each.
inline constexpr std::size_t kMaxJoints = 256;

// The place of a joint relative to its parent: scale, then rotation, then translation.
struct JointTransform {
    core::Vec3 translation{0.0F, 0.0F, 0.0F};
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F}; // identity (w, x, y, z)
    core::Vec3 scale{1.0F, 1.0F, 1.0F};

    [[nodiscard]] core::Mat4 matrix() const;
};

struct Joint {
    std::string name;
    std::int32_t parent = -1; // smaller than the joint's own index, or -1 for a root
    JointTransform rest;
    // From the model's space to the joint's, for the pose in which the mesh is stored: the matrix
    // of the moved joint times this one moves a vertex. Identity for a joint without vertices.
    core::Mat4 inverse_bind{1.0F};
    Box vertices{}; // around the stored vertices that it moves, in the model's space
};

// The nodes of the file above the skeleton are joints too, so that a scale up there still counts.
struct Skeleton {
    std::vector<Joint> joints;
};

// The matrix of each joint in the model's space. `pose` has one transform for each joint.
[[nodiscard]] std::vector<core::Mat4> joint_matrices(const Skeleton& skeleton,
                                                     std::span<const JointTransform> pose);

// The same for the pose at rest.
[[nodiscard]] std::vector<core::Mat4> rest_matrices(const Skeleton& skeleton);

} // namespace aurore::animation
