#pragma once

// The leaves that fall from the trees near the camera (ADR-0056 Decision 5, 0053:T007): the crowns
// they fall from and the record of shaders/leaves.comp.slang, tested window-free.

#include <aurore/core/math.hpp>
#include <aurore/gpu_layouts/leaves.hpp>
#include <aurore/scene_renderer/particle_logic.hpp>
#include <aurore/scene_renderer/vegetation_logic.hpp>

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace aurore::scene_renderer {

using gpu_layouts::Leaf;
using gpu_layouts::LeafCrown;
using gpu_layouts::LeafParams;
static_assert(sizeof(Leaf) == 80);
static_assert(sizeof(LeafCrown) == 32);

// Leaves live this far around the camera (m), twice kRange of leaves.comp.slang.
inline constexpr float kLeafRange = 20.0F;
// A crown has leaves for this many slots per square metre that it covers.
inline constexpr float kLeavesPerSquareMetre = 25.0F;
// A character faster than this (m/s) was put somewhere else.
inline constexpr float kLeafMaxWalkSpeed = 15.0F;
// A camera that goes further than this in one frame (m) has jumped, and the leaves start anew.
inline constexpr float kLeafCameraJump = 5.0F;

// The indices of a leaf's triangles: a strip of cross-sections of three vertices, two quads between
// each pair (kLeafSections of leaves.slang).
inline constexpr std::uint32_t kLeafSections = 7;
inline constexpr std::size_t kLeafIndexCount = std::size_t{kLeafSections - 1} * 12;
[[nodiscard]] std::array<std::uint32_t, kLeafIndexCount> leaf_indices() noexcept;

// The crowns of every tree of the vegetation, in the order of its plants. A crown fills the box of
// the tree's alpha-tested parts, its leaves, or without any the upper part of the whole tree.
[[nodiscard]] std::vector<LeafCrown> tree_crowns(const VegetationInput& vegetation);

// The crowns that reach into the range of `camera`, at most the kMaxLeafCrowns nearest, in the
// order of `crowns`, with their shares.
[[nodiscard]] std::vector<LeafCrown> crowns_near(std::span<const LeafCrown> crowns,
                                                 const core::Vec3& camera);
// The slots that `near` has leaves for.
[[nodiscard]] float leaves_on(std::span<const LeafCrown> near) noexcept;

// The horizontal velocity (x and z, m/s) of a character with this trail: none at rest, without a
// trail or after a jump to another place.
[[nodiscard]] glm::vec2 pusher_velocity(std::span<const GrassPusher> pushers) noexcept;

// The frame's record. `amount` fills its part of the slots, but no more begin again than `near` has
// leaves for. `time_step` is limited to [0, kMaxParticleStep].
[[nodiscard]] LeafParams make_leaf_params(const ParticleInput& input, std::uint32_t slots,
                                          std::span<const LeafCrown> near, const core::Vec3& camera,
                                          double time_seconds, double time_step,
                                          bool spread) noexcept;

} // namespace aurore::scene_renderer
