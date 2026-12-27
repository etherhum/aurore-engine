#include "aurore/animation/skeleton.hpp"

#include <algorithm>
#include <iterator>
#include <stdexcept>

namespace aurore::animation {

core::Mat4 JointTransform::matrix() const {
    return glm::translate(core::Mat4{1.0F}, translation) * glm::mat4_cast(rotation) *
           glm::scale(core::Mat4{1.0F}, scale);
}

std::vector<core::Mat4> joint_matrices(const Skeleton& skeleton,
                                       std::span<const JointTransform> pose) {
    if (pose.size() != skeleton.joints.size()) {
        throw std::invalid_argument("joint_matrices: the pose has another number of joints");
    }
    std::vector<core::Mat4> matrices;
    matrices.reserve(pose.size());
    for (std::size_t i = 0; i < pose.size(); ++i) {
        const std::int32_t parent = skeleton.joints[i].parent;
        matrices.push_back(parent < 0
                               ? pose[i].matrix()
                               : matrices.at(static_cast<std::size_t>(parent)) * pose[i].matrix());
    }
    return matrices;
}

std::vector<core::Mat4> rest_matrices(const Skeleton& skeleton) {
    std::vector<JointTransform> pose;
    pose.reserve(skeleton.joints.size());
    std::ranges::transform(skeleton.joints, std::back_inserter(pose), &Joint::rest);
    return joint_matrices(skeleton, pose);
}

} // namespace aurore::animation
