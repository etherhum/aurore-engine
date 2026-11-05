#include "aurore/assets/gltf_mesh_importer.hpp"

#include <aurore/core/logging.hpp>

#include "aurore/assets/tangent_generation.hpp"

// clang-format off
#define TINYGLTF_IMPLEMENTATION
#define TINYGLTF_NO_STB_IMAGE
#define TINYGLTF_NO_STB_IMAGE_WRITE
#include <tiny_gltf.h>
// clang-format on

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <limits>
#include <nlohmann/json.hpp>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace aurore::assets {

std::string_view to_string(ImportErrorKind kind) noexcept {
    switch (kind) {
    case ImportErrorKind::Malformed:
        return "malformed glTF";
    case ImportErrorKind::MissingBuffer:
        return "missing external buffer";
    case ImportErrorKind::Skin:
        return "skinning is not supported";
    case ImportErrorKind::Animation:
        return "animation is not supported";
    case ImportErrorKind::MorphTargets:
        return "morph targets are not supported";
    case ImportErrorKind::SparseAccessor:
        return "sparse accessors are not supported";
    case ImportErrorKind::PrimitiveMode:
        return "only triangle lists are supported";
    case ImportErrorKind::RequiredExtension:
        return "required extension is not supported";
    case ImportErrorKind::InvalidAttribute:
        return "missing or unsupported vertex attribute";
    case ImportErrorKind::InvalidPrimitive:
        return "invalid primitive";
    case ImportErrorKind::NoGeometry:
        return "no mesh geometry";
    case ImportErrorKind::IndexOutOfRange:
        return "index out of range";
    }
    return "unknown import error";
}

namespace {

// Lossless UTF-8 form of a path (tinygltf treats every path string as UTF-8 and converts it to
// UTF-16 on Windows; path::string() would be ANSI-lossy for non-ASCII names).
std::string to_utf8(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
}

std::filesystem::path from_utf8(const std::string& text) {
    return std::filesystem::path(
        std::u8string(reinterpret_cast<const char8_t*>(text.data()), text.size()));
}

std::string make_message(ImportErrorKind kind, const std::filesystem::path& path,
                         const std::string& detail) {
    std::string message = to_utf8(path);
    message += ": ";
    message += to_string(kind);
    if (!detail.empty()) {
        message += " - ";
        message += detail;
    }
    return message;
}

} // namespace

ImportError::ImportError(ImportErrorKind kind, std::filesystem::path path, std::string detail)
    : std::runtime_error(make_message(kind, path, detail)), kind_(kind), path_(std::move(path)),
      detail_(std::move(detail)) {}

namespace {

constexpr std::uint32_t kGlbMagic = 0x46546C67U;     // "glTF"
constexpr std::uint32_t kGlbJsonChunk = 0x4E4F534AU; // "JSON"

[[noreturn]] void fail(ImportErrorKind kind, const std::filesystem::path& path,
                       std::string detail) {
    throw ImportError(kind, path, std::move(detail));
}

std::string trimmed(std::string text) {
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) {
        text.pop_back();
    }
    return text;
}

std::uint32_t read_u32(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
    std::uint32_t value = 0;
    std::memcpy(&value, bytes.data() + offset, sizeof(value));
    return value;
}

bool is_glb(const std::vector<std::uint8_t>& bytes) {
    return bytes.size() >= 12 && read_u32(bytes, 0) == kGlbMagic;
}

std::vector<std::uint8_t> read_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        fail(ImportErrorKind::Malformed, path, "the file cannot be opened for reading");
    }
    const std::streamsize size = file.tellg();
    if (size < 0) {
        fail(ImportErrorKind::Malformed, path, "the file size cannot be determined");
    }
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    file.seekg(0, std::ios::beg);
    if (size > 0 && !file.read(reinterpret_cast<char*>(bytes.data()), size)) {
        fail(ImportErrorKind::Malformed, path, "the file cannot be read");
    }
    return bytes;
}

std::string percent_decode(const std::string& uri) {
    std::string out;
    out.reserve(uri.size());
    for (std::size_t i = 0; i < uri.size(); ++i) {
        if (uri[i] == '%' && i + 2 < uri.size() && std::isxdigit(uri[i + 1]) != 0 &&
            std::isxdigit(uri[i + 2]) != 0) {
            out.push_back(static_cast<char>(std::stoi(uri.substr(i + 1, 2), nullptr, 16)));
            i += 2;
        } else {
            out.push_back(uri[i]);
        }
    }
    return out;
}

// The `uri` of every external (non-`data:`) buffer of a .gltf/.glb JSON chunk, as written in the
// file. The JSON is only inspected here; a file that does not parse yields none and is left for
// tinygltf to report as Malformed.
std::vector<std::string> external_buffer_uris(const std::vector<std::uint8_t>& bytes) {
    std::vector<std::string> uris;
    const char* json_begin = reinterpret_cast<const char*>(bytes.data());
    std::size_t json_size = bytes.size();
    if (is_glb(bytes)) {
        if (bytes.size() < 20 || read_u32(bytes, 16) != kGlbJsonChunk) {
            return uris;
        }
        json_begin += 20;
        json_size = read_u32(bytes, 12);
        if (json_size > bytes.size() - 20) {
            return uris;
        }
    }
    const nlohmann::json document =
        nlohmann::json::parse(json_begin, json_begin + json_size, nullptr, false);
    if (!document.is_object()) {
        return uris;
    }
    const auto buffers = document.find("buffers");
    if (buffers == document.end() || !buffers->is_array()) {
        return uris;
    }
    for (const nlohmann::json& buffer : *buffers) {
        const auto uri = buffer.is_object() ? buffer.find("uri") : buffer.end();
        if (!buffer.is_object() || uri == buffer.end() || !uri->is_string()) {
            continue; // the GLB-embedded buffer (no uri); tinygltf validates it
        }
        std::string text = uri->get<std::string>();
        if (text.rfind("data:", 0) == 0) {
            continue;
        }
        uris.push_back(std::move(text));
    }
    return uris;
}

