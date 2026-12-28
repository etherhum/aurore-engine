#pragma once

// The meshes that a frame moves by their joints (ADR-0057 Decision 4): what the caller gives, the
// record of a joint, and the C++ twin of shaders/skinning.slang, tested window-free.

#include <aurore/core/math.hpp>
#include <aurore/gpu_layouts/skinning.hpp>
#include <aurore/rhi/handles.hpp>

#include <cstdint>
#include <span>

namespace aurore::scene_renderer {

using gpu_layouts::SkinningAttributes;
using gpu_layouts::SkinningJoint;
using gpu_layouts::SkinningWeights;
static_assert(sizeof(SkinningAttributes) == 36);
static_assert(sizeof(SkinningWeights) == 20);
static_assert(sizeof(SkinningJoint) == 48);

// As many as one dispatch can move on every device.
inline constexpr std::uint32_t kMaxSkinnedVertices = 65535U * gpu_layouts::kSkinningGroupSize;

// One mesh in one pose. Its buffers are the stored streams, which the frame reads and never writes;
// `position_buffer`, `attribute_buffer` and `weight_buffer` also have the storage usage.
struct SkinnedMesh {
    std::uint64_t key = 0; // unique in the frame. The same one next frame reuses the moved buffers
    rhi::BufferHandle position_buffer{};
    rhi::BufferHandle attribute_buffer{};
    rhi::BufferHandle weight_buffer{}; // SkinningWeights for each vertex
    std::uint32_t vertex_count = 0;
    std::span<const core::Mat4> joints{}; // what moves a stored vertex, for each joint
};

// Whether the frame can move it. The draws of one that it cannot stay as stored.
[[nodiscard]] bool is_movable(const SkinnedMesh& mesh) noexcept;

[[nodiscard]] SkinningJoint make_skinning_joint(const core::Mat4& matrix) noexcept;

struct MovedVertex {
    core::Vec3 position{0.0F};
    core::Vec3 normal{0.0F};
    core::Vec3 tangent{0.0F};
};
[[nodiscard]] MovedVertex move_vertex(std::span<const SkinningJoint> joints,
                                      const SkinningWeights& skin, const core::Vec3& position,
                                      const core::Vec3& normal, const core::Vec3& tangent);

} // namespace aurore::scene_renderer
