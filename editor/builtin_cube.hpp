#pragma once

// The editor's built-in unit cube geometry (ADR-0020 section 3, 0021:T002): 24 vertices (4 per
// face) with per-face normals and consistent counter-clockwise winding seen from outside, in the
// same position + attribute stream form as an imported mesh. Device-free so the geometry is
// testable; main.cpp uploads it and registers it under `builtin_cube_id()` (builtin_assets.hpp,
// whose identity and the +-0.5 extents are unchanged).

#include <aurore/assets/mesh_asset.hpp>

#include <array>
#include <cstddef>
#include <cstdint>

namespace aurore::editor {

inline constexpr std::size_t kBuiltinCubeVertexCount = 24;
inline constexpr std::size_t kBuiltinCubeIndexCount = 36;
inline constexpr float kBuiltinCubeHalfExtent = 0.5F;

struct BuiltinCubePosition {
    float pos[3];
};
static_assert(sizeof(BuiltinCubePosition) == 12, "stream 0 stride is part of ADR-0020");

struct BuiltinCubeGeometry {
    std::array<BuiltinCubePosition, kBuiltinCubeVertexCount> positions;
    std::array<assets::MeshAttributeVertex, kBuiltinCubeVertexCount> attributes;
    std::array<std::uint32_t, kBuiltinCubeIndexCount> indices;
};

[[nodiscard]] const BuiltinCubeGeometry& builtin_cube_geometry();

} // namespace aurore::editor