// tinygltf reports a missing external buffer as free text, so a distinct MissingBuffer kind needs
// its own look at `buffers[].uri` (ADR-0019 clarification).
void check_external_buffers(const std::filesystem::path& path,
                            const std::vector<std::uint8_t>& bytes) {
    const std::filesystem::path directory = path.parent_path();
    for (const std::string& text : external_buffer_uris(bytes)) {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(directory / from_utf8(percent_decode(text)), ec)) {
            fail(ImportErrorKind::MissingBuffer, path,
                 "external buffer '" + text + "' does not exist next to the model");
        }
    }
}

// Materials and textures are not imported (M20), so no image is ever decoded: a no-op loader
// keeps tinygltf from failing a file that contains images (the repo builds it without stb).
bool ignore_image(tinygltf::Image*, const int, std::string*, std::string*, int, int,
                  const unsigned char*, int, void*) {
    return true;
}

// CPU-side result of parsing; nothing here touches the GPU.
struct Geometry {
    std::vector<std::array<float, 3>> positions;
    std::vector<MeshAttributeVertex> attributes;
    std::vector<std::uint32_t> indices;
    std::vector<SubMesh> sub_meshes;
    // Primitives whose supplied TANGENT had unusable values and got generated tangents instead.
    std::size_t unusable_tangent_primitives = 0;
};

struct AccessorSpan {
    const std::uint8_t* data = nullptr;
    std::size_t stride = 0;
    std::size_t count = 0;
};

// The accessor at `index`, or Malformed when the file points at one that does not exist
// (tinygltf does not validate attribute/indices references).
const tinygltf::Accessor& get_accessor(const std::filesystem::path& path,
                                       const tinygltf::Model& model, int index, const char* what) {
    if (index < 0 || static_cast<std::size_t>(index) >= model.accessors.size()) {
        fail(ImportErrorKind::Malformed, path,
             std::string(what) + " references accessor " + std::to_string(index) +
                 ", which does not exist");
    }
    return model.accessors[static_cast<std::size_t>(index)];
}

// Validates accessor `index` (range, sparse, view and element bounds with subtraction-only checks,
// so no malformed offset or count can wrap) and returns its first element.
AccessorSpan accessor_span(const std::filesystem::path& path, const tinygltf::Model& model,
                           int index, std::size_t element_size, const char* what) {
    const tinygltf::Accessor& accessor = get_accessor(path, model, index, what);
    const std::string label = std::string(what) + " accessor " + std::to_string(index);
    if (accessor.sparse.isSparse) {
        fail(ImportErrorKind::SparseAccessor, path, label + " is sparse");
    }
    if (accessor.bufferView < 0 ||
        static_cast<std::size_t>(accessor.bufferView) >= model.bufferViews.size()) {
        fail(ImportErrorKind::Malformed, path, label + " has no valid bufferView");
    }
    const tinygltf::BufferView& view =
        model.bufferViews[static_cast<std::size_t>(accessor.bufferView)];
    if (view.buffer < 0 || static_cast<std::size_t>(view.buffer) >= model.buffers.size()) {
        fail(ImportErrorKind::Malformed, path, label + " has no valid buffer");
    }
    const tinygltf::Buffer& buffer = model.buffers[static_cast<std::size_t>(view.buffer)];
    const std::size_t buffer_size = buffer.data.size();
    if (view.byteOffset > buffer_size || view.byteLength > buffer_size - view.byteOffset) {
        fail(ImportErrorKind::Malformed, path, label + "'s bufferView exceeds its buffer");
    }
    if (accessor.byteOffset > view.byteLength) {
        fail(ImportErrorKind::Malformed, path, label + " starts outside its bufferView");
    }

    const int byte_stride = accessor.ByteStride(view);
    if (byte_stride <= 0 || static_cast<std::size_t>(byte_stride) < element_size) {
        fail(ImportErrorKind::Malformed, path, label + " has an invalid byte stride");
    }
    const auto stride = static_cast<std::size_t>(byte_stride);
    const std::size_t count = accessor.count;
    if (count > 0) {
        const std::size_t available = view.byteLength - accessor.byteOffset;
        const bool overflow =
            count - 1 > (std::numeric_limits<std::size_t>::max() - element_size) / stride;
        if (overflow || (stride * (count - 1)) + element_size > available) {
            fail(ImportErrorKind::Malformed, path, label + " reads outside its bufferView");
        }
    }
    return AccessorSpan{.data = buffer.data.data() + view.byteOffset + accessor.byteOffset,
                        .stride = stride,
                        .count = count};
}

template <typename T> T load_unaligned(const std::uint8_t* source) {
    T value{};
    std::memcpy(&value, source, sizeof(value));
    return value;
}

