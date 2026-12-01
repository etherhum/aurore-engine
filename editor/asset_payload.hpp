#pragma once

#include <aurore/assets/asset_id.hpp>
#include <aurore/assets/asset_metadata.hpp>

#include <type_traits>

namespace aurore::editor {

// The ImGui drag/drop payload of a browser asset (0023:T004, ADR-0022 section 6). The source is a
// row of the Assets window, the targets are the Viewport and Renderer images. ImGui copies the
// bytes verbatim, so the payload is the id and kind by value: never a catalog pointer, which a
// rescan between the press and the release would leave dangling. The hierarchy keeps its own
// payload type ("AURORE_HIERARCHY_ENTITY") and is not an asset target.
inline constexpr const char* kAssetPayloadType = "AURORE_ASSET";

struct AssetPayload {
    assets::AssetId id = assets::AssetId::null();
    assets::AssetKind kind = assets::AssetKind::Mesh;
};
static_assert(std::is_trivially_copyable_v<AssetPayload>);

// What a drop on a viewport image does with each kind: a mesh creates an entity, a material is
// assigned to the entity under the drop texel, an environment becomes the scene's environment
// (ADR-0023 section 2, one undo step, 0024:T004) and a texture is not accepted (a texture has no
// meaning on the scene; it is assigned in a material slot of the Inspector).
[[nodiscard]] constexpr bool viewport_accepts_asset(assets::AssetKind kind) noexcept {
    return kind == assets::AssetKind::Mesh || kind == assets::AssetKind::Material ||
           kind == assets::AssetKind::Environment;
}

} // namespace aurore::editor
