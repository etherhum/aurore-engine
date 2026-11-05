#pragma once

// engine/assets - tangent basis generation (spec 0022-textured-pbr-material-assets, T003;
// ADR-0021 section 5, human-approved 2026-11-03).
//
// Tangents follow the glTF 2.0 convention: a tangent is `(x, y, z, w)` with `w` = +1 or -1 and the
// bitangent is `cross(normal, tangent.xyz) * w`, pointing toward decreasing v (glTF texture
// coordinates have their origin at the top-left, so a normal map's +Y "up" is decreasing v).
// A vertex without a usable basis carries {0, 0, 0, 0}.

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace aurore::assets {

using Tangent = std::array<float, 4>;

// The vertex list of a mesh after tangent generation: MikkTSpace can give one source vertex
// different tangents on different faces (a mirrored or split UV island), so such a vertex is
// duplicated. Output vertex i copies position, normal and uv of input vertex `source[i]`.
// The first `input vertex count` output vertices are the input vertices in their original order.
struct TangentMesh {
    std::vector<std::uint32_t> source;
    std::vector<Tangent> tangents;      // parallel to `source`
    std::vector<std::uint32_t> indices; // same count as the input indices, remapped
};

// Generates a MikkTSpace tangent per face corner of an indexed triangle list and re-welds the
// result by (input vertex, tangent): vertices whose corners all received the same tangent stay one
// vertex, so a mesh with consistent UVs keeps its vertex and index counts. `uvs` use the glTF
// convention (v down). Every index must address `positions`, and `normals`/`uvs` must have the
// size of `positions`; the index count must be a multiple of 3. A corner whose basis comes out
// non-finite or degenerate (zero-area or zero-uv-area triangles) gets {0, 0, 0, 0}.
[[nodiscard]] TangentMesh generate_tangents(std::span<const std::array<float, 3>> positions,
                                            std::span<const std::array<float, 3>> normals,
                                            std::span<const std::array<float, 2>> uvs,
                                            std::span<const std::uint32_t> indices);

// Whether a tangent supplied by a glTF `TANGENT` attribute is usable as is: finite xyz of non-zero
// length and `w` exactly +1 or -1.
[[nodiscard]] bool is_usable_supplied_tangent(const Tangent& tangent) noexcept;

} // namespace aurore::assets