std::vector<std::array<float, 3>> read_vec3(const std::filesystem::path& path,
                                            const tinygltf::Model& model, int index,
                                            const char* what) {
    const tinygltf::Accessor& accessor = get_accessor(path, model, index, what);
    if (accessor.type != TINYGLTF_TYPE_VEC3 ||
        accessor.componentType != TINYGLTF_COMPONENT_TYPE_FLOAT) {
        fail(ImportErrorKind::InvalidAttribute, path,
             std::string(what) + " must be a float VEC3 accessor");
    }
    const AccessorSpan span = accessor_span(path, model, index, 12, what);
    std::vector<std::array<float, 3>> values(span.count);
    for (std::size_t i = 0; i < span.count; ++i) {
        std::memcpy(values[i].data(), span.data + (span.stride * i), sizeof(values[i]));
    }
    return values;
}

// TEXCOORD_0 as float, or normalized u8/u16 decoded to [0,1].
std::vector<std::array<float, 2>> read_uvs(const std::filesystem::path& path,
                                           const tinygltf::Model& model, int index) {
    const tinygltf::Accessor& accessor = get_accessor(path, model, index, "TEXCOORD_0");
    if (accessor.type != TINYGLTF_TYPE_VEC2) {
        fail(ImportErrorKind::InvalidAttribute, path, "TEXCOORD_0 must be a VEC2 accessor");
    }
    std::size_t element_size = 0;
    switch (accessor.componentType) {
    case TINYGLTF_COMPONENT_TYPE_FLOAT:
        element_size = 8;
        break;
    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
        element_size = 2;
        break;
    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
        element_size = 4;
        break;
    default:
        fail(ImportErrorKind::InvalidAttribute, path,
             "TEXCOORD_0 must be float or normalized unsigned byte/short");
    }
    if (accessor.componentType != TINYGLTF_COMPONENT_TYPE_FLOAT && !accessor.normalized) {
        fail(ImportErrorKind::InvalidAttribute, path, "integer TEXCOORD_0 must be normalized");
    }
    const AccessorSpan span = accessor_span(path, model, index, element_size, "TEXCOORD_0");
    std::vector<std::array<float, 2>> values(span.count);
    for (std::size_t i = 0; i < span.count; ++i) {
        const std::uint8_t* element = span.data + (span.stride * i);
        switch (accessor.componentType) {
        case TINYGLTF_COMPONENT_TYPE_FLOAT:
            values[i] = {load_unaligned<float>(element), load_unaligned<float>(element + 4)};
            break;
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
            values[i] = {static_cast<float>(element[0]) / 255.0F,
                         static_cast<float>(element[1]) / 255.0F};
            break;
        default:
            values[i] = {static_cast<float>(load_unaligned<std::uint16_t>(element)) / 65535.0F,
                         static_cast<float>(load_unaligned<std::uint16_t>(element + 2)) / 65535.0F};
            break;
        }
    }
    return values;
}

// TANGENT as float VEC4 (xyz + handedness w). A wrong accessor shape or element count is a
// malformed file like NORMAL; whether the values are usable is the caller's decision.
std::vector<Tangent> read_tangents(const std::filesystem::path& path, const tinygltf::Model& model,
                                   int index, std::size_t expected_count) {
    const tinygltf::Accessor& accessor = get_accessor(path, model, index, "TANGENT");
    if (accessor.type != TINYGLTF_TYPE_VEC4 ||
        accessor.componentType != TINYGLTF_COMPONENT_TYPE_FLOAT) {
        fail(ImportErrorKind::InvalidAttribute, path, "TANGENT must be a float VEC4 accessor");
    }
    const AccessorSpan span = accessor_span(path, model, index, 16, "TANGENT");
    if (span.count != expected_count) {
        fail(ImportErrorKind::InvalidAttribute, path,
             "TANGENT has " + std::to_string(span.count) + " elements but POSITION has " +
                 std::to_string(expected_count));
    }
    std::vector<Tangent> values(span.count);
    for (std::size_t i = 0; i < span.count; ++i) {
        std::memcpy(values[i].data(), span.data + (span.stride * i), sizeof(Tangent));
    }
    return values;
}

// rhi's Vulkan backend hardcodes VK_INDEX_TYPE_UINT32, so every glTF index type is widened.
std::vector<std::uint32_t> read_indices(const std::filesystem::path& path,
                                        const tinygltf::Model& model, int index) {
    const tinygltf::Accessor& accessor = get_accessor(path, model, index, "index");
    if (accessor.type != TINYGLTF_TYPE_SCALAR) {
        fail(ImportErrorKind::Malformed, path, "an index accessor must be SCALAR");
    }
    std::size_t element_size = 0;
    switch (accessor.componentType) {
    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
        element_size = 1;
        break;
    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
        element_size = 2;
        break;
    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT:
        element_size = 4;
        break;
    default:
        fail(ImportErrorKind::Malformed, path,
             "an index accessor must be unsigned byte, short or int");
    }
    const AccessorSpan span = accessor_span(path, model, index, element_size, "index");
    std::vector<std::uint32_t> indices(span.count);
    for (std::size_t i = 0; i < span.count; ++i) {
        const std::uint8_t* element = span.data + (span.stride * i);
        switch (element_size) {
        case 1:
            indices[i] = *element;
            break;
        case 2:
            indices[i] = load_unaligned<std::uint16_t>(element);
            break;
        default:
            indices[i] = load_unaligned<std::uint32_t>(element);
            break;
        }
    }
    return indices;
}

