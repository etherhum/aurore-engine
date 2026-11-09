#pragma once

// Session-only built-in meshes for asset previews (ADR-0022 sections 2 and 4): a UV sphere for
// material previews and a unit quad for texture previews. Device-free so the geometry is
// testable; the preview system uploads and registers them (builtin_preview_sphere_id(),
// builtin_preview_quad_id() in builtin_assets.hpp). Unlike the light markers they carry real
// UVs and tangents (glTF convention), because a material preview shows normal maps.

#include "light_marker.hpp"

namespace aurore::editor {

// A UV sphere of radius 0.5 centred on the origin, 32 segments x 16 rings. u runs around +Y
// (phi from +X toward +Z), v from the +Y pole (0) to the -Y pole (1); triangles wind
// counter-clockwise seen from outside.
[[nodiscard]] const MarkerGeometry& preview_sphere_geometry();

// A unit quad in the XY plane facing +Z with corners +-0.5; uv (0,0) is the top-left corner.
[[nodiscard]] const MarkerGeometry& preview_quad_geometry();

} // namespace aurore::editor
