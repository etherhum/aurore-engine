#pragma once

// Editor built-in asset identities (spec 0020-project-assets-static-import T001, ADR-0019
// section 2, human-approved 2026-10-15).
//
// Content the editor builds in code (not from a project file) that scenes must still reference
// across launches gets a FIXED AssetId instead of a session-only procedural one, so a scene saved
// with it resolves again after a relaunch (SceneAssets::register_builtin_mesh). The value is part
// of the persistent scene contract: never change it, and never reuse it for anything else.

#include <aurore/core/asset_id.hpp>

namespace aurore::editor {

// The editor's unit cube (+-0.5), minted once as a random UUIDv4 on 2026-10-15.
[[nodiscard]] inline core::AssetId builtin_cube_id() {
    static const core::AssetId id =
        core::AssetId::from_string("555c2936-7c82-4d9a-87d6-af13f7122587");
    return id;
}

// The light markers' meshes (ADR-0020 section 7, 0021:T004), minted once as random UUIDv4 on
// 2026-10-23. Markers are drawn only by the editor and never saved in a scene; the ids are fixed
// so the registrations stay stable, not because a scene refers to them.
[[nodiscard]] inline core::AssetId builtin_point_marker_id() {
    static const core::AssetId id =
        core::AssetId::from_string("7f577556-e5f4-4c8e-a812-16de378f8a82");
    return id;
}

[[nodiscard]] inline core::AssetId builtin_directional_marker_id() {
    static const core::AssetId id =
        core::AssetId::from_string("1a9132cf-94c1-4015-85a7-b9ba0e076788");
    return id;
}

// The marker of a spot (ADR-0058), minted once as a random UUIDv4 on 2026-12-28.
[[nodiscard]] inline core::AssetId builtin_spot_marker_id() {
    static const core::AssetId id =
        core::AssetId::from_string("de21e32f-de0d-49ce-8399-8b39f2e0c531");
    return id;
}

// The asset previews' built-in sphere and quad (ADR-0022 sections 2 and 4), minted once as random
// UUIDv4 on 2026-11-06. Session-only preview meshes, never saved in a scene.
[[nodiscard]] inline core::AssetId builtin_preview_sphere_id() {
    static const core::AssetId id =
        core::AssetId::from_string("c3b7e5a2-4d19-4f6e-9a08-2e61b7d4f3c9");
    return id;
}

[[nodiscard]] inline core::AssetId builtin_preview_quad_id() {
    static const core::AssetId id =
        core::AssetId::from_string("9e2d4a71-85bc-4c3f-b6a0-d17f58e0a24b");
    return id;
}

} // namespace aurore::editor
