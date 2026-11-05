#include "material_authoring.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/ecs/components.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <exception>
#include <stdexcept>
#include <system_error>
#include <utility>

#include "menu_bar.hpp"
#include "project_files.hpp"

namespace aurore::editor {

namespace {

constexpr std::size_t kMaxStemBytes = 64;
constexpr unsigned char kAsciiLimit = 0x80U;
// The editor's default material roughness (editor/main.cpp), so a new material looks like it.
constexpr float kNewMaterialRoughness = 0.5F;

AuthoringResult fail(std::string message) {
    AURORE_LOG_ERROR("Editor", "{}", message);
    return AuthoringResult{.ok = false, .message = std::move(message)};
}

AuthoringResult succeed(std::string message) {
    AURORE_LOG_INFO("Editor", "{}", message);
    return AuthoringResult{.ok = true, .message = std::move(message)};
}

bool is_windows_device_name(std::string_view stem) {
    std::string upper(stem);
    std::ranges::transform(upper, upper.begin(),
                           [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    // "CON.x" names the device too: only the part before the first dot counts.
    upper = upper.substr(0, upper.find('.'));
    while (!upper.empty() && upper.back() == ' ') {
        upper.pop_back();
    }
    static constexpr std::array<std::string_view, 4> kPlain = {"CON", "PRN", "AUX", "NUL"};
    if (std::ranges::find(kPlain, upper) != kPlain.end()) {
        return true;
    }
    return upper.size() == 4 && (upper.starts_with("COM") || upper.starts_with("LPT")) &&
           upper[3] >= '1' && upper[3] <= '9';
}

} // namespace

bool AssetMaterialApplier::apply(const assets::AssetId& material,
                                 const assets::MaterialAsset& values) {
    const assets::ResolveResult result = manager_->update_material(material, values);
    if (!result.ok()) {
        AURORE_LOG_ERROR("Editor", "Material {} could not be changed: {}", material.to_string(),
                         result.detail);
        return false;
    }
    return true;
}

std::optional<assets::MaterialAsset>
AssetMaterialApplier::current(const assets::AssetId& material) const {
    const assets::ResidentMaterial* resident = manager_->find_material(material);
    if (resident == nullptr) {
        return std::nullopt;
    }
    return resident->asset;
}

assets::MaterialAsset new_material_defaults() {
    assets::MaterialAsset material;
    material.roughness_factor = kNewMaterialRoughness;
    material.metallic_factor = 0.0F;
    return material;
}

std::optional<std::string> material_file_stem(std::string_view name) {
    while (!name.empty() && name.front() == ' ') {
        name.remove_prefix(1);
    }
    while (!name.empty() && name.back() == ' ') {
        name.remove_suffix(1);
    }
    if (name.empty() || name.size() > kMaxStemBytes || name.front() == '.' || name.back() == '.') {
        return std::nullopt;
    }
    const bool allowed = std::ranges::all_of(name, [](char c) {
        const auto u = static_cast<unsigned char>(c);
        return (std::isalnum(u) != 0 && u < kAsciiLimit) || c == ' ' || c == '_' || c == '-' ||
               c == '.' || c == '(' || c == ')';
    });
    if (!allowed || is_windows_device_name(name)) {
        return std::nullopt;
    }
    return std::string(name);
}

std::string asset_label(const assets::AssetManager& manager, const assets::AssetId& id) {
    if (const assets::CatalogEntry* entry = manager.catalog().find(id)) {
        return entry->relative_path.generic_string();
    }
    return id.to_string();
}

AuthoringResult assign_material(assets::AssetManager& manager, ecs::Registry& registry,
                                EditHistory& history, ecs::Entity entity,
                                const assets::AssetId& material) {
    if (!registry.valid(entity) || !registry.has<ecs::MeshRenderer>(entity)) {
        return fail("Material not assigned: the entity has no mesh to shade");
    }
    const assets::AssetId before = registry.has<ecs::MaterialRef>(entity)
                                       ? registry.get<ecs::MaterialRef>(entity).material
                                       : assets::AssetId::null();
    if (before == material) {
        return succeed("The entity already has that material");
    }
    if (!material.is_null()) {
        const assets::ResolveResult resolved = manager.resolve_material(material);
        if (!resolved.ok()) {
            return fail("Material not assigned: " + asset_label(manager, material) + " cannot be " +
                        "loaded (" + std::string(assets::to_string(resolved.status)) + ": " +
                        resolved.detail + ")");
        }
    }

    if (material.is_null()) {
        registry.remove<ecs::MaterialRef>(entity);
    } else if (registry.has<ecs::MaterialRef>(entity)) {
        registry.get<ecs::MaterialRef>(entity).material = material;
    } else {
        registry.emplace<ecs::MaterialRef>(entity, ecs::MaterialRef{.material = material});
    }
    history.record_material_assignment(entity, before, material);
    return succeed(material.is_null() ? "Material cleared"
                                      : "Assigned " + asset_label(manager, material));
}

AuthoringResult create_and_assign_material(assets::AssetManager& manager, ecs::Registry& registry,
                                           EditHistory& history, ecs::Entity entity,
                                           std::string_view name) {
    if (!registry.valid(entity) || !registry.has<ecs::MeshRenderer>(entity)) {
        return fail("New material not created: the entity has no mesh to shade");
    }
    const std::optional<std::string> stem = material_file_stem(name);
    if (!stem.has_value()) {
        return fail("New material not created: the name must be 1-64 letters, digits, spaces or "
                    "_-.() characters, not start or end with a dot and not be a reserved device "
                    "name");
    }
    assets::AssetId id = assets::AssetId::null();
    try {
        id = manager.create_material_asset(std::filesystem::path("Materials") /
                                               (*stem + std::string(assets::kMaterialFileSuffix)),
                                           new_material_defaults());
    } catch (const std::exception& ex) {
        return fail(std::string("New material not created: ") + ex.what());
    }
    const AuthoringResult assigned = assign_material(manager, registry, history, entity, id);
    if (!assigned.ok) {
        // The file is a valid project asset that could not be shown now; keep it listed.
        return fail("Created " + asset_label(manager, id) + " but " + assigned.message);
    }
    return succeed("Created " + asset_label(manager, id) + " and assigned it");
}

AuthoringResult apply_material_values(assets::AssetManager& manager,
                                      const assets::AssetId& material,
                                      const assets::MaterialAsset& values) {
    const assets::ResolveResult result = manager.update_material(material, values);
    if (!result.ok()) {
        return fail("Material not changed: " + result.detail);
    }
    return AuthoringResult{.ok = true, .message = {}};
}

AuthoringResult set_material_texture(assets::AssetManager& manager, EditHistory& history,
                                     const assets::AssetId& material, assets::TextureSlot slot,
                                     const assets::AssetId& texture) {
    const assets::ResidentMaterial* resident = manager.find_material(material);
    if (resident == nullptr) {
        return fail("Texture not changed: the material is not loaded");
    }
    const assets::MaterialAsset before = resident->asset;
    assets::MaterialAsset edited = before;
    edited.texture(slot) = texture;
    if (edited == before) {
        return succeed("The slot already has that texture");
    }
    const assets::ResolveResult result = manager.update_material(material, edited);
    if (!result.ok()) {
        return fail("Texture not changed: " + result.detail);
    }
    history.record_material(material, before, edited);
    const std::string key(assets::slot_key(slot));
    return succeed(texture.is_null()
                       ? "Cleared the " + key + " texture"
                       : "Set the " + key + " texture to " + asset_label(manager, texture));
}

TextureImport import_texture_file(assets::AssetManager& manager,
                                  const std::filesystem::path& file) {
    TextureImport result;
    CopyLedger ledger;
    try {
        const std::optional<assets::Project>& project = manager.project();
        if (!project.has_value()) {
            throw std::runtime_error("no project is open");
        }
        std::filesystem::path in_project = file;
        if (!is_inside(project->assets_dir(), file)) {
            if (file.filename().empty()) {
                throw std::runtime_error("the file has no name");
            }
            in_project = project->assets_dir() / "Textures" / file.filename();
            std::error_code ec;
            if (std::filesystem::exists(in_project, ec)) {
                throw std::runtime_error(scene_path_to_text(in_project) +
                                         " already exists; choose it from the list instead "
                                         "(nothing was overwritten)");
            }
            // A file that is not a usable image is refused by import_project_texture below,
            // after the copy; the ledger then removes the copy again.
            ledger.make_directories(in_project.parent_path());
            ledger.copy_file(file, in_project);
        }
        result.id = manager.import_project_texture(in_project);
        ledger.release();
    } catch (const std::exception& ex) {
        ledger.rollback();
        result.id = assets::AssetId::null();
        result.error = ex.what();
    }
    return result;
}

AuthoringResult set_material_texture_from_file(assets::AssetManager& manager, EditHistory& history,
                                               const assets::AssetId& material,
                                               assets::TextureSlot slot,
                                               const std::filesystem::path& file) {
    if (manager.find_material(material) == nullptr) {
        return fail("Texture not changed: the material is not loaded");
    }
    const TextureImport imported = import_texture_file(manager, file);
    if (!imported.error.empty()) {
        return fail("Texture not changed: " + imported.error);
    }
    return set_material_texture(manager, history, material, slot, imported.id);
}

MaterialSaveSummary save_dirty_materials(assets::AssetManager& manager) {
    MaterialSaveSummary summary;
    for (const assets::AssetId& id : manager.dirty_materials()) {
        const assets::SaveResult saved = manager.save_material(id);
        if (saved.saved) {
            ++summary.saved;
            AURORE_LOG_INFO("Editor", "Material saved: {}", asset_label(manager, id));
        } else {
            summary.failures.push_back(asset_label(manager, id) + ": " + saved.detail);
            AURORE_LOG_ERROR("Editor", "Material save failed: {}", summary.failures.back());
        }
    }
    return summary;
}

std::vector<std::string> dirty_material_labels(const assets::AssetManager& manager) {
    std::vector<std::string> labels;
    for (const assets::AssetId& id : manager.dirty_materials()) {
        labels.push_back(asset_label(manager, id));
    }
    return labels;
}

} // namespace aurore::editor
