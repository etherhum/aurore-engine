#include "builtin_cube.hpp"

namespace aurore::editor {

namespace {

// One face: outward normal `n` and the in-plane axes `u`, `v` with u x v == n, so the corner order
// (-u-v), (+u-v), (+u+v), (-u+v) runs counter-clockwise when seen from outside.
struct Face {
    float n[3];
    float u[3];
    float v[3];
};

constexpr Face kFaces[] = {
    {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}},  // +X: Y x Z
    {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}}, // -X: Z x Y
    {{0, 1, 0}, {0, 0, 1}, {1, 0, 0}},  // +Y: Z x X
    {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}}, // -Y: X x Z
    {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},  // +Z: X x Y
    {{0, 0, -1}, {0, 1, 0}, {1, 0, 0}}, // -Z: Y x X
};

constexpr float kCornerSigns[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
constexpr float kCornerUvs[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};

BuiltinCubeGeometry build_cube() {
    BuiltinCubeGeometry cube{};
    std::size_t vertex = 0;
    std::size_t index = 0;
    for (const Face& face : kFaces) {
        const auto base = static_cast<std::uint32_t>(vertex);
        for (std::size_t corner = 0; corner < 4; ++corner) {
            for (std::size_t axis = 0; axis < 3; ++axis) {
                cube.positions[vertex].pos[axis] =
                    kBuiltinCubeHalfExtent *
                    (face.n[axis] + kCornerSigns[corner][0] * face.u[axis] +
                     kCornerSigns[corner][1] * face.v[axis]);
                cube.attributes[vertex].normal[axis] = face.n[axis];
            }
            cube.attributes[vertex].uv[0] = kCornerUvs[corner][0];
            cube.attributes[vertex].uv[1] = kCornerUvs[corner][1];
            // u grows along the face's `u` axis, so that axis is the tangent. glTF's bitangent
            // points toward decreasing v, i.e. -`v`, while cross(n, u) == v on these faces: the
            // handedness is -1.
            for (std::size_t axis = 0; axis < 3; ++axis) {
                cube.attributes[vertex].tangent[axis] = face.u[axis];
            }
            cube.attributes[vertex].tangent[3] = -1.0F;
            ++vertex;
        }
        for (const std::uint32_t offset : {0U, 1U, 2U, 0U, 2U, 3U}) {
            cube.indices[index++] = base + offset;
        }
    }
    return cube;
}

} // namespace

const BuiltinCubeGeometry& builtin_cube_geometry() {
    static const BuiltinCubeGeometry cube = build_cube();
    return cube;
}

} // namespace aurore::editor
