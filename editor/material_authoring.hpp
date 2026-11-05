#pragma once

// The editor side of material authoring (0022:T005, ADR-0021 section 9). ImGui-free so every
// operation runs under CPU tests with a fake Device. Each operation either completes (and
// records exactly one history step where it changes the scene or a material) or changes nothing
// and says why; none throws for a user-level problem. The Inspector (inspector_panel.cpp) draws
// the widgets and calls these.

#include <aurore/assets/asset_id.hpp>
#include <aurore/assets/asset_manager.hpp>
#include <aurore/assets/material_asset.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "edit_history.hpp"

namespace aurore::editor {

// One line for the Inspector (and the log). `ok == false` means nothing was changed.
struct AuthoringResult {
    bool ok = false;
    std::string message;
};

// The MaterialApplier of the editor: the resident materials of an AssetManager. Undo/redo of a
// MaterialEdit replace the values through AssetManager::update_material (the device slot is
// reused, the material becomes dirty, nothing is written to disk).
class AssetMaterialApplier final : public MaterialApplier {
public:
    explicit AssetMaterialApplier(assets::AssetManager& manager) noexcept : manager_(&manager) {}

    [[nodiscard]] bool apply(const assets::AssetId& material,
                             const assets::MaterialAsset& values) override;
    [[nodiscard]] std::optional<assets::MaterialAsset>
    current(const assets::AssetId& material) const override;

private:
    assets::AssetManager* manager_;
};

// The values of a material made by "New Material": white, a mid-rough dielectric like the
// editor's default material (not the glTF file defaults, whose metallic 1 would make a bare new
// material a black mirror), no textures.
[[nodiscard]] assets::MaterialAsset new_material_defaults();

// The file name stem of a New Material: `name` trimmed of spaces; nullopt when it is empty,
// longer than 64 bytes, starts or ends with '.', or has a character other than ASCII letters,
// digits, space, '_', '-', '.', '(' and ')' (so it is a valid file name on every platform and
// needs no encoding care), or is a Windows reserved device name (CON, NUL, COM1, ...).
[[nodiscard]] std::optional<std::string> material_file_stem(std::string_view name);

// Assigns `material` (the null id: clears the reference) to `entity`, which must have a
// MeshRenderer. A material is made resident first; when it cannot be resolved (missing,
// invalid file, a full device table) nothing changes. One MaterialAssignmentEdit is recorded;
// assigning what the entity already has changes and records nothing.
AuthoringResult assign_material(assets::AssetManager& manager, ecs::Registry& registry,
                                EditHistory& history, ecs::Entity entity,
                                const assets::AssetId& material);

// "New Material": writes `Assets/Materials/<stem>.material.json` with new_material_defaults()
// (an existing file is never overwritten), mints its sidecar, makes it resident and assigns it
// to `entity` as ONE history step (an undo removes the assignment; the file stays, like an
// imported mesh).
AuthoringResult create_and_assign_material(assets::AssetManager& manager, ecs::Registry& registry,
                                           EditHistory& history, ecs::Entity entity,
                                           std::string_view name);

// Applies edited values to a resident material live (a slider drag) WITHOUT recording history:
// the Inspector brackets a drag with EditHistory::begin_material_edit/end_material_edit. Atomic
// (AssetManager::update_material): a refused edit leaves the material unchanged.
AuthoringResult apply_material_values(assets::AssetManager& manager,
                                      const assets::AssetId& material,
                                      const assets::MaterialAsset& values);

// Sets (or, with the null id, clears) one texture slot of a resident material to a texture
// asset of the catalog, as ONE history step. A texture that cannot be resolved (missing, wrong
// kind, undecodable, a full texture table) changes nothing.
AuthoringResult set_material_texture(assets::AssetManager& manager, EditHistory& history,
                                     const assets::AssetId& material, assets::TextureSlot slot,
                                     const assets::AssetId& texture);

// Registers the image file `file` as a texture asset and returns its id. A file already under
// the project's Assets/ is used in place (its sidecar reused or minted); any other file is
// copied to Assets/Textures/<file name> first, never overwriting an existing file. A failure
// leaves the project exactly as it was and returns the cause in `error`.
struct TextureImport {
    assets::AssetId id = assets::AssetId::null();
    std::string error; // empty on success
};
[[nodiscard]] TextureImport import_texture_file(assets::AssetManager& manager,
                                                const std::filesystem::path& file);

// Chooses `file` for a slot: import_texture_file, then set_material_texture. When the slot step
// fails after the file was imported, the copied file and its sidecar stay (they are valid
// project assets; the user can pick them from the list).
AuthoringResult set_material_texture_from_file(assets::AssetManager& manager, EditHistory& history,
                                               const assets::AssetId& material,
                                               assets::TextureSlot slot,
                                               const std::filesystem::path& file);

// The catalog path of an asset ("Materials/Rock051.material.json"), or its id when the catalog
// does not know it. For labels.
[[nodiscard]] std::string asset_label(const assets::AssetManager& manager,
                                      const assets::AssetId& id);

// File > Save for materials (ADR-0021 section 9): writes every dirty resident material
// (AssetManager::save_material). A failure keeps that material's dirty flag and is reported;
// the others are still written. Texture files are never rewritten.
struct MaterialSaveSummary {
    std::size_t saved = 0;
    std::vector<std::string> failures; // one line per material that could not be written
};
MaterialSaveSummary save_dirty_materials(assets::AssetManager& manager);

// One line per dirty material (its catalog path), for the exit report and the Scene panel.
[[nodiscard]] std::vector<std::string> dirty_material_labels(const assets::AssetManager& manager);

} // namespace aurore::editor
