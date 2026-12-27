#pragma once

// Shared by the parts of the glTF importer; private to engine/assets.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "aurore/assets/gltf_mesh_importer.hpp"

// clang-format off
#define TINYGLTF_NO_STB_IMAGE
#define TINYGLTF_NO_STB_IMAGE_WRITE
#include <tiny_gltf.h>
// clang-format on

namespace aurore::assets::gltf {

[[noreturn]] void fail(ImportErrorKind kind, const std::filesystem::path& path, std::string detail);

struct AccessorSpan {
    const std::uint8_t* data = nullptr;
    std::size_t stride = 0;
    std::size_t count = 0;
};

// The accessor at `index`, or Malformed when the file points at one that does not exist
// (tinygltf does not validate attribute/indices references).
const tinygltf::Accessor& get_accessor(const std::filesystem::path& path,
                                       const tinygltf::Model& model, int index, const char* what);

// Validates accessor `index` (range, sparse, view and element bounds with subtraction-only checks,
// so no malformed offset or count can wrap) and returns its first element.
AccessorSpan accessor_span(const std::filesystem::path& path, const tinygltf::Model& model,
                           int index, std::size_t element_size, const char* what);

template <typename T> T load_unaligned(const std::uint8_t* source) {
    T value{};
    std::memcpy(&value, source, sizeof(value));
    return value;
}

// The nodes the import reaches, and what they mean for a skin.
struct SkinNodes {
    const std::vector<ModelNode>& nodes;
    // For each node of the file its index in `nodes`, or -1 when the import does not reach it.
    const std::vector<std::int32_t>& output_of;
};

// The skeleton of one skin, and how the vertices that use it are stored.
struct Skin {
    animation::Skeleton skeleton;
    // The joint of `skeleton` for each joint number in the file's vertices.
    std::vector<std::uint8_t> joint_of;
    // For each output node its joint, or -1.
    std::vector<std::int32_t> joint_of_node;
    // Brings a vertex of the file into the space of the model.
    core::Mat4 to_model{1.0F};
};

// Reads skin `index`: its joints and every node above them, parents first. Throws ImportError.
Skin read_skin(const std::filesystem::path& path, const tinygltf::Model& model, int index,
               const SkinNodes& nodes);

// The joints and weights of a primitive with `vertex_count` vertices; the weights sum to 1.
std::vector<MeshSkinVertex> read_skin_vertices(const std::filesystem::path& path,
                                               const tinygltf::Model& model,
                                               const tinygltf::Primitive& primitive,
                                               std::size_t vertex_count, const Skin& skin);

// Every animation that moves a joint of `skin`. `warn` takes what was left out.
std::vector<animation::Clip> read_clips(const std::filesystem::path& path,
                                        const tinygltf::Model& model, const Skin& skin,
                                        const SkinNodes& nodes,
                                        const std::function<void(std::string)>& warn);

} // namespace aurore::assets::gltf