// Local-space min/max of the positions. Empty input or any non-finite coordinate yields the
// default `valid = false`, so a consumer never frames garbage.
MeshBounds compute_bounds(const std::vector<std::array<float, 3>>& positions) {
    if (positions.empty()) {
        return {};
    }
    core::Vec3 lo{positions.front()[0], positions.front()[1], positions.front()[2]};
    core::Vec3 hi = lo;
    for (const auto& position : positions) {
        const core::Vec3 p{position[0], position[1], position[2]};
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) {
            return {};
        }
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    return MeshBounds{.min = lo, .max = hi, .valid = true};
}

MeshBounds union_bounds(const std::vector<SubMesh>& sub_meshes) {
    MeshBounds result;
    for (std::size_t i = 0; i < sub_meshes.size(); ++i) {
        const MeshBounds& bounds = sub_meshes[i].bounds;
        if (!bounds.valid) {
            return {};
        }
        if (i == 0) {
            result = bounds;
        } else {
            result.min = glm::min(result.min, bounds.min);
            result.max = glm::max(result.max, bounds.max);
        }
    }
    return result;
}

// Appends one primitive to the shared buffers and returns its sub-mesh table entry.
SubMesh append_primitive(const std::filesystem::path& path, const tinygltf::Model& model,
                         const tinygltf::Primitive& primitive, Geometry& geometry) {
    if (primitive.mode != -1 && primitive.mode != TINYGLTF_MODE_TRIANGLES) {
        fail(ImportErrorKind::PrimitiveMode, path,
             "primitive mode " + std::to_string(primitive.mode) + " is not TRIANGLES");
    }
    const auto position_it = primitive.attributes.find("POSITION");
    if (position_it == primitive.attributes.end()) {
        fail(ImportErrorKind::InvalidAttribute, path, "a primitive has no POSITION attribute");
    }
    const std::vector<std::array<float, 3>> positions =
        read_vec3(path, model, position_it->second, "POSITION");

    std::vector<std::array<float, 3>> normals;
    const auto normal_it = primitive.attributes.find("NORMAL");
    const bool has_normals = normal_it != primitive.attributes.end();
    if (has_normals) {
        normals = read_vec3(path, model, normal_it->second, "NORMAL");
        if (normals.size() != positions.size()) {
            fail(ImportErrorKind::InvalidAttribute, path,
                 "NORMAL has " + std::to_string(normals.size()) + " elements but POSITION has " +
                     std::to_string(positions.size()));
        }
    }
    std::vector<std::array<float, 2>> uvs(positions.size(), {0.0F, 0.0F});
    const auto uv_it = primitive.attributes.find("TEXCOORD_0");
    const bool has_uvs = uv_it != primitive.attributes.end();
    if (has_uvs) {
        uvs = read_uvs(path, model, uv_it->second);
        if (uvs.size() != positions.size()) {
            fail(ImportErrorKind::InvalidAttribute, path,
                 "TEXCOORD_0 has " + std::to_string(uvs.size()) + " elements but POSITION has " +
                     std::to_string(positions.size()));
        }
    }
    const auto tangent_it = primitive.attributes.find("TANGENT");

    std::vector<std::uint32_t> indices;
    if (primitive.indices >= 0) {
        indices = read_indices(path, model, primitive.indices);
        for (const std::uint32_t value : indices) {
            if (value >= positions.size()) {
                fail(ImportErrorKind::IndexOutOfRange, path,
                     "index " + std::to_string(value) + " addresses a vertex of a primitive with " +
                         std::to_string(positions.size()) + " vertices");
            }
        }
    } else {
        if (positions.size() > std::numeric_limits<std::uint32_t>::max()) {
            fail(ImportErrorKind::InvalidPrimitive, path, "a primitive has too many vertices");
        }
        indices.resize(positions.size());
        for (std::size_t i = 0; i < indices.size(); ++i) {
            indices[i] = static_cast<std::uint32_t>(i);
        }
    }
    if (indices.empty() || indices.size() % 3 != 0) {
        fail(ImportErrorKind::InvalidPrimitive, path,
             "a primitive has " + std::to_string(indices.size()) +
                 " indices, which is not a positive multiple of 3");
    }

    const MeshBounds bounds = compute_bounds(positions);

    // The primitive's vertex arrays before tangent generation. With NORMAL absent glTF requires
    // flat normals: de-index so every triangle owns its three vertices and its face normal
    // (counter-clockwise front faces).
    std::vector<std::array<float, 3>> source_positions;
    std::vector<std::array<float, 3>> source_normals;
    std::vector<std::array<float, 2>> source_uvs;
    if (has_normals) {
        source_positions = positions;
        source_normals = std::move(normals);
        source_uvs = std::move(uvs);
    } else {
        source_positions.reserve(indices.size());
        source_normals.reserve(indices.size());
        source_uvs.reserve(indices.size());
        for (std::size_t t = 0; t < indices.size(); t += 3) {
            const auto& a = positions[indices[t]];
            const auto& b = positions[indices[t + 1]];
            const auto& c = positions[indices[t + 2]];
            const core::Vec3 face = glm::cross(core::Vec3{b[0] - a[0], b[1] - a[1], b[2] - a[2]},
                                               core::Vec3{c[0] - a[0], c[1] - a[1], c[2] - a[2]});
            const float length = glm::length(face);
            // A degenerate (zero-area or non-finite) triangle has no face direction; +Y is the
            // arbitrary, finite choice.
            const core::Vec3 normal = (std::isfinite(length) && length > 0.0F)
                                          ? face / length
                                          : core::Vec3{0.0F, 1.0F, 0.0F};
            for (std::size_t corner = 0; corner < 3; ++corner) {
                const std::uint32_t source = indices[t + corner];
                source_positions.push_back(positions[source]);
                source_normals.push_back({normal.x, normal.y, normal.z});
                source_uvs.push_back(uvs[source]);
            }
        }
        for (std::size_t i = 0; i < indices.size(); ++i) {
            indices[i] = static_cast<std::uint32_t>(i);
        }
    }

    // Tangents (ADR-0021 section 5): a usable supplied TANGENT (only meaningful with the file's own
    // normals) is kept as is; otherwise MikkTSpace generates them from the positions, normals and
    // UVs, which may split vertices whose faces disagree; a primitive without UVs has none.
    std::vector<std::array<float, 3>> out_positions;
    std::vector<MeshAttributeVertex> attributes;
    const auto append_vertex = [&](std::uint32_t source, const Tangent& tangent) {
        out_positions.push_back(source_positions[source]);
        attributes.push_back(
            MeshAttributeVertex{.normal = {source_normals[source][0], source_normals[source][1],
                                           source_normals[source][2]},
                                .uv = {source_uvs[source][0], source_uvs[source][1]},
                                .tangent = {tangent[0], tangent[1], tangent[2], tangent[3]}});
    };
    const auto supplied = tangent_it != primitive.attributes.end() && has_normals
                              ? read_tangents(path, model, tangent_it->second, positions.size())
                              : std::vector<Tangent>{};
    const bool use_supplied =
        !supplied.empty() && std::ranges::all_of(supplied, is_usable_supplied_tangent);
    if (!supplied.empty() && !use_supplied) {
        ++geometry.unusable_tangent_primitives;
    }
    if (use_supplied) {
        for (std::size_t i = 0; i < source_positions.size(); ++i) {
            append_vertex(static_cast<std::uint32_t>(i), supplied[i]);
        }
    } else if (has_uvs) {
        const TangentMesh generated =
            generate_tangents(source_positions, source_normals, source_uvs, indices);
        out_positions.reserve(generated.source.size());
        attributes.reserve(generated.source.size());
        for (std::size_t i = 0; i < generated.source.size(); ++i) {
            append_vertex(generated.source[i], generated.tangents[i]);
        }
        indices = generated.indices;
    } else {
        for (std::size_t i = 0; i < source_positions.size(); ++i) {
            append_vertex(static_cast<std::uint32_t>(i), Tangent{});
        }
    }

    // draw_indexed passes vertexOffset = 0, so indices are rebased to absolute vertex indices.
    const std::uint64_t base = geometry.positions.size();
    if (base + out_positions.size() > std::numeric_limits<std::uint32_t>::max() ||
        geometry.indices.size() + indices.size() > std::numeric_limits<std::uint32_t>::max()) {
        fail(ImportErrorKind::InvalidPrimitive, path,
             "the model has more vertices or indices than a 32-bit index buffer addresses");
    }
    const SubMesh sub_mesh{.first_index = static_cast<std::uint32_t>(geometry.indices.size()),
                           .index_count = static_cast<std::uint32_t>(indices.size()),
                           .bounds = bounds};
    geometry.positions.insert(geometry.positions.end(), out_positions.begin(), out_positions.end());
    geometry.attributes.insert(geometry.attributes.end(), attributes.begin(), attributes.end());
    for (const std::uint32_t value : indices) {
        geometry.indices.push_back(static_cast<std::uint32_t>(base) + value);
    }
    return sub_mesh;
}

