#include "aurore/assets/tangent_generation.hpp"

#include <bit>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <mikktspace.h>
#include <unordered_map>

namespace aurore::assets {

namespace {

bool not_zero(const float value) {
    return std::fabs(value) > std::numeric_limits<float>::min();
}

// The data MikkTSpace's callbacks read and write. Faces are triangles; corner c of face f is
// `indices[f * 3 + c]`.
struct MikkContext {
    std::span<const std::array<float, 3>> positions;
    std::span<const std::array<float, 3>> normals;
    std::span<const std::array<float, 2>> uvs;
    std::span<const std::uint32_t> indices;
    std::vector<Tangent> corner_tangents; // one per index
    std::vector<bool> untouched;          // one per index: left at MikkTSpace's initial tspace
};

const MikkContext& context_of(const SMikkTSpaceContext* context) {
    return *static_cast<const MikkContext*>(context->m_pUserData);
}

std::size_t corner_of(const int face, const int vertex) {
    return (static_cast<std::size_t>(face) * 3) + static_cast<std::size_t>(vertex);
}

int get_num_faces(const SMikkTSpaceContext* context) {
    return static_cast<int>(context_of(context).indices.size() / 3);
}

int get_num_vertices_of_face(const SMikkTSpaceContext*, const int) {
    return 3;
}

void get_position(const SMikkTSpaceContext* context, float out[], const int face,
                  const int vertex) {
    const MikkContext& data = context_of(context);
    const auto& position = data.positions[data.indices[corner_of(face, vertex)]];
    out[0] = position[0];
    out[1] = position[1];
    out[2] = position[2];
}

void get_normal(const SMikkTSpaceContext* context, float out[], const int face, const int vertex) {
    const MikkContext& data = context_of(context);
    const auto& normal = data.normals[data.indices[corner_of(face, vertex)]];
    out[0] = normal[0];
    out[1] = normal[1];
    out[2] = normal[2];
}

// glTF texture coordinates have v pointing down; MikkTSpace (like every OpenGL-convention tool)
// expects v pointing up, so v is flipped. The sign it returns then satisfies the glTF rule
// bitangent = cross(normal, tangent) * w.
void get_tex_coord(const SMikkTSpaceContext* context, float out[], const int face,
                   const int vertex) {
    const MikkContext& data = context_of(context);
    const auto& uv = data.uvs[data.indices[corner_of(face, vertex)]];
    out[0] = uv[0];
    out[1] = 1.0F - uv[1];
}

void set_tspace_basic(const SMikkTSpaceContext* context, const float tangent[], const float sign,
                      const int face, const int vertex) {
    // The callback receives a const context by the C interface's design; the user data is ours.
    auto& data = *static_cast<MikkContext*>(context->m_pUserData);
    data.corner_tangents[corner_of(face, vertex)] = {tangent[0], tangent[1], tangent[2], sign};
}

// MikkTSpace's own tspace callback, used only to learn which corners it left untouched: the
// library initialises every tspace to (1,0,0) / (0,1,0) with unit magnitudes and no orientation.
void set_tspace(const SMikkTSpaceContext* context, const float tangent[], const float bitangent[],
                const float mag_s, const float mag_t, const tbool orientation_preserving,
                const int face, const int vertex) {
    auto& data = *static_cast<MikkContext*>(context->m_pUserData);
    data.untouched[corner_of(face, vertex)] =
        tangent[0] == 1.0F && tangent[1] == 0.0F && tangent[2] == 0.0F && bitangent[0] == 0.0F &&
        bitangent[1] == 1.0F && bitangent[2] == 0.0F && mag_s == 1.0F && mag_t == 1.0F &&
        orientation_preserving == 0; // MikkTSpace's TFALSE (defined only in its .c file)
}

// Whether MikkTSpace could not derive a basis from this triangle itself: its own tests, repeated
// here with the same float expressions (and the v flip of get_tex_coord). A zero UV area, a zero
// position area or a non-finite value makes it degenerate.
bool is_degenerate_face(std::span<const std::array<float, 3>> positions,
                        std::span<const std::array<float, 2>> uvs,
                        std::span<const std::uint32_t> corners) {
    const auto& p0 = positions[corners[0]];
    const auto& p1 = positions[corners[1]];
    const auto& p2 = positions[corners[2]];
    const float u21 = uvs[corners[1]][0] - uvs[corners[0]][0];
    const float v21 = (1.0F - uvs[corners[1]][1]) - (1.0F - uvs[corners[0]][1]);
    const float u31 = uvs[corners[2]][0] - uvs[corners[0]][0];
    const float v31 = (1.0F - uvs[corners[2]][1]) - (1.0F - uvs[corners[0]][1]);
    const float area2 = (u21 * v31) - (v21 * u31);
    if (!not_zero(area2)) {
        return true;
    }
    float length_s = 0.0F;
    float length_t = 0.0F;
    for (std::size_t axis = 0; axis < 3; ++axis) {
        const float d1 = p1[axis] - p0[axis];
        const float d2 = p2[axis] - p0[axis];
        const float os = (v31 * d1) - (v21 * d2);
        const float ot = (-u31 * d1) + (u21 * d2);
        length_s += os * os;
        length_t += ot * ot;
    }
    const float absolute_area = std::fabs(area2);
    return !not_zero(std::sqrt(length_s) / absolute_area) ||
           !not_zero(std::sqrt(length_t) / absolute_area);
}

// A finite, non-degenerate tangent with w = +-1, or {0,0,0,0}.
Tangent sanitized(const Tangent& tangent) {
    const float length_squared =
        (tangent[0] * tangent[0]) + (tangent[1] * tangent[1]) + (tangent[2] * tangent[2]);
    const bool finite = std::isfinite(tangent[0]) && std::isfinite(tangent[1]) &&
                        std::isfinite(tangent[2]) && std::isfinite(tangent[3]);
    if (!finite || !(length_squared > 1.0e-12F)) {
        return {0.0F, 0.0F, 0.0F, 0.0F};
    }
    return {tangent[0], tangent[1], tangent[2], tangent[3] < 0.0F ? -1.0F : 1.0F};
}

// Bit pattern of a tangent with -0 folded into +0, so equal tangents compare equal.
std::array<std::uint32_t, 4> bits_of(const Tangent& tangent) {
    std::array<std::uint32_t, 4> bits{};
    for (std::size_t i = 0; i < 4; ++i) {
        bits[i] = std::bit_cast<std::uint32_t>(tangent[i] == 0.0F ? 0.0F : tangent[i]);
    }
    return bits;
}

struct WeldKey {
    std::uint32_t source = 0;
    std::array<std::uint32_t, 4> bits{};
    friend bool operator==(const WeldKey&, const WeldKey&) noexcept = default;
};

struct WeldKeyHash {
    std::size_t operator()(const WeldKey& key) const noexcept {
        std::size_t hash = std::hash<std::uint32_t>{}(key.source);
        for (const std::uint32_t word : key.bits) {
            hash ^= std::hash<std::uint32_t>{}(word) + 0x9E3779B9U + (hash << 6U) + (hash >> 2U);
        }
        return hash;
    }
};

} // namespace

TangentMesh generate_tangents(std::span<const std::array<float, 3>> positions,
                              std::span<const std::array<float, 3>> normals,
                              std::span<const std::array<float, 2>> uvs,
                              std::span<const std::uint32_t> indices) {
    MikkContext data{.positions = positions,
                     .normals = normals,
                     .uvs = uvs,
                     .indices = indices,
                     .corner_tangents = std::vector<Tangent>(indices.size(), Tangent{}),
                     .untouched = std::vector<bool>(indices.size(), false)};

    SMikkTSpaceInterface callbacks{};
    callbacks.m_getNumFaces = &get_num_faces;
    callbacks.m_getNumVerticesOfFace = &get_num_vertices_of_face;
    callbacks.m_getPosition = &get_position;
    callbacks.m_getNormal = &get_normal;
    callbacks.m_getTexCoord = &get_tex_coord;
    callbacks.m_setTSpaceBasic = &set_tspace_basic;
    callbacks.m_setTSpace = &set_tspace;
    SMikkTSpaceContext context{.m_pInterface = &callbacks, .m_pUserData = &data};
    // A failed generation leaves the corner tangents at {0,0,0,0}: such a mesh gets no basis.
    static_cast<void>(genTangSpaceDefault(&context));

    // A face MikkTSpace cannot derive a basis from (zero UV area or zero position area) joins a
    // neighbouring face's group when it has one; an isolated one comes back with the library's
    // initial tspace, which is an arbitrary vector, not a tangent. Such corners get no basis.
    std::vector<bool> basis_less(indices.size(), false);
    for (std::size_t face = 0; face < indices.size() / 3; ++face) {
        if (!is_degenerate_face(positions, uvs, indices.subspan(face * 3, 3))) {
            continue;
        }
        for (std::size_t corner = face * 3; corner < (face * 3) + 3; ++corner) {
            basis_less[corner] = data.untouched[corner];
        }
    }

    // Re-weld: output vertex i < positions.size() is input vertex i carrying the tangent of the
    // first corner that references it; a later corner with a different tangent adds a duplicate.
    TangentMesh result;
    result.source.resize(positions.size());
    for (std::size_t i = 0; i < positions.size(); ++i) {
        result.source[i] = static_cast<std::uint32_t>(i);
    }
    result.tangents.assign(positions.size(), Tangent{});
    result.indices.resize(indices.size());
    std::vector<bool> assigned(positions.size(), false);
    std::unordered_map<WeldKey, std::uint32_t, WeldKeyHash> welded;
    for (std::size_t corner = 0; corner < indices.size(); ++corner) {
        const std::uint32_t source = indices[corner];
        const Tangent tangent =
            basis_less[corner] ? Tangent{} : sanitized(data.corner_tangents[corner]);
        const WeldKey key{.source = source, .bits = bits_of(tangent)};
        if (!assigned[source]) {
            assigned[source] = true;
            result.tangents[source] = tangent;
            welded.emplace(key, source);
            result.indices[corner] = source;
            continue;
        }
        const auto found = welded.find(key);
        if (found != welded.end()) {
            result.indices[corner] = found->second;
            continue;
        }
        const auto added = static_cast<std::uint32_t>(result.source.size());
        result.source.push_back(source);
        result.tangents.push_back(tangent);
        welded.emplace(key, added);
        result.indices[corner] = added;
    }
    return result;
}

bool is_usable_supplied_tangent(const Tangent& tangent) noexcept {
    const bool finite = std::isfinite(tangent[0]) && std::isfinite(tangent[1]) &&
                        std::isfinite(tangent[2]) && std::isfinite(tangent[3]);
    if (!finite || (tangent[3] != 1.0F && tangent[3] != -1.0F)) {
        return false;
    }
    return ((tangent[0] * tangent[0]) + (tangent[1] * tangent[1]) + (tangent[2] * tangent[2])) >
           1.0e-12F;
}

} // namespace aurore::assets
