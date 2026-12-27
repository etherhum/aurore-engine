#pragma once

// engine/assets - the asset-identity module (spec 0014-asset-pipeline-
// foundation, Phase 12a, human-approved 2026-09-16; sub-meshes, the
// attribute stream and the model node list added by spec 0020 T002,
// ADR-0019 section 3).

#include <aurore/core/math.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/gtc/quaternion.hpp>
#include <string>
#include <vector>

namespace aurore::assets {

// Axis-aligned bounds of a mesh's vertex positions in the mesh's own local
// space (ADR-0011's 2026-10-15 amendment, approved by ADR-0018 section 4).
// Six floats plus a flag - no per-vertex data is retained. `valid` is false
// for a mesh whose producer did not compute bounds (the default), so a
// consumer must never treat a zero box as a measurement.
struct MeshBounds {
    core::Vec3 min{0.0F, 0.0F, 0.0F};
    core::Vec3 max{0.0F, 0.0F, 0.0F};
    bool valid = false;
};

// One drawable range of a mesh's shared index array (ADR-0019 section 3):
// an imported glTF primitive. `first_index` is the value an entity stores in
// world::MeshRenderer::first_index to select it, and its indices are absolute
// vertex indices (the draw passes vertexOffset = 0).
struct SubMesh {
    std::uint32_t first_index = 0;
    std::uint32_t index_count = 0;
    MeshBounds bounds{};
};

// Per-vertex data of the optional second stream, parallel to the position
// stream (ADR-0019 section 3: split streams; widened from 20 to 36 bytes by
// 0022:T003, ADR-0021 section 5). The scene renderer binds it as vertex
// stream 1 (0021, ADR-0020 section 3). `tangent` is the glTF tangent: xyz plus
// the handedness w = +-1 (bitangent = cross(normal, tangent.xyz) * w); a vertex
// without UVs or a usable basis carries {0, 0, 0, 0}.
struct MeshAttributeVertex {
    float normal[3];
    float uv[2];
    float tangent[4];
};
static_assert(sizeof(MeshAttributeVertex) == 36, "the attribute stream stride is part of ADR-0021");
static_assert(offsetof(MeshAttributeVertex, normal) == 0);
static_assert(offsetof(MeshAttributeVertex, uv) == 12);
static_assert(offsetof(MeshAttributeVertex, tangent) == 20);

// Per-vertex data of the third stream, which only a skinned mesh has (ADR-0057): up to four joints
// of the model's skeleton. The weights sum to 1; a joint with weight 0 is joint 0.
struct MeshSkinVertex {
    std::uint8_t joints[4];
    float weights[4];
};
static_assert(sizeof(MeshSkinVertex) == 20, "the compute pass reads this layout");

// A simplified version of one sub-mesh (ADR-0053): a range of the same index array. `error` is how
// far, in metres, its surface may be from the original's; it grows from one version to the next.
struct MeshVersion {
    std::uint32_t sub_mesh = 0; // index in `MeshData::sub_meshes`
    std::uint32_t first_index = 0;
    std::uint32_t index_count = 0;
    float error = 0.0F;
};

// The CPU form of an imported mesh (ADR-0045 Decision 4): the vertex streams (the same vertex
// order and count; `skin` is empty for a static mesh), 32-bit indices, a non-empty `sub_meshes`
// table sorted strictly ascending by `first_index`, and `bounds`, the union of the sub-meshes'
// bounds (invalid if any of them is). `versions` is empty unless `add_plant_versions` filled it:
// sorted by sub-mesh, then from the finest version to the coarsest, without the original. Their
// indices follow the sub-meshes'.
struct MeshData {
    std::vector<std::array<float, 3>> positions;
    std::vector<MeshAttributeVertex> attributes;
    std::vector<std::uint32_t> indices;
    std::vector<SubMesh> sub_meshes;
    MeshBounds bounds{};
    std::vector<MeshVersion> versions;
    std::vector<MeshSkinVertex> skin;
};

// One node of an imported model's hierarchy (ADR-0019 section 3), local to its
// parent: the node's TRS (a glTF `matrix` is decomposed), never baked into the
// geometry. `parent` indexes the node list (always smaller than the node's own
// index, so parents precede children) or is -1 for a root. `sub_meshes` are
// indices into MeshData::sub_meshes drawn by this node (empty for a group).
struct ModelNode {
    std::string name;
    std::int32_t parent = -1;
    core::Vec3 translation{0.0F, 0.0F, 0.0F};
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F}; // identity (w, x, y, z)
    core::Vec3 scale{1.0F, 1.0F, 1.0F};
    std::vector<std::uint32_t> sub_meshes;
};

} // namespace aurore::assets