bool finite(const std::vector<double>& values) {
    return std::ranges::all_of(values, [](double v) { return std::isfinite(v); });
}

// Local TRS of a glTF node: its `matrix` decomposed, or its translation/rotation/scale.
void read_node_transform(const std::filesystem::path& path, const tinygltf::Node& node,
                         ModelNode& out) {
    const bool has_matrix = !node.matrix.empty();
    const bool sizes_ok = (node.matrix.empty() || node.matrix.size() == 16) &&
                          (node.translation.empty() || node.translation.size() == 3) &&
                          (node.rotation.empty() || node.rotation.size() == 4) &&
                          (node.scale.empty() || node.scale.size() == 3);
    if (!sizes_ok || !finite(node.matrix) || !finite(node.translation) || !finite(node.rotation) ||
        !finite(node.scale)) {
        fail(ImportErrorKind::Malformed, path,
             "node '" + node.name + "' has a malformed or non-finite transform");
    }
    if (has_matrix) {
        glm::mat4 matrix(1.0F);
        for (std::size_t column = 0; column < 4; ++column) {
            for (std::size_t row = 0; row < 4; ++row) {
                matrix[static_cast<glm::length_t>(column)][static_cast<glm::length_t>(row)] =
                    static_cast<float>(node.matrix[(column * 4) + row]);
            }
        }
        out.translation = core::Vec3(matrix[3]);
        core::Vec3 axes[3] = {core::Vec3(matrix[0]), core::Vec3(matrix[1]), core::Vec3(matrix[2])};
        core::Vec3 scale{glm::length(axes[0]), glm::length(axes[1]), glm::length(axes[2])};
        // A reflection (negative determinant) is carried on the X scale.
        if (glm::determinant(glm::mat3(axes[0], axes[1], axes[2])) < 0.0F) {
            scale.x = -scale.x;
        }
        out.scale = scale;
        if (glm::length(axes[0]) > 0.0F && glm::length(axes[1]) > 0.0F &&
            glm::length(axes[2]) > 0.0F) {
            const glm::mat3 rotation(axes[0] / scale.x, axes[1] / scale.y, axes[2] / scale.z);
            out.rotation = glm::normalize(glm::quat_cast(rotation));
        }
        return;
    }
    if (node.translation.size() == 3) {
        out.translation = core::Vec3(static_cast<float>(node.translation[0]),
                                     static_cast<float>(node.translation[1]),
                                     static_cast<float>(node.translation[2]));
    }
    if (node.rotation.size() == 4) {
        const glm::quat rotation(
            static_cast<float>(node.rotation[3]), static_cast<float>(node.rotation[0]),
            static_cast<float>(node.rotation[1]), static_cast<float>(node.rotation[2]));
        const float length = glm::length(rotation);
        if (length > 0.0F) {
            out.rotation = rotation / length;
        }
    }
    if (node.scale.size() == 3) {
        out.scale = core::Vec3(static_cast<float>(node.scale[0]), static_cast<float>(node.scale[1]),
                               static_cast<float>(node.scale[2]));
    }
}

