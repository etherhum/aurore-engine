#include "aurore/assets/gltf_mesh_importer.hpp"

#include <aurore/core/logging.hpp>

// clang-format off
#define TINYGLTF_IMPLEMENTATION
#define TINYGLTF_NO_STB_IMAGE
#define TINYGLTF_NO_STB_IMAGE_WRITE
#include <tiny_gltf.h>
// clang-format on

#include <cmath>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace aurore::assets {

namespace {

// Matches samples/scene_demo's and the editor's shared pipeline vertex
// layout exactly (see gltf_mesh_importer.hpp's header comment for why
// NORMAL/TEXCOORD_0 are deliberately not extracted this milestone).
struct Vertex {
    float pos[3];
};

// Reads accessor `accessor_index`'s data, returning a pointer to its
// first element and its `ByteStride` (tinygltf's own helper - accounts
// for a bufferView's explicit stride, or the tightly-packed default).
// Throws if the accessor references an out-of-range bufferView/buffer.
const std::uint8_t* accessor_data_ptr(const tinygltf::Model& model, int accessor_index,
                                      int& out_stride) {
    const tinygltf::Accessor& accessor =
        model.accessors.at(static_cast<std::size_t>(accessor_index));
    const tinygltf::BufferView& view =
        model.bufferViews.at(static_cast<std::size_t>(accessor.bufferView));
    const tinygltf::Buffer& buffer = model.buffers.at(static_cast<std::size_t>(view.buffer));

    out_stride = accessor.ByteStride(view);
    if (out_stride <= 0) {
        throw std::runtime_error("import_gltf_mesh: accessor has an invalid byte stride");
    }

    return buffer.data.data() + view.byteOffset + accessor.byteOffset;
}

std::vector<Vertex> extract_positions(const tinygltf::Model& model,
                                      const tinygltf::Primitive& primitive) {
    const auto it = primitive.attributes.find("POSITION");
    if (it == primitive.attributes.end()) {
        throw std::runtime_error("import_gltf_mesh: primitive has no POSITION attribute");
    }

    const tinygltf::Accessor& accessor = model.accessors.at(static_cast<std::size_t>(it->second));
    if (accessor.type != TINYGLTF_TYPE_VEC3 ||
        accessor.componentType != TINYGLTF_COMPONENT_TYPE_FLOAT) {
        // glTF's own spec requires POSITION to always be VEC3/FLOAT -
        // this is a malformed-file case, not a legitimate variant to
        // support silently.
        throw std::runtime_error(
            "import_gltf_mesh: POSITION accessor is not VEC3/FLOAT (malformed glTF file)");
    }

    int stride = 0;
    const std::uint8_t* data = accessor_data_ptr(model, it->second, stride);

    std::vector<Vertex> vertices(accessor.count);
    for (std::size_t i = 0; i < accessor.count; ++i) {
        std::memcpy(vertices[i].pos, data + (static_cast<std::size_t>(stride) * i),
                    sizeof(vertices[i].pos));
    }
    return vertices;
}

std::vector<std::uint32_t> extract_indices(const tinygltf::Model& model,
                                           const tinygltf::Primitive& primitive) {
    if (primitive.indices < 0) {
        throw std::runtime_error("import_gltf_mesh: primitive has no index buffer");
    }

    const tinygltf::Accessor& accessor =
        model.accessors.at(static_cast<std::size_t>(primitive.indices));
    int stride = 0;
    const std::uint8_t* data = accessor_data_ptr(model, primitive.indices, stride);

    // rhi's Vulkan backend hardcodes VK_INDEX_TYPE_UINT32
    // (vulkan_command_list.cpp) - every source component type is
    // widened to uint32_t here, regardless of glTF's own (commonly
    // narrower, e.g. UNSIGNED_SHORT) storage.
    std::vector<std::uint32_t> indices(accessor.count);
    for (std::size_t i = 0; i < accessor.count; ++i) {
        const std::uint8_t* element = data + (static_cast<std::size_t>(stride) * i);
        switch (accessor.componentType) {
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
            indices[i] = *element;
            break;
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: {
            std::uint16_t value = 0;
            std::memcpy(&value, element, sizeof(value));
            indices[i] = value;
            break;
        }
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT: {
            std::uint32_t value = 0;
            std::memcpy(&value, element, sizeof(value));
            indices[i] = value;
            break;
        }
        default:
            throw std::runtime_error(
                "import_gltf_mesh: index accessor has an unsupported component type");
        }
    }
    return indices;
}

// Local-space min/max of the imported vertex positions. Empty input or any
// non-finite coordinate yields the default `valid = false`, so a consumer never
// frames garbage (framing treats such a mesh as having no bounds).
MeshBounds compute_bounds(const std::vector<Vertex>& vertices) {
    if (vertices.empty()) {
        return {};
    }
    core::Vec3 lo{vertices.front().pos[0], vertices.front().pos[1], vertices.front().pos[2]};
    core::Vec3 hi = lo;
    for (const Vertex& vertex : vertices) {
        const core::Vec3 p{vertex.pos[0], vertex.pos[1], vertex.pos[2]};
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) {
            return {};
        }
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    return MeshBounds{.min = lo, .max = hi, .valid = true};
}

} // namespace

