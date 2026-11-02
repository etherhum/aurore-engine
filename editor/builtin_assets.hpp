#pragma once

// Editor built-in asset identities (spec 0020-project-assets-static-import T001, ADR-0019
// section 2, human-approved 2026-10-15).
//
// Content the editor builds in code (not from a project file) that scenes must still reference
// across launches gets a FIXED AssetId instead of a session-only procedural one, so a scene saved
// with it resolves again after a relaunch (AssetManager::register_builtin_mesh). The value is part
// of the persistent scene contract: never change it, and never reuse it for anything else.

#include <aurore/assets/asset_id.hpp>

namespace aurore::editor {

// The editor's unit cube (+-0.5), minted once as a random UUIDv4 on 2026-10-15.
[[nodiscard]] inline assets::AssetId builtin_cube_id() {
    static const assets::AssetId id =
        assets::AssetId::from_string("555c2936-7c82-4d9a-87d6-af13f7122587");
    return id;
}

// The light markers' meshes (ADR-0020 section 7, 0021:T004), minted once as random UUIDv4 on
// 2026-10-23. Markers are drawn only by the editor and never saved in a scene; the ids are fixed
// so the registrations stay stable, not because a scene refers to them.
[[nodiscard]] inline assets::AssetId builtin_point_marker_id() {
    static const assets::AssetId id =
        assets::AssetId::from_string("7f577556-e5f4-4c8e-a812-16de378f8a82");
    return id;
}

[[nodiscard]] inline assets::AssetId builtin_directional_marker_id() {
    static const assets::AssetId id =
        assets::AssetId::from_string("1a9132cf-94c1-4015-85a7-b9ba0e076788");
    return id;
}

} // namespace aurore::editor