struct ParsedModel {
    Geometry geometry;
    std::vector<ModelNode> nodes;
    std::vector<std::string> warnings;
    // False when only validating (inspect_gltf_model): the import that follows logs them.
    bool log_warnings = true;
};

void warn(ParsedModel& parsed, const std::filesystem::path& path, std::string message) {
    if (parsed.log_warnings) {
        AURORE_LOG_WARN("Assets", "{}: {}", to_utf8(path), message);
    }
    parsed.warnings.push_back(std::move(message));
}

tinygltf::Model load_model(const std::filesystem::path& path,
                           const std::vector<std::uint8_t>& bytes, std::string& tinygltf_warning) {
    tinygltf::TinyGLTF loader;
    loader.SetImageLoader(&ignore_image, nullptr);
    tinygltf::Model model;
    std::string err;
    const std::string base_dir = to_utf8(path.parent_path());
    const bool loaded =
        is_glb(bytes)
            ? loader.LoadBinaryFromMemory(&model, &err, &tinygltf_warning, bytes.data(),
                                          static_cast<unsigned int>(bytes.size()), base_dir)
            : loader.LoadASCIIFromString(&model, &err, &tinygltf_warning,
                                         reinterpret_cast<const char*>(bytes.data()),
                                         static_cast<unsigned int>(bytes.size()), base_dir);
    if (!loaded) {
        fail(ImportErrorKind::Malformed, path, trimmed(err));
    }
    return model;
}

// Whole-file refusals (ADR-0019 section 3, "Errors"); anything used or not.
void reject_unsupported(const std::filesystem::path& path, const tinygltf::Model& model) {
    if (!model.extensionsRequired.empty()) {
        std::string names;
        for (const std::string& name : model.extensionsRequired) {
            names += (names.empty() ? "" : ", ") + name;
        }
        fail(ImportErrorKind::RequiredExtension, path,
             "the file requires " + names + " (the supported set is empty)");
    }
    if (!model.skins.empty() || std::ranges::any_of(model.nodes, [](const tinygltf::Node& node) {
            return node.skin >= 0;
        })) {
        fail(ImportErrorKind::Skin, path, "the file contains a skin");
    }
    if (!model.animations.empty()) {
        fail(ImportErrorKind::Animation, path, "the file contains animations");
    }
    for (const tinygltf::Mesh& mesh : model.meshes) {
        for (const tinygltf::Primitive& primitive : mesh.primitives) {
            if (!primitive.targets.empty()) {
                fail(ImportErrorKind::MorphTargets, path,
                     "mesh '" + mesh.name + "' has morph targets");
            }
        }
    }
}

// Roots: the default scene, else scene 0, else every parentless node.
std::vector<int> scene_roots(const std::filesystem::path& path, const tinygltf::Model& model) {
    if (!model.scenes.empty()) {
        const int scene_index = model.defaultScene >= 0 ? model.defaultScene : 0;
        if (static_cast<std::size_t>(scene_index) >= model.scenes.size()) {
            fail(ImportErrorKind::Malformed, path, "the default scene index is out of range");
        }
        return model.scenes[static_cast<std::size_t>(scene_index)].nodes;
    }
    const std::size_t node_count = model.nodes.size();
    std::vector<bool> has_parent(node_count, false);
    for (const tinygltf::Node& node : model.nodes) {
        for (const int child : node.children) {
            if (child >= 0 && static_cast<std::size_t>(child) < node_count) {
                has_parent[static_cast<std::size_t>(child)] = true;
            }
        }
    }
    std::vector<int> roots;
    for (std::size_t i = 0; i < node_count; ++i) {
        if (!has_parent[i]) {
            roots.push_back(static_cast<int>(i));
        }
    }
    return roots;
}

