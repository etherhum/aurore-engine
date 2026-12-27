#pragma once

// engine/assets - the asset-identity module (spec 0014-asset-pipeline-
// foundation, Phase 12a, human-approved 2026-09-16; static model import
// rewritten by spec 0020 T002 under ADR-0019 section 3).

#include <aurore/animation/clip.hpp>
#include <aurore/animation/skeleton.hpp>
#include <aurore/assets/mesh_data.hpp>

#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace aurore::assets {

// Why a file was refused (ADR-0019 section 3, "Errors"). Every kind names a
// cause the user can act on; none is a generic failure.
enum class ImportErrorKind : std::uint8_t {
    Malformed,         // unreadable, not glTF 2.0, inconsistent or out-of-bounds data
    MissingBuffer,     // an external buffer file listed in `buffers[].uri` does not exist
    Skin,              // several skins, too many joints, or a drawn mesh without weights
    Animation,         // animations in a file without a skin
    MorphTargets,      // morph targets are not supported
    SparseAccessor,    // a used accessor is sparse
    PrimitiveMode,     // a primitive is not a triangle list
    RequiredExtension, // `extensionsRequired` lists an extension (the approved set is empty)
    InvalidAttribute,  // POSITION/NORMAL/TEXCOORD_0 missing or in an unsupported format
    InvalidPrimitive,  // zero or non-triangle index/vertex count (never a shared first_index)
    NoGeometry,        // the imported nodes carry no mesh geometry
    IndexOutOfRange,   // an index addresses a vertex the primitive does not have
};

[[nodiscard]] std::string_view to_string(ImportErrorKind kind) noexcept;

// Thrown for every refused file. `what()` names the file, the kind and the
// detail; the parts are also available separately.
class ImportError : public std::runtime_error {
public:
    ImportError(ImportErrorKind kind, std::filesystem::path path, std::string detail);

    [[nodiscard]] ImportErrorKind kind() const noexcept {
        return kind_;
    }
    [[nodiscard]] const std::filesystem::path& path() const noexcept {
        return path_;
    }
    [[nodiscard]] const std::string& detail() const noexcept {
        return detail_;
    }

private:
    ImportErrorKind kind_;
    std::filesystem::path path_;
    std::string detail_;
};

// The result of importing one file: ONE MeshData (all primitives of the
// imported nodes' meshes in shared arrays), the node hierarchy, and the
// non-fatal warnings (also logged).
struct ImportedModel {
    MeshData mesh;
    std::vector<ModelNode> nodes;
    animation::Skeleton skeleton;       // without joints for a static model
    std::vector<animation::Clip> clips; // in file order
    std::vector<std::string> warnings;
};

// Imports a glTF 2.0 model from a `.gltf`/`.glb` file (spec 0020 R4/R5, spec 0054 R1):
//  - Geometry: every primitive of every mesh used by the imported nodes, in
//    glTF mesh order (a mesh instanced by several nodes is stored once); u8/
//    u16/u32 or absent indices; POSITION (float VEC3), NORMAL (float VEC3,
//    flat normals are computed when missing) and TEXCOORD_0 (float, or
//    normalized u8/u16; (0,0) when missing). Each primitive's indices are
//    rebased to absolute vertex indices in the concatenated arrays.
//  - Hierarchy: the default scene's node tree (else scene 0, else every
//    parentless node; a file without nodes yields one root per mesh), with a
//    glTF `matrix` decomposed to TRS.
//  - Skin (ADR-0057): the drawn meshes may share one skin. The model is then a single node, whose
//    vertices are stored in the model's space in the pose they were bound in, with the skeleton and
//    every animation that moves it. The file's nodes above the skeleton are joints without
//    vertices.
//  - Materials, textures and images are ignored (one info line).
// A refused file throws ImportError. No device is involved (ADR-0045 Decision 4).
// Paths are handled losslessly (UTF-8 for tinygltf), so non-ASCII file and
// folder names import.
[[nodiscard]] ImportedModel import_gltf_mesh(const std::filesystem::path& path);

// Runs every parse and refusal of import_gltf_mesh (same ImportError, same file checks) but
// logs no warning and returns what a copy of the model must bring along: the external buffer files,
// as paths relative to the model's folder (percent-decoded, in file order, without duplicates;
// empty for a self-contained .glb or embedded data URIs). Throws ImportError for a refused file.
// Used by the editor to refuse a bad file before anything is copied into a project (ADR-0019
// section 5, step 1).
[[nodiscard]] std::vector<std::filesystem::path>
inspect_gltf_model(const std::filesystem::path& path);

} // namespace aurore::assets