MeshAsset import_gltf_mesh(const std::filesystem::path& path, rhi::Device& device) {
    tinygltf::TinyGLTF loader;
    tinygltf::Model model;
    std::string err;
    std::string warn;

    const std::string path_string = path.string();
    const bool is_binary = path.extension() == ".glb";
    const bool loaded = is_binary ? loader.LoadBinaryFromFile(&model, &err, &warn, path_string)
                                  : loader.LoadASCIIFromFile(&model, &err, &warn, path_string);

    if (!warn.empty()) {
        AURORE_LOG_WARN("Assets", "tinygltf warning loading {}: {}", path_string, warn);
    }
    if (!loaded) {
        throw std::runtime_error("import_gltf_mesh: failed to parse " + path_string + ": " + err);
    }
    if (model.meshes.empty() || model.meshes.front().primitives.empty()) {
        throw std::runtime_error("import_gltf_mesh: " + path_string +
                                 " contains no mesh primitives");
    }
    if (model.meshes.size() > 1 || model.meshes.front().primitives.size() > 1) {
        // Documented limitation (spec.md) - not an error, just logged.
        AURORE_LOG_WARN("Assets",
                        "{} contains multiple meshes/primitives - only the first is imported "
                        "this milestone (spec 0014-asset-pipeline-foundation's documented "
                        "limitation)",
                        path_string);
    }

    const tinygltf::Primitive& primitive = model.meshes.front().primitives.front();
    const std::vector<Vertex> vertices = extract_positions(model, primitive);
    const std::vector<std::uint32_t> indices = extract_indices(model, primitive);

    rhi::BufferDesc vertex_desc{};
    vertex_desc.size = vertices.size() * sizeof(Vertex);
    vertex_desc.usage = rhi::BufferUsage::VertexBuffer | rhi::BufferUsage::TransferDst;
    vertex_desc.memory = rhi::MemoryUsage::GpuOnly;
    const rhi::BufferHandle vertex_buffer = device.create_buffer(vertex_desc);
    device.upload_buffer_data(vertex_buffer, 0, vertices.data(), vertex_desc.size);

    rhi::BufferDesc index_desc{};
    index_desc.size = indices.size() * sizeof(std::uint32_t);
    index_desc.usage = rhi::BufferUsage::IndexBuffer | rhi::BufferUsage::TransferDst;
    index_desc.memory = rhi::MemoryUsage::GpuOnly;
    const rhi::BufferHandle index_buffer = device.create_buffer(index_desc);
    device.upload_buffer_data(index_buffer, 0, indices.data(), index_desc.size);

    return MeshAsset{
        .vertex_buffer = vertex_buffer,
        .index_buffer = index_buffer,
        .index_count = static_cast<std::uint32_t>(indices.size()),
        .bounds = compute_bounds(vertices),
    };
}

} // namespace aurore::assets
