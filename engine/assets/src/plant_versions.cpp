#include "aurore/assets/plant_versions.hpp"

#include <aurore/core/hash.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <limits>
#include <meshoptimizer.h>
#include <numeric>
#include <span>
#include <tuple>
#include <unordered_map>
#include <utility>

namespace aurore::assets {

namespace {

using Position = std::array<float, 3>;

// Raise it with every change of the code, or of how meshoptimizer is compiled, that changes a
// result. The constants below and the version of meshoptimizer are in plant_versions_key by
// themselves.
constexpr std::uint32_t kAlgorithm = 2;
constexpr std::array<std::size_t, 3> kDivisors{4, 16, 64};
// Below this a version saves nothing worth a draw call.
constexpr std::size_t kLeastTriangles = 16;
// A version must have at most this share of the triangles of the version before it.
constexpr double kWorthwhile = 0.7;
// The simplifier's own result may pass its target by this much before pieces are dropped.
constexpr double kTolerance = 1.1;
// Pieces grow only when the area changed by more than this share.
constexpr double kAreaTolerance = 0.02;
// A part has no version whose area differs by more than this share: it would look thinner.
constexpr double kLargestAreaChange = 0.1;
// A piece this many times as large as the typical one, such as a twig among needles, carries the
// others: it is the last to be dropped and never grows.
constexpr float kLargePiece = 4.0F;
// How much a change of texture coordinates counts against a move, in the simplifier's units.
constexpr float kUvWeight = 0.5F;
constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

// One sub-mesh with its own compact vertices, merged where position and texture coordinates agree:
// the simplifier cannot cross a seam, and a leaf split by its normals would hardly shrink.
struct Part {
    std::vector<Position> positions;
    std::vector<std::array<float, 2>> uvs;
    std::vector<std::uint32_t> source; // the mesh vertex behind each vertex
    std::vector<std::uint32_t> indices;
    std::vector<std::uint32_t> piece; // the piece of each vertex
    std::vector<Position> centres;    // of each piece
    std::vector<bool> large;          // of each piece, see kLargePiece
    std::vector<std::uint32_t> order; // the pieces, the last to be dropped first
};

template <std::size_t N> struct BitsHash {
    std::size_t operator()(const std::array<std::uint32_t, N>& bits) const noexcept {
        std::uint64_t hash = 0xCBF29CE484222325ULL;
        for (const std::uint32_t word : bits) {
            hash = (hash ^ word) * 0x9E3779B97F4A7C15ULL;
            hash ^= hash >> 32U;
        }
        return static_cast<std::size_t>(hash);
    }
};

// -0 and +0 are the same place.
std::uint32_t bits_of(const float value) noexcept {
    return std::bit_cast<std::uint32_t>(value == 0.0F ? 0.0F : value);
}

std::uint32_t root_of(std::vector<std::uint32_t>& parents, std::uint32_t item) {
    while (parents[item] != item) {
        parents[item] = parents[parents[item]];
        item = parents[item];
    }
    return item;
}

// A fixed shuffle: neighbours in the file, often neighbours in the plant, get unrelated ranks.
std::uint64_t shuffled(std::uint64_t value) noexcept {
    value += 0x9E3779B97F4A7C15ULL;
    value = (value ^ (value >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    value = (value ^ (value >> 27U)) * 0x94D049BB133111EBULL;
    return value ^ (value >> 31U);
}

core::Vec3 vector_of(const Position& position) noexcept {
    return {position[0], position[1], position[2]};
}

double triangle_area(const std::vector<Position>& positions,
                     const std::span<const std::uint32_t> triangle) {
    const core::Vec3 a = vector_of(positions[triangle[0]]);
    const core::Vec3 b = vector_of(positions[triangle[1]]);
    const core::Vec3 c = vector_of(positions[triangle[2]]);
    return 0.5 * static_cast<double>(glm::length(glm::cross(b - a, c - a)));
}

// Half of the part's area belongs to pieces of at most this size. A median by number would follow
// tiny pieces that hardly show, such as those of a flower.
float typical_size(const Part& part, const std::vector<float>& sizes) {
    std::vector<double> areas(sizes.size());
    double all = 0.0;
    for (std::size_t corner = 0; corner < part.indices.size(); corner += 3) {
        const double area =
            triangle_area(part.positions, std::span{part.indices}.subspan(corner, 3));
        areas[part.piece[part.indices[corner]]] += area;
        all += area;
    }
    std::vector<std::uint32_t> by_size(sizes.size());
    std::iota(by_size.begin(), by_size.end(), 0U);
    std::ranges::sort(by_size, {}, [&sizes](const std::uint32_t piece) {
        return std::pair{sizes[piece], piece};
    });
    double sum = 0.0;
    for (const std::uint32_t piece : by_size) {
        sum += areas[piece];
        if (sum * 2.0 >= all) {
            return sizes[piece];
        }
    }
    return 0.0F;
}

// Finds the pieces of the part: triangles that share a position belong together.
void find_pieces(Part& part) {
    std::vector<std::uint32_t> parents(part.positions.size());
    std::iota(parents.begin(), parents.end(), 0U);
    std::unordered_map<std::array<std::uint32_t, 3>, std::uint32_t, BitsHash<3>> places;
    places.reserve(part.positions.size());
    for (std::uint32_t vertex = 0; vertex < part.positions.size(); ++vertex) {
        const Position& p = part.positions[vertex];
        const auto place =
            places.try_emplace({bits_of(p[0]), bits_of(p[1]), bits_of(p[2])}, vertex);
        parents[vertex] = place.first->second;
    }
    for (std::size_t corner = 0; corner + 2 < part.indices.size(); corner += 3) {
        const std::uint32_t root = root_of(parents, part.indices[corner]);
        parents[root_of(parents, part.indices[corner + 1])] = root;
        parents[root_of(parents, part.indices[corner + 2])] = root;
    }

    // Numbered by their first vertex, so the numbers depend on the file alone.
    std::vector<std::uint32_t> numbers(part.positions.size(), kNone);
    std::vector<std::pair<Position, Position>> boxes;
    part.piece.resize(part.positions.size());
    for (std::uint32_t vertex = 0; vertex < part.positions.size(); ++vertex) {
        std::uint32_t& number = numbers[root_of(parents, vertex)];
        const Position& p = part.positions[vertex];
        if (number == kNone) {
            number = static_cast<std::uint32_t>(boxes.size());
            boxes.emplace_back(p, p);
        }
        part.piece[vertex] = number;
        for (std::size_t axis = 0; axis < 3; ++axis) {
            boxes[number].first[axis] = std::min(boxes[number].first[axis], p[axis]);
            boxes[number].second[axis] = std::max(boxes[number].second[axis], p[axis]);
        }
    }
    std::vector<float> sizes;
    sizes.reserve(boxes.size());
    part.centres.reserve(boxes.size());
    for (const auto& [low, high] : boxes) {
        sizes.push_back(glm::length(vector_of(high) - vector_of(low)));
        part.centres.push_back(
            {(low[0] + high[0]) * 0.5F, (low[1] + high[1]) * 0.5F, (low[2] + high[2]) * 0.5F});
    }
    const float typical = typical_size(part, sizes);
    part.large.reserve(sizes.size());
    for (const float size : sizes) {
        part.large.push_back(size > typical * kLargePiece);
    }
    part.order.resize(boxes.size());
    std::iota(part.order.begin(), part.order.end(), 0U);
    std::ranges::sort(part.order, {}, [&part](const std::uint32_t piece) {
        return std::tuple{!part.large[piece], shuffled(piece), piece};
    });
}

Part extract_part(const MeshData& mesh, const SubMesh& sub_mesh) {
    Part part;
    std::unordered_map<std::array<std::uint32_t, 5>, std::uint32_t, BitsHash<5>> vertices;
    vertices.reserve(sub_mesh.index_count / 2);
    part.indices.reserve(sub_mesh.index_count);
    for (const std::uint32_t index :
         std::span{mesh.indices}.subspan(sub_mesh.first_index, sub_mesh.index_count)) {
        const Position& p = mesh.positions[index];
        const auto& uv = mesh.attributes[index].uv;
        const auto [entry, added] = vertices.try_emplace(
            {bits_of(p[0]), bits_of(p[1]), bits_of(p[2]), bits_of(uv[0]), bits_of(uv[1])},
            static_cast<std::uint32_t>(part.positions.size()));
        if (added) {
            part.positions.push_back(p);
            part.uvs.push_back({uv[0], uv[1]});
            part.source.push_back(index);
        }
        part.indices.push_back(entry->second);
    }
    find_pieces(part);
    return part;
}

// The area of the triangles in `indices`: of the large pieces and of the others.
struct Areas {
    double large = 0.0;
    double small = 0.0;

    [[nodiscard]] double all() const noexcept {
        return large + small;
    }
};

Areas areas_of(const Part& part, const std::vector<Position>& positions,
               const std::span<const std::uint32_t> indices) {
    Areas areas;
    for (std::size_t corner = 0; corner + 2 < indices.size(); corner += 3) {
        const double area = triangle_area(positions, indices.subspan(corner, 3));
        (part.large[part.piece[indices[corner]]] ? areas.large : areas.small) += area;
    }
    return areas;
}

// One candidate for a version: triangles over the vertices of a Part.
struct Candidate {
    std::vector<std::uint32_t> indices;
    float error = 0.0F; // metres
};

Candidate simplify_surfaces(const Part& part, const std::size_t target_triangles) {
    constexpr std::array uv_weights{kUvWeight, kUvWeight};
    Candidate result;
    result.indices.resize(part.indices.size());
    result.indices.resize(meshopt_simplifyWithAttributes(
        result.indices.data(), part.indices.data(), part.indices.size(),
        part.positions.front().data(), part.positions.size(), sizeof(Position),
        part.uvs.front().data(), sizeof(part.uvs.front()), uv_weights.data(), uv_weights.size(),
        nullptr, target_triangles * 3, std::numeric_limits<float>::max(),
        meshopt_SimplifyErrorAbsolute, &result.error));
    return result;
}

// How many pieces, taken in `part.order`, give about `target` triangles: at most `limit`, so that a
// version never shows a piece that a finer one has dropped.
std::size_t pieces_for(const Part& part, const std::span<const std::uint32_t> indices,
                       const std::size_t target, const std::size_t limit) {
    std::vector<std::size_t> triangles_of(part.order.size());
    for (std::size_t corner = 0; corner < indices.size(); corner += 3) {
        ++triangles_of[part.piece[indices[corner]]];
    }
    std::size_t triangles = 0;
    std::size_t pieces = 0;
    while (pieces < limit && triangles < target) {
        triangles += triangles_of[part.order[pieces]];
        ++pieces;
    }
    return pieces;
}

void keep_pieces(const Part& part, std::vector<std::uint32_t>& indices, const std::size_t count) {
    std::vector<bool> kept(part.order.size());
    for (const std::uint32_t piece : std::span{part.order}.first(count)) {
        kept[piece] = true;
    }
    std::size_t end = 0;
    for (std::size_t corner = 0; corner < indices.size(); corner += 3) {
        if (kept[part.piece[indices[corner]]]) {
            std::copy_n(indices.begin() + static_cast<std::ptrdiff_t>(corner), 3,
                        indices.begin() + static_cast<std::ptrdiff_t>(end));
            end += 3;
        }
    }
    indices.resize(end);
}

// The part's positions after each small piece grew around its centre, inside the part's bounds.
std::vector<Position> grown_positions(const Part& part, const MeshBounds& bounds,
                                      const float growth) {
    std::vector<Position> positions = part.positions;
    for (std::size_t vertex = 0; vertex < positions.size(); ++vertex) {
        if (part.large[part.piece[vertex]]) {
            continue;
        }
        const Position& centre = part.centres[part.piece[vertex]];
        for (std::size_t axis = 0; axis < 3; ++axis) {
            float& value = positions[vertex][axis];
            value = centre[axis] + ((value - centre[axis]) * growth);
            if (bounds.valid) {
                const auto along = static_cast<glm::length_t>(axis);
                value = std::clamp(value, bounds.min[along], bounds.max[along]);
            }
        }
    }
    return positions;
}

// The mean distance that growing moved the vertices of `indices`.
float mean_move(const std::span<const std::uint32_t> indices, const std::vector<Position>& before,
                const std::vector<Position>& after) {
    double sum = 0.0;
    for (const std::uint32_t vertex : indices) {
        sum +=
            static_cast<double>(glm::length(vector_of(after[vertex]) - vector_of(before[vertex])));
    }
    return static_cast<float>(sum / static_cast<double>(indices.size()));
}

bool is_set(const std::atomic<bool>* flag) noexcept {
    return flag != nullptr && flag->load(std::memory_order_relaxed);
}

void make_part_versions(const MeshData& mesh, const std::uint32_t number, PlantVersions& made,
                        const std::atomic<bool>* cancelled) {
    const SubMesh& sub_mesh = mesh.sub_meshes[number];
    if (sub_mesh.index_count / 3 / 4 < kLeastTriangles) {
        return;
    }
    const Part part = extract_part(mesh, sub_mesh);
    const Areas full = areas_of(part, part.positions, part.indices);
    if (full.all() <= 0.0) {
        return;
    }
    const std::size_t full_triangles = part.indices.size() / 3;
    std::size_t previous_triangles = full_triangles;
    std::size_t pieces = part.order.size();
    float previous_error = 0.0F;

    for (const std::size_t divisor : kDivisors) {
        const std::size_t target = full_triangles / divisor;
        if (target < kLeastTriangles || is_set(cancelled)) {
            return;
        }
        Candidate next = simplify_surfaces(part, target);
        const std::size_t simplified = next.indices.size() / 3;
        if (static_cast<double>(simplified) > static_cast<double>(target) * kTolerance) {
            pieces = pieces_for(part, next.indices, target, pieces);
        }
        if (pieces < part.order.size()) {
            keep_pieces(part, next.indices, pieces);
        }
        const std::size_t triangles = next.indices.size() / 3;
        if (triangles == 0 || static_cast<double>(triangles) >
                                  static_cast<double>(previous_triangles) * kWorthwhile) {
            return;
        }

        // Give the lost area back to the small pieces that stay. One surface keeps its place.
        Areas now = areas_of(part, part.positions, next.indices);
        const bool grows = part.order.size() > 1 && now.small > 0.0 &&
                           std::abs((full.small / now.small) - 1.0) > kAreaTolerance;
        std::vector<Position> positions;
        if (grows) {
            positions = grown_positions(part, sub_mesh.bounds,
                                        static_cast<float>(std::sqrt(full.small / now.small)));
            now = areas_of(part, positions, next.indices);
            next.error += mean_move(next.indices, part.positions, positions);
        }
        if (std::abs((now.all() / full.all()) - 1.0) > kLargestAreaChange) {
            return;
        }

        const auto first_index =
            static_cast<std::uint32_t>(mesh.indices.size() + made.indices.size());
        std::vector<std::uint32_t> placed(part.positions.size(), kNone);
        for (const std::uint32_t vertex : next.indices) {
            if (placed[vertex] == kNone) {
                placed[vertex] = part.source[vertex];
                if (grows) {
                    placed[vertex] =
                        static_cast<std::uint32_t>(mesh.positions.size() + made.positions.size());
                    made.positions.push_back(positions[vertex]);
                    made.attributes.push_back(mesh.attributes[part.source[vertex]]);
                }
            }
            made.indices.push_back(placed[vertex]);
        }
        previous_triangles = triangles;
        previous_error = std::max(previous_error, next.error);
        made.versions.push_back({.sub_mesh = number,
                                 .first_index = first_index,
                                 .index_count = static_cast<std::uint32_t>(next.indices.size()),
                                 .error = previous_error});
    }
}

} // namespace

PlantVersions make_plant_versions(const MeshData& mesh, const std::atomic<bool>* cancelled) {
    PlantVersions made;
    if (!mesh.skin.empty()) {
        return made; // the new vertices would have no weights
    }
    for (std::uint32_t number = 0; number < mesh.sub_meshes.size(); ++number) {
        if (is_set(cancelled)) {
            break;
        }
        make_part_versions(mesh, number, made, cancelled);
    }
    return made;
}

std::uint64_t plant_versions_key(const MeshData& mesh) {
    std::uint64_t key = core::kFnv1a64Basis;
    const auto add = [&key](const auto& values) {
        key = core::hash_block(std::as_bytes(std::span(values)), key);
    };
    add(kDivisors);
    add(std::array{kAlgorithm, std::uint32_t{MESHOPTIMIZER_VERSION}});
    add(std::array{kLeastTriangles});
    add(std::array{kWorthwhile, kTolerance, kAreaTolerance, kLargestAreaChange});
    add(std::array{kLargePiece, kUvWeight});
    add(mesh.positions);
    add(mesh.attributes);
    add(mesh.indices);
    for (const SubMesh& part : mesh.sub_meshes) { // field by field: the struct has padding
        add(std::array{part.first_index, part.index_count, std::uint32_t{part.bounds.valid}});
        add(std::array{part.bounds.min, part.bounds.max});
    }
    return key;
}

void add_plant_versions(MeshData& mesh, const PlantVersions& made) {
    mesh.positions.insert(mesh.positions.end(), made.positions.begin(), made.positions.end());
    mesh.attributes.insert(mesh.attributes.end(), made.attributes.begin(), made.attributes.end());
    mesh.indices.insert(mesh.indices.end(), made.indices.begin(), made.indices.end());
    mesh.versions.insert(mesh.versions.end(), made.versions.begin(), made.versions.end());
}

} // namespace aurore::assets