// The imported node tree and what it references.
struct NodeWalk {
    std::vector<ModelNode> nodes;
    std::vector<int> mesh_of; // glTF mesh index of each output node, -1 for none
    std::vector<bool> mesh_used;
    std::size_t camera_nodes = 0;
};

// Depth-first pre-order walk of the roots (a parent always precedes its children). A file with
// meshes but no nodes at all gets one root per mesh, so its geometry still imports.
NodeWalk walk_nodes(const std::filesystem::path& path, const tinygltf::Model& model) {
    NodeWalk walk;
    walk.mesh_used.assign(model.meshes.size(), false);
    const std::size_t node_count = model.nodes.size();

    if (node_count == 0) {
        for (std::size_t i = 0; i < model.meshes.size(); ++i) {
            ModelNode out;
            out.name = model.meshes[i].name;
            walk.nodes.push_back(std::move(out));
            walk.mesh_of.push_back(static_cast<int>(i));
            walk.mesh_used[i] = true;
        }
    }

    struct Pending {
        int node;
        std::int32_t parent;
    };
    std::vector<Pending> stack;
    const std::vector<int> roots = scene_roots(path, model);
    for (auto it = roots.rbegin(); it != roots.rend(); ++it) {
        stack.push_back({.node = *it, .parent = -1});
    }
    std::vector<bool> visited(node_count, false);
    while (!stack.empty()) {
        const Pending item = stack.back();
        stack.pop_back();
        if (item.node < 0 || static_cast<std::size_t>(item.node) >= node_count) {
            fail(ImportErrorKind::Malformed, path, "a node index is out of range");
        }
        const auto node_index = static_cast<std::size_t>(item.node);
        if (visited[node_index]) {
            fail(ImportErrorKind::Malformed, path,
                 "node " + std::to_string(item.node) +
                     " is reached twice (several parents or a cycle)");
        }
        visited[node_index] = true;
        const tinygltf::Node& node = model.nodes[node_index];

        ModelNode out;
        out.name = node.name;
        out.parent = item.parent;
        read_node_transform(path, node, out);
        if (node.mesh >= 0) {
            if (static_cast<std::size_t>(node.mesh) >= model.meshes.size()) {
                fail(ImportErrorKind::Malformed, path,
                     "node '" + node.name + "' references a mesh that does not exist");
            }
            walk.mesh_used[static_cast<std::size_t>(node.mesh)] = true;
        }
        if (node.camera >= 0) {
            ++walk.camera_nodes;
        }
        const auto output_index = static_cast<std::int32_t>(walk.nodes.size());
        walk.nodes.push_back(std::move(out));
        walk.mesh_of.push_back(node.mesh);
        for (auto it = node.children.rbegin(); it != node.children.rend(); ++it) {
            stack.push_back({.node = *it, .parent = output_index});
        }
    }
    return walk;
}

// Geometry of every used mesh, once, in glTF mesh order; fills each node's sub-mesh indices.
void collect_geometry(const std::filesystem::path& path, const tinygltf::Model& model,
                      NodeWalk& walk, Geometry& geometry) {
    std::vector<std::vector<std::uint32_t>> mesh_sub_meshes(model.meshes.size());
    for (std::size_t m = 0; m < model.meshes.size(); ++m) {
        if (!walk.mesh_used[m]) {
            continue;
        }
        for (const tinygltf::Primitive& primitive : model.meshes[m].primitives) {
            const SubMesh sub_mesh = append_primitive(path, model, primitive, geometry);
            mesh_sub_meshes[m].push_back(static_cast<std::uint32_t>(geometry.sub_meshes.size()));
            geometry.sub_meshes.push_back(sub_mesh);
        }
    }
    if (geometry.sub_meshes.empty()) {
        fail(ImportErrorKind::NoGeometry, path, "no imported node carries a mesh with primitives");
    }
    for (std::size_t n = 0; n < walk.nodes.size(); ++n) {
        if (walk.mesh_of[n] >= 0) {
            walk.nodes[n].sub_meshes = mesh_sub_meshes[static_cast<std::size_t>(walk.mesh_of[n])];
        }
    }
}

// Non-fatal findings (the file still imports).
void collect_warnings(const std::filesystem::path& path, const tinygltf::Model& model,
                      const std::string& tinygltf_warning, ParsedModel& parsed,
                      std::size_t camera_nodes) {
    if (!tinygltf_warning.empty()) {
        warn(parsed, path, "tinygltf: " + trimmed(tinygltf_warning));
    }
    if (!model.cameras.empty() || camera_nodes > 0) {
        warn(parsed, path,
             std::to_string(std::max(model.cameras.size(), camera_nodes)) +
                 " camera(s) ignored; cameras are not imported");
    }
    for (const std::string& name : model.extensionsUsed) {
        warn(parsed, path, "extension " + name + " is not supported and was ignored");
    }
    // A node that neither draws nor groups anything (a camera or light node, an empty).
    std::vector<bool> has_children(parsed.nodes.size(), false);
    for (const ModelNode& node : parsed.nodes) {
        if (node.parent >= 0) {
            has_children[static_cast<std::size_t>(node.parent)] = true;
        }
    }
    std::size_t empty_nodes = 0;
    for (std::size_t n = 0; n < parsed.nodes.size(); ++n) {
        if (parsed.nodes[n].sub_meshes.empty() && !has_children[n]) {
            ++empty_nodes;
        }
    }
    if (empty_nodes > 0) {
        warn(parsed, path,
             std::to_string(empty_nodes) +
                 " node(s) have neither a mesh nor children and are kept as empty entities");
    }
    if (!model.materials.empty() || !model.textures.empty() || !model.images.empty()) {
        std::string note = std::to_string(model.materials.size()) + " material(s), " +
                           std::to_string(model.textures.size()) + " texture(s) and " +
                           std::to_string(model.images.size()) +
                           " image(s) ignored; materials and textures are not imported yet";
        if (parsed.log_warnings) {
            AURORE_LOG_INFO("Assets", "{}: {}", to_utf8(path), note);
        }
        parsed.warnings.push_back(std::move(note));
    }
}

