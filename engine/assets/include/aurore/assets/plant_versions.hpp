#pragma once

// engine/assets - simplified versions of a plant's mesh (spec 0050-vegetation-lod, T001; ADR-0053).
//
// Each part (sub-mesh) of a plant gets up to three coarser versions. Its surfaces are simplified
// first. When a part is made of many separate pieces, such as leaves, and the simplifier cannot go
// far enough, a stable share of the small pieces goes and the others grow around their own centre,
// so that the total area stays (Cook et al. 2007, "Stochastic Simplification of Aggregate Detail").
// The large pieces, such as the twigs that carry needles, go last and keep their size.

#include <aurore/assets/mesh_data.hpp>

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace aurore::assets {

// What the versions add to a mesh, apart from it so that it can be kept in a cache. Vertices follow
// the mesh's own: index `mesh.positions.size()` is the first of `positions`. `versions` has the
// order that MeshData requires, and its `first_index` counts from the start of the mesh's indices.
struct PlantVersions {
    std::vector<std::array<float, 3>> positions;
    std::vector<MeshAttributeVertex> attributes;
    std::vector<std::uint32_t> indices;
    std::vector<MeshVersion> versions;
};

// Makes the versions of every part of `mesh`: about 1/4, 1/16 and 1/64 of its triangles. A part
// stops earlier when a step no longer removes much, would leave too few triangles or would change
// the area by more than a tenth. The vertices stay inside the part's bounds, so culling with those
// bounds stays right. The same mesh gives the same bytes on one host. A CPU job without shared
// state: any thread may run it. A skinned mesh gets none. Once `cancelled` is true it returns soon,
// with a result to drop.
[[nodiscard]] PlantVersions make_plant_versions(const MeshData& mesh,
                                                const std::atomic<bool>* cancelled = nullptr);

// Names the result of make_plant_versions for `mesh` without making it: another mesh, setting or
// algorithm has another key. For this machine only.
[[nodiscard]] std::uint64_t plant_versions_key(const MeshData& mesh);

// Appends `made`, the result of make_plant_versions for this same mesh, to its streams.
void add_plant_versions(MeshData& mesh, const PlantVersions& made);

} // namespace aurore::assets
