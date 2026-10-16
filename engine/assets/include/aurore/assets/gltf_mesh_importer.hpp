#pragma once

// engine/assets - the asset-identity module (spec 0014-asset-pipeline-
// foundation, Phase 12a, human-approved 2026-09-16; static model import
// rewritten by spec 0020 T002 under ADR-0019 section 3).

#include <aurore/assets/mesh_asset.hpp>
#include <aurore/rhi/device.hpp>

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
    Skin,              // skinning is not supported
    Animation,         // animation is not supported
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

// The result of importing one file: ONE MeshAsset (all primitives of the
// imported nodes' meshes in shared GPU buffers, see MeshAsset), the node
// hierarchy, and the non-fatal warnings (also logged).
struct ImportedModel {
    MeshAsset mesh;
    std::vector<ModelNode> nodes;
    std::vector<std::string> warnings;
};

// Imports a static glTF 2.0 model from a `.gltf`/`.glb` file (spec 0020 R4/R5):
//  - Geometry: every primitive of every mesh used by the imported nodes, in
//    glTF mesh order (a mesh instanced by several nodes is stored once); u8/
//    u16/u32 or absent indices; POSITION (float VEC3), NORMAL (float VEC3,
//    flat normals are computed when missing) and TEXCOORD_0 (float, or
//    normalized u8/u16; (0,0) when missing). Each primitive's indices are
//    rebased to absolute vertex indices in the concatenated buffers.
//  - Hierarchy: the default scene's node tree (else scene 0, else every
//    parentless node; a file without nodes yields one root per mesh), with a
//    glTF `matrix` decomposed to TRS.
//  - Materials, textures and images are ignored (one info line).
// Refusals throw ImportError and happen BEFORE any GPU buffer exists. If the
// upload itself fails the device's exception propagates after every buffer
// created for this import was destroyed, so a failed import leaves nothing.
// Paths are handled losslessly (UTF-8 for tinygltf), so non-ASCII file and
// folder names import.
[[nodiscard]] ImportedModel import_gltf_mesh(const std::filesystem::path& path,
                                             rhi::Device& device);

// Runs every CPU parse and refusal of import_gltf_mesh (same ImportError, same file checks) but
// creates no GPU resource, logs no warning and returns what a copy of the model must bring along:
// the external buffer files, as paths relative to the model's folder (percent-decoded, in file
// order, without duplicates; empty for a self-contained .glb or embedded data URIs). Throws
// ImportError for a refused file. Used by the editor to refuse a bad file before anything is
// copied into a project (ADR-0019 section 5, step 1).
[[nodiscard]] std::vector<std::filesystem::path>
inspect_gltf_model(const std::filesystem::path& path);

} // namespace aurore::assets