// Everything that can refuse a file happens here, before any GPU buffer exists.
ParsedModel parse_model(const std::filesystem::path& path, const std::vector<std::uint8_t>& bytes,
                        bool log_warnings) {
    if (bytes.size() > std::numeric_limits<unsigned int>::max()) {
        fail(ImportErrorKind::Malformed, path, "the file is larger than 4 GiB");
    }
    check_external_buffers(path, bytes);

    std::string tinygltf_warning;
    const tinygltf::Model model = load_model(path, bytes, tinygltf_warning);
    reject_unsupported(path, model);

    ParsedModel parsed;
    parsed.log_warnings = log_warnings;
    NodeWalk walk = walk_nodes(path, model);
    collect_geometry(path, model, walk, parsed.geometry);
    if (parsed.geometry.unusable_tangent_primitives != 0) {
        warn(parsed, path,
             std::to_string(parsed.geometry.unusable_tangent_primitives) +
                 " primitive(s) have a TANGENT attribute with a non-finite or zero tangent or a "
                 "handedness other than +1/-1; their tangents were generated instead (or left "
                 "empty where the primitive has no TEXCOORD_0)");
    }
    parsed.nodes = std::move(walk.nodes);
    collect_warnings(path, model, tinygltf_warning, parsed, walk.camera_nodes);
    return parsed;
}

// Destroys every buffer created for one import unless release()d, so a failure at any step of
// the upload leaves no GPU resource behind.
class BufferSet {
public:
    explicit BufferSet(rhi::Device& device) : device_(device) {}
    ~BufferSet() {
        for (const rhi::BufferHandle buffer : created_) {
            device_.destroy_buffer(buffer);
        }
    }
    BufferSet(const BufferSet&) = delete;
    BufferSet& operator=(const BufferSet&) = delete;
    BufferSet(BufferSet&&) = delete;
    BufferSet& operator=(BufferSet&&) = delete;

    rhi::BufferHandle upload(const void* data, std::size_t size, rhi::BufferUsage usage) {
        rhi::BufferDesc desc{};
        desc.size = size;
        desc.usage = usage | rhi::BufferUsage::TransferDst;
        desc.memory = rhi::MemoryUsage::GpuOnly;
        const rhi::BufferHandle buffer = device_.create_buffer(desc);
        if (buffer.valid()) {
            created_.push_back(buffer);
        }
        device_.upload_buffer_data(buffer, 0, data, size);
        return buffer;
    }
    void release() noexcept {
        created_.clear();
    }

private:
    rhi::Device& device_;
    std::vector<rhi::BufferHandle> created_;
};

} // namespace

ImportedModel import_gltf_mesh(const std::filesystem::path& path, rhi::Device& device) {
    ParsedModel parsed = parse_model(path, read_file(path), true);
    const Geometry& geometry = parsed.geometry;

    BufferSet buffers(device);
    ImportedModel result;
    result.mesh.vertex_buffer = buffers.upload(
        geometry.positions.data(), geometry.positions.size() * sizeof(geometry.positions.front()),
        rhi::BufferUsage::VertexBuffer);
    result.mesh.index_buffer =
        buffers.upload(geometry.indices.data(), geometry.indices.size() * sizeof(std::uint32_t),
                       rhi::BufferUsage::IndexBuffer);
    result.mesh.attribute_buffer = buffers.upload(
        geometry.attributes.data(), geometry.attributes.size() * sizeof(MeshAttributeVertex),
        rhi::BufferUsage::VertexBuffer);
    buffers.release();

    result.mesh.index_count = static_cast<std::uint32_t>(geometry.indices.size());
    result.mesh.sub_meshes = geometry.sub_meshes;
    result.mesh.bounds = union_bounds(geometry.sub_meshes);
    result.nodes = std::move(parsed.nodes);
    result.warnings = std::move(parsed.warnings);

    AURORE_LOG_INFO("Assets", "Imported {}: {} node(s), {} sub-mesh(es), {} vertices, {} indices",
                    to_utf8(path), result.nodes.size(), result.mesh.sub_meshes.size(),
                    geometry.positions.size(), geometry.indices.size());
    return result;
}

std::vector<std::filesystem::path> inspect_gltf_model(const std::filesystem::path& path) {
    const std::vector<std::uint8_t> bytes = read_file(path);
    static_cast<void>(parse_model(path, bytes, false));

    std::vector<std::filesystem::path> external_files;
    for (const std::string& uri : external_buffer_uris(bytes)) {
        std::filesystem::path file = from_utf8(percent_decode(uri));
        if (std::ranges::find(external_files, file) == external_files.end()) {
            external_files.push_back(std::move(file));
        }
    }
    return external_files;
}

} // namespace aurore::assets
