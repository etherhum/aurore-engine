#include "aurore/assets/asset_manager.hpp"

#include <aurore/core/fs.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <system_error>
#include <utility>

#include "aurore/assets/asset_metadata.hpp"
#include "aurore/assets/gltf_mesh_importer.hpp"

namespace aurore::assets {

std::string_view to_string(ResolveStatus status) noexcept {
    switch (status) {
    case ResolveStatus::Loaded:
        return "Loaded";
    case ResolveStatus::AlreadyLoaded:
        return "AlreadyLoaded";
    case ResolveStatus::NotInCatalog:
        return "NotInCatalog";
    case ResolveStatus::SourceMissing:
        return "SourceMissing";
    case ResolveStatus::ImportFailed:
        return "ImportFailed";
    case ResolveStatus::WrongKind:
        return "WrongKind";
    }
    return "Unknown";
}

namespace {

// The asset manager's import paths keep their exceptions (ADR-0042 Decision 4 converts the
// metadata boundary, not the manager): a metadata error becomes the runtime_error they report.
AssetMetadata sidecar_or_throw(const std::filesystem::path& source_path,
                               const std::string& importer_name, int importer_version,
                               AssetKind kind = AssetKind::Mesh) {
    std::expected<AssetMetadata, core::Error> metadata =
        load_or_create_sidecar(source_path, importer_name, importer_version, kind);
    if (!metadata) {
        throw std::runtime_error(metadata.error().message);
    }
    return std::move(*metadata);
}

} // namespace

namespace {

// "a mesh", "a texture", "an environment": the noun with its article, for the kind messages.
std::string with_article(AssetKind kind) {
    return std::string(kind == AssetKind::Environment ? "an " : "a ") +
           std::string(to_string(kind));
}

using SlotIndices = std::array<std::uint32_t, kTextureSlotCount>;

// The edge of an environment's browser thumbnail: the preview image size of the Assets window.
constexpr std::uint32_t kEnvironmentThumbnailEdge = 128;

constexpr std::size_t slot_index(TextureSlot slot) noexcept {
    return static_cast<std::size_t>(slot);
}

// Every slot unresolved: the record a material is created with before its textures resolve.
SlotIndices unresolved_slots() noexcept {
    SlotIndices indices;
    indices.fill(rhi::kInvalidBindlessIndex);
    return indices;
}

// The device-side parameters of a material (ADR-0021 section 4): the factors of the file and the
// bindless index each of its five slots resolved to (rhi::kInvalidBindlessIndex for an empty or
// unresolved slot, for which the shader uses the slot's neutral value).
materials::MaterialParams params_for(const MaterialAsset& material,
                                     const SlotIndices& texture_indices) {
    materials::MaterialParams params;
    for (std::size_t i = 0; i < material.base_color_factor.size(); ++i) {
        params.albedo[i] = material.base_color_factor[i];
    }
    params.roughness = material.roughness_factor;
    params.metallic = material.metallic_factor;
    params.normal_scale = material.normal_scale;
    params.occlusion_strength = material.occlusion_strength;
    params.base_color_texture = texture_indices[slot_index(TextureSlot::BaseColor)];
    params.normal_texture = texture_indices[slot_index(TextureSlot::Normal)];
    params.roughness_texture = texture_indices[slot_index(TextureSlot::Roughness)];
    params.metallic_texture = texture_indices[slot_index(TextureSlot::Metallic)];
    params.occlusion_texture = texture_indices[slot_index(TextureSlot::Occlusion)];
    // The foliage fields (ADR-0037 section 2): the flags select the shader paths, the cutoff and
    // the translucency weight are read only under their flag.
    params.flags = 0;
    if (material.alpha_mode == AlphaMode::Mask) {
        params.flags |= materials::kMaterialFlagAlphaMask;
    }
    if (material.double_sided) {
        params.flags |= materials::kMaterialFlagDoubleSided;
    }
    if (material.translucency > 0.0F) {
        params.flags |= materials::kMaterialFlagTranslucency;
    }
    params.alpha_cutoff = material.alpha_cutoff;
    params.translucency = material.translucency;
    return params;
}

} // namespace

AssetManager::~AssetManager() {
    for (const auto& [key, texture] : textures_) {
        device_.destroy_texture(texture);
    }
}

void AssetManager::adopt_import(core::AssetId id, ImportedModel model) {
    nodes_.emplace(id, std::move(model.nodes));
    cache_.emplace(id, std::move(model.mesh));
}

core::AssetId AssetManager::load_mesh(const std::filesystem::path& gltf_path) {
    const AssetMetadata metadata = sidecar_or_throw(gltf_path, "gltf_mesh_importer", 1);
    if (metadata.kind != AssetKind::Mesh) {
        throw std::runtime_error("load_mesh: " + core::to_utf8(gltf_path) + " is " +
                                 with_article(metadata.kind) + " asset, not a mesh");
    }

    // Cache hit (R3) - a second load_mesh() call for the same path
    // (same AssetId, since load_or_create_sidecar reads rather than
    // re-mints) skips re-importing/re-uploading entirely.
    if (!cache_.contains(metadata.id)) {
        adopt_import(metadata.id, import_gltf_mesh(gltf_path, device_));
    }

    return metadata.id;
}

core::AssetId AssetManager::register_procedural_mesh(MeshAsset asset) {
    const core::AssetId id = core::AssetId::generate();
    cache_.emplace(id, asset);
    return id;
}

void AssetManager::register_builtin_mesh(core::AssetId id, MeshAsset asset) {
    if (id.is_null()) {
        throw std::invalid_argument("register_builtin_mesh: the null AssetId is not a valid id");
    }
    if (!cache_.emplace(id, asset).second) {
        throw std::invalid_argument("register_builtin_mesh: id is already registered: " +
                                    id.to_string());
    }
}

void AssetManager::open_project(Project project) {
    AssetCatalog catalog = AssetCatalog::scan(project.assets_dir());
    project_ = std::move(project);
    catalog_.replace(std::move(catalog));
    AURORE_LOG_INFO("Assets", "Opened project '{}' ({}): {} catalog entries, {} diagnostics",
                    project_->name, core::to_utf8(project_->root), catalog_.size(),
                    catalog_.diagnostics().size());
}

RescanResult AssetManager::rescan_project() {
    if (!project_) {
        return {.ok = false, .detail = "no project is open"};
    }
    std::optional<AssetCatalog> fresh;
    std::string failure;
    try {
        fresh = AssetCatalog::scan(project_->assets_dir());
    } catch (const std::exception& e) {
        failure = e.what();
    }
    if (!fresh) {
        AURORE_LOG_WARN("Assets", "Rescan of project '{}' failed, the catalog is unchanged: {}",
                        project_->name, failure);
        return {.ok = false, .detail = std::move(failure)};
    }
    catalog_.replace(std::move(*fresh));
    AURORE_LOG_INFO("Assets", "Rescanned project '{}': {} catalog entries, {} diagnostics",
                    project_->name, catalog_.size(), catalog_.diagnostics().size());
    return {.ok = true, .detail = {}};
}

std::optional<ResolveResult> AssetManager::locate(core::AssetId id, AssetKind kind,
                                                  std::filesystem::path& source) const {
    if (!project_) {
        return ResolveResult{.status = ResolveStatus::NotInCatalog,
                             .detail = "no project is open, so " + id.to_string() +
                                       " cannot be resolved"};
    }
    const CatalogEntry* entry = catalog_.find(id);
    if (entry == nullptr) {
        return ResolveResult{.status = ResolveStatus::NotInCatalog,
                             .detail = id.to_string() + " has no sidecar under " +
                                       core::to_utf8(project_->assets_dir()) +
                                       " (stale id or lost sidecar)"};
    }
    if (entry->kind != kind) {
        return ResolveResult{
            .status = ResolveStatus::WrongKind,
            .detail = id.to_string() + " (" + core::to_generic_utf8(entry->relative_path) +
                      ") is " + with_article(entry->kind) + " asset, not " + with_article(kind)};
    }

    std::filesystem::path path = project_->assets_dir() / entry->relative_path;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) {
        return ResolveResult{.status = ResolveStatus::SourceMissing,
                             .detail = "source file for " + id.to_string() +
                                       " is missing: " + core::to_utf8(path)};
    }
    source = std::move(path);
    return std::nullopt;
}

AssetManager::ModelLoad AssetManager::load_model(core::AssetId id) {
    std::filesystem::path source;
    if (const std::optional<ResolveResult> failure = locate(id, AssetKind::Mesh, source)) {
        return {.result = *failure, .model = std::nullopt};
    }

    try {
        return {.result = {.status = ResolveStatus::Loaded, .detail = {}},
                .model = import_gltf_mesh(source, device_)};
    } catch (const std::exception& e) {
        return {.result = {.status = ResolveStatus::ImportFailed,
                           .detail = "importing " + core::to_utf8(source) + " failed: " + e.what()},
                .model = std::nullopt};
    }
}

ResolveResult AssetManager::resolve(core::AssetId id) {
    if (cache_.contains(id)) {
        return {.status = ResolveStatus::AlreadyLoaded, .detail = {}};
    }
    ModelLoad load = load_model(id);
    if (!load.model) {
        return std::move(load.result);
    }
    adopt_import(id, std::move(*load.model));
    return {.status = ResolveStatus::Loaded, .detail = {}};
}

std::optional<core::AssetId>
AssetManager::resolve_path(const std::filesystem::path& relative_path) const {
    if (!project_) {
        return std::nullopt;
    }
    const CatalogEntry* entry = catalog_.find_path(relative_path);
    if (entry == nullptr) {
        return std::nullopt;
    }
    return entry->id;
}

namespace {

// Removes a file this operation created unless dismissed, so a failed operation leaves none.
class NewFileGuard {
public:
    NewFileGuard(std::filesystem::path file, bool existed)
        : file_(std::move(file)), armed_(!existed) {}
    ~NewFileGuard() {
        if (armed_) {
            std::error_code ec;
            std::filesystem::remove(file_, ec);
        }
    }
    NewFileGuard(const NewFileGuard&) = delete;
    NewFileGuard& operator=(const NewFileGuard&) = delete;
    NewFileGuard(NewFileGuard&&) = delete;
    NewFileGuard& operator=(NewFileGuard&&) = delete;
    void dismiss() noexcept {
        armed_ = false;
    }

private:
    std::filesystem::path file_;
    bool armed_;
};

// A regular file under the open project's Assets/ folder: its canonical path and the path
// relative to Assets/.
struct ProjectFile {
    std::filesystem::path path;
    std::filesystem::path relative;
};

// Both sides canonical, so a differently spelled path (case, `..`, a junction) to the same file
// still counts as inside Assets/ and yields the same catalog key a rescan would. Throws
// std::runtime_error (prefixed with `who`) when no project is open, `source` is outside Assets/
// or is not a file.
ProjectFile locate_in_assets(const std::optional<Project>& project,
                             const std::filesystem::path& source, const char* who) {
    if (!project) {
        throw std::runtime_error(std::string(who) + ": no project is open");
    }
    std::error_code ec;
    const std::filesystem::path assets_dir =
        std::filesystem::weakly_canonical(project->assets_dir(), ec);
    const std::filesystem::path canonical_source = std::filesystem::weakly_canonical(source, ec);
    std::filesystem::path relative = canonical_source.lexically_relative(assets_dir);
    if (relative.empty() || *relative.begin() == "..") {
        throw std::runtime_error(std::string(who) + ": " + core::to_utf8(source) +
                                 " is not inside the project's Assets folder " +
                                 core::to_utf8(assets_dir));
    }
    std::filesystem::path path = assets_dir / relative;
    if (!std::filesystem::is_regular_file(path, ec)) {
        throw std::runtime_error(std::string(who) + ": " + core::to_utf8(path) + " is not a file");
    }
    return ProjectFile{.path = std::move(path), .relative = std::move(relative)};
}

} // namespace

ProjectImport AssetManager::import_project_mesh(const std::filesystem::path& source) {
    const ProjectFile file = locate_in_assets(project_, source, "import_project_mesh");
    const std::filesystem::path& path = file.path;
    const std::filesystem::path& relative = file.relative;
    std::error_code ec;

    std::filesystem::path sidecar = path;
    sidecar += ".meta.json";
    NewFileGuard guard(sidecar, std::filesystem::exists(sidecar, ec));

    const AssetMetadata metadata = sidecar_or_throw(path, "gltf_mesh_importer", 1);
    if (metadata.kind != AssetKind::Mesh) {
        throw std::runtime_error("import_project_mesh: " + core::to_utf8(path) + " is " +
                                 with_article(metadata.kind) + " asset, not a mesh");
    }
    const CatalogEntry* existing = catalog_.find(metadata.id);
    if (existing != nullptr && existing->relative_path.lexically_normal() != relative) {
        throw std::runtime_error("import_project_mesh: id " + metadata.id.to_string() + " of " +
                                 core::to_utf8(path) + " is already used by " +
                                 core::to_generic_utf8(existing->relative_path));
    }

    ProjectImport result{.id = metadata.id, .warnings = {}};
    if (!cache_.contains(metadata.id)) {
        ImportedModel model = import_gltf_mesh(path, device_);
        result.warnings = model.warnings;
        adopt_import(metadata.id, std::move(model));
    }
    static_cast<void>(catalog_.add(metadata.id, relative, AssetKind::Mesh));
    guard.dismiss();
    return result;
}

core::AssetId AssetManager::import_project_texture(const std::filesystem::path& source) {
    const ProjectFile file = locate_in_assets(project_, source, "import_project_texture");

    // A file that is not a decodable image is refused before any sidecar exists. The cause is
    // captured and thrown outside the handler: a throw from inside a catch block with temporary
    // strings trips the Windows clang-cl ASan exception-cleanup defect (TD-0005); the same
    // pattern as resolve_texture.
    std::string problem;
    try {
        static_cast<void>(decode_image_file(file.path));
    } catch (const std::exception& e) {
        problem = e.what();
    }
    if (!problem.empty()) {
        throw std::runtime_error("import_project_texture: " + core::to_utf8(file.path) +
                                 " is not a usable PNG or JPEG image: " + problem);
    }

    std::filesystem::path sidecar = file.path;
    sidecar += ".meta.json";
    std::error_code ec;
    NewFileGuard guard(sidecar, std::filesystem::exists(sidecar, ec));

    const AssetMetadata metadata =
        sidecar_or_throw(file.path, "texture_image", 1, AssetKind::Texture);
    if (metadata.kind != AssetKind::Texture) {
        throw std::runtime_error("import_project_texture: " + core::to_utf8(file.path) + " is " +
                                 with_article(metadata.kind) + " asset, not a texture");
    }
    const CatalogEntry* existing = catalog_.find(metadata.id);
    if (existing != nullptr && existing->relative_path.lexically_normal() != file.relative) {
        throw std::runtime_error("import_project_texture: id " + metadata.id.to_string() + " of " +
                                 core::to_utf8(file.path) + " is already used by " +
                                 core::to_generic_utf8(existing->relative_path));
    }
    static_cast<void>(catalog_.add(metadata.id, file.relative, AssetKind::Texture));
    guard.dismiss();
    return metadata.id;
}

core::AssetId AssetManager::import_project_environment(const std::filesystem::path& source) {
    const ProjectFile file = locate_in_assets(project_, source, "import_project_environment");

    // A file decode_hdr_image refuses gets no sidecar. The cause is captured and thrown outside
    // the handler (TD-0005), like import_project_texture.
    std::string problem;
    try {
        static_cast<void>(decode_hdr_image_file(file.path));
    } catch (const std::exception& e) {
        problem = e.what();
    }
    if (!problem.empty()) {
        throw std::runtime_error("import_project_environment: " + core::to_utf8(file.path) +
                                 " is not a usable Radiance environment image: " + problem);
    }

    std::filesystem::path sidecar = file.path;
    sidecar += ".meta.json";
    std::error_code ec;
    NewFileGuard guard(sidecar, std::filesystem::exists(sidecar, ec));

    const AssetMetadata metadata =
        sidecar_or_throw(file.path, "environment_hdr", 1, AssetKind::Environment);
    if (metadata.kind != AssetKind::Environment) {
        throw std::runtime_error("import_project_environment: " + core::to_utf8(file.path) +
                                 " is " + with_article(metadata.kind) +
                                 " asset, not an environment");
    }
    const CatalogEntry* existing = catalog_.find(metadata.id);
    if (existing != nullptr && existing->relative_path.lexically_normal() != file.relative) {
        throw std::runtime_error("import_project_environment: id " + metadata.id.to_string() +
                                 " of " + core::to_utf8(file.path) + " is already used by " +
                                 core::to_generic_utf8(existing->relative_path));
    }
    static_cast<void>(catalog_.add(metadata.id, file.relative, AssetKind::Environment));
    guard.dismiss();
    return metadata.id;
}

const MeshAsset* AssetManager::find(core::AssetId id) const noexcept {
    const auto it = cache_.find(id);
    return it != cache_.end() ? &it->second : nullptr;
}

const std::vector<ModelNode>* AssetManager::find_nodes(core::AssetId id) const noexcept {
    const auto it = nodes_.find(id);
    return it != nodes_.end() ? &it->second : nullptr;
}

AssetManager::TextureLoad AssetManager::load_texture(core::AssetId id, TextureRole role) {
    std::filesystem::path source;
    if (const std::optional<ResolveResult> failure = locate(id, AssetKind::Texture, source)) {
        return {.result = *failure, .texture = {}};
    }

    DecodedImage image;
    std::string problem;
    try {
        image = decode_image_file(source);
    } catch (const std::exception& e) {
        problem = e.what();
    }
    if (!problem.empty()) {
        return {.result = {.status = ResolveStatus::ImportFailed,
                           .detail = "decoding " + core::to_utf8(source) + " failed: " + problem},
                .texture = {}};
    }

    const rhi::TextureDesc desc{.width = image.width,
                                .height = image.height,
                                .format = format_of(role),
                                .generate_mips = true};
    rhi::Texture texture;
    try {
        texture = device_.create_texture(desc, image.rgba8);
    } catch (const std::exception& e) {
        problem = e.what();
    }
    if (!texture.valid()) {
        return {.result = {.status = ResolveStatus::ImportFailed,
                           .detail = "the device could not create the " +
                                     std::to_string(image.width) + "x" +
                                     std::to_string(image.height) + " texture of " +
                                     core::to_utf8(source) +
                                     " (the 1024-texture capacity may be exhausted)" +
                                     (problem.empty() ? std::string() : ": " + problem)},
                .texture = {}};
    }
    return {.result = {.status = ResolveStatus::Loaded, .detail = {}}, .texture = texture};
}

ResolveResult AssetManager::resolve_environment(core::AssetId id) {
    if (environment_ && environment_->id == id) {
        return {.status = ResolveStatus::AlreadyLoaded, .detail = {}};
    }
    std::filesystem::path source;
    if (const std::optional<ResolveResult> failure = locate(id, AssetKind::Environment, source)) {
        return *failure;
    }
    HdrImage image;
    std::string problem;
    try {
        image = decode_hdr_image_file(source);
    } catch (const std::exception& e) {
        problem = e.what();
    }
    if (!problem.empty()) {
        return {.status = ResolveStatus::ImportFailed,
                .detail = "decoding " + core::to_utf8(source) + " failed: " + problem};
    }
    environment_ = ResidentEnvironment{.id = id, .image = std::move(image)};
    return {.status = ResolveStatus::Loaded, .detail = {}};
}

const ResidentEnvironment* AssetManager::find_environment(core::AssetId id) const noexcept {
    return environment_ && environment_->id == id ? &*environment_ : nullptr;
}

AssetManager::TextureLoad AssetManager::load_environment_thumbnail(core::AssetId id) {
    std::filesystem::path source;
    if (const std::optional<ResolveResult> failure = locate(id, AssetKind::Environment, source)) {
        return {.result = *failure, .texture = {}};
    }

    // The resident environment is already decoded; any other one is decoded for this thumbnail
    // only (a browse never replaces the scene's environment).
    HdrImage decoded;
    const HdrImage* image = nullptr;
    std::string problem;
    if (environment_ && environment_->id == id) {
        image = &environment_->image;
    } else {
        try {
            decoded = decode_hdr_image_file(source);
            image = &decoded;
        } catch (const std::exception& e) {
            problem = e.what();
        }
    }
    if (image == nullptr) {
        return {.result = {.status = ResolveStatus::ImportFailed,
                           .detail = "decoding " + core::to_utf8(source) + " failed: " + problem},
                .texture = {}};
    }

    std::vector<std::byte> pixels;
    try {
        pixels = environment_thumbnail_rgba8(*image, kEnvironmentThumbnailEdge);
    } catch (const std::exception& e) {
        problem = e.what();
    }
    rhi::Texture texture;
    if (problem.empty()) {
        const rhi::TextureDesc desc{.width = kEnvironmentThumbnailEdge,
                                    .height = kEnvironmentThumbnailEdge,
                                    .format = rhi::Format::R8G8B8A8_SRGB,
                                    .generate_mips = false};
        try {
            texture = device_.create_texture(desc, pixels);
        } catch (const std::exception& e) {
            problem = e.what();
        }
    }
    if (!texture.valid()) {
        return {.result = {.status = ResolveStatus::ImportFailed,
                           .detail = "the device could not create the thumbnail texture of " +
                                     core::to_utf8(source) +
                                     " (the 1024-texture capacity may be exhausted)" +
                                     (problem.empty() ? std::string() : ": " + problem)},
                .texture = {}};
    }
    return {.result = {.status = ResolveStatus::Loaded, .detail = {}}, .texture = texture};
}

ResolveResult AssetManager::resolve_texture(core::AssetId id, TextureRole role) {
    const TextureKey key{.id = id, .role = role};
    if (textures_.contains(key)) {
        return {.status = ResolveStatus::AlreadyLoaded, .detail = {}};
    }
    TextureLoad load = load_texture(id, role);
    if (load.result.ok()) {
        textures_.emplace(key, load.texture);
    }
    return std::move(load.result);
}

const rhi::Texture* AssetManager::find_texture(core::AssetId id, TextureRole role) const noexcept {
    const auto it = textures_.find(TextureKey{.id = id, .role = role});
    return it != textures_.end() ? &it->second : nullptr;
}

void AssetManager::report_unusable_texture(core::AssetId material, TextureSlot slot,
                                           core::AssetId texture, std::string_view detail) {
    if (reported_textures_.insert(texture).second) {
        AURORE_LOG_WARN(
            "Assets", "Material {}: the {} texture {} cannot be used and the slot stays empty: {}",
            material.to_string(), slot_key(slot), texture.to_string(), detail);
    }
}

std::uint32_t AssetManager::slot_texture_index(core::AssetId material, TextureSlot slot,
                                               core::AssetId texture) {
    if (texture.is_null()) {
        return rhi::kInvalidBindlessIndex;
    }
    const TextureRole role = role_of(slot);
    const ResolveResult resolved = resolve_texture(texture, role);
    if (resolved.ok()) {
        return find_texture(texture, role)->bindless_index;
    }
    report_unusable_texture(material, slot, texture, resolved.detail);
    return rhi::kInvalidBindlessIndex;
}

AssetManager::MaterialLoad AssetManager::load_material(core::AssetId id,
                                                       const SlotTextureResolver& resolver) {
    std::filesystem::path source;
    if (const std::optional<ResolveResult> failure = locate(id, AssetKind::Material, source)) {
        return {.result = *failure, .material = std::nullopt};
    }

    MaterialAsset asset;
    std::string problem;
    try {
        asset = load_material_file(source);
    } catch (const std::exception& e) {
        problem = e.what();
    }
    if (!problem.empty()) {
        return {.result = {.status = ResolveStatus::ImportFailed,
                           .detail = "reading material " + id.to_string() + " failed: " + problem},
                .material = std::nullopt};
    }

    // The table slot is taken before any texture is resolved, so a full material table fails
    // the load without having created anything.
    std::optional<ResidentMaterial> resident;
    try {
        resident.emplace(material_table_, asset, params_for(asset, unresolved_slots()));
    } catch (const std::exception& e) {
        problem = e.what();
    }
    if (!resident) {
        return {.result = {.status = ResolveStatus::ImportFailed,
                           .detail = "no material slot is available for " + id.to_string() +
                                     " (the 256-material capacity may be exhausted): " + problem},
                .material = std::nullopt};
    }

    for (std::size_t i = 0; i < kTextureSlotCount; ++i) {
        resident->texture_indices[i] = resolver(static_cast<TextureSlot>(i), asset.textures[i]);
        if (!asset.textures[i].is_null() &&
            resident->texture_indices[i] == rhi::kInvalidBindlessIndex) {
            resident->unresolved_textures.push_back(asset.textures[i]);
        }
    }
    resident->instance.set_params(params_for(asset, resident->texture_indices));
    return {.result = {.status = ResolveStatus::Loaded, .detail = {}},
            .material = std::move(resident)};
}

ResolveResult AssetManager::resolve_material(core::AssetId id) {
    if (materials_.contains(id)) {
        return {.status = ResolveStatus::AlreadyLoaded, .detail = {}};
    }
    MaterialLoad load = load_material(id, [this, id](TextureSlot slot, core::AssetId texture) {
        return slot_texture_index(id, slot, texture);
    });
    if (!load.material) {
        return std::move(load.result);
    }
    materials_.emplace(id, std::move(*load.material));
    return {.status = ResolveStatus::Loaded, .detail = {}};
}

const ResidentMaterial* AssetManager::find_material(core::AssetId id) const noexcept {
    const auto it = materials_.find(id);
    return it != materials_.end() ? &it->second : nullptr;
}

ResolveResult AssetManager::update_material(core::AssetId id, const MaterialAsset& edited) {
    const auto it = materials_.find(id);
    if (it == materials_.end()) {
        return {.status = ResolveStatus::NotInCatalog,
                .detail = "material " + id.to_string() + " is not resident"};
    }
    std::string problem;
    try {
        validate_material(edited);
    } catch (const std::exception& e) {
        problem = e.what();
    }
    if (!problem.empty()) {
        return {.status = ResolveStatus::ImportFailed,
                .detail = "material " + id.to_string() + " was not changed: " + problem};
    }

    ResidentMaterial& resident = it->second;
    if (edited == resident.asset) {
        return {.status = ResolveStatus::AlreadyLoaded, .detail = {}};
    }

    // Resolve every changed texture before touching the material, so a refusal changes nothing.
    std::array<std::uint32_t, kTextureSlotCount> indices = resident.texture_indices;
    for (std::size_t i = 0; i < kTextureSlotCount; ++i) {
        const core::AssetId texture = edited.textures[i];
        if (texture == resident.asset.textures[i]) {
            continue;
        }
        if (texture.is_null()) {
            indices[i] = rhi::kInvalidBindlessIndex;
            continue;
        }
        const TextureRole role = role_of(static_cast<TextureSlot>(i));
        ResolveResult resolved = resolve_texture(texture, role);
        if (!resolved.ok()) {
            if (std::ranges::find(resident.unresolved_textures, texture) !=
                resident.unresolved_textures.end()) {
                // The file's own unresolvable reference (restored by an undo): the slot stays
                // empty.
                indices[i] = rhi::kInvalidBindlessIndex;
                continue;
            }
            resolved.detail = "material " + id.to_string() + " was not changed: " + resolved.detail;
            return resolved;
        }
        indices[i] = find_texture(texture, role)->bindless_index;
    }

    resident.asset = edited;
    resident.texture_indices = indices;
    resident.instance.set_params(params_for(edited, indices));
    resident.dirty = true;
    if (std::ranges::find(updated_materials_, id) == updated_materials_.end()) {
        updated_materials_.push_back(id);
    }
    return {.status = ResolveStatus::Loaded, .detail = {}};
}

std::vector<core::AssetId> AssetManager::take_updated_materials() {
    return std::exchange(updated_materials_, {});
}

bool AssetManager::material_dirty(core::AssetId id) const noexcept {
    const ResidentMaterial* resident = find_material(id);
    return resident != nullptr && resident->dirty;
}

std::vector<core::AssetId> AssetManager::dirty_materials() const {
    std::vector<core::AssetId> dirty;
    for (const auto& [id, resident] : materials_) {
        if (resident.dirty) {
            dirty.push_back(id);
        }
    }
    // The catalog's own ordering (lossless UTF-8 generic form), so it matches entries_of_kind.
    const auto path_of = [this](core::AssetId id) {
        const CatalogEntry* entry = catalog_.find(id);
        return entry != nullptr ? entry->relative_path.lexically_normal().generic_u8string()
                                : std::u8string();
    };
    std::ranges::sort(
        dirty, [&path_of](core::AssetId a, core::AssetId b) { return path_of(a) < path_of(b); });
    return dirty;
}

namespace {

// The sidecar's content hash records the source file's bytes; after a material is rewritten it
// is refreshed so staleness detection stays truthful. The identity is untouched, and a failure
// only logs (the material file itself is already safely written).
void refresh_sidecar_hash(const std::filesystem::path& source) {
    std::filesystem::path sidecar = source;
    sidecar += ".meta.json";
    try {
        AssetMetadata metadata;
        {
            std::ifstream in(sidecar);
            metadata = nlohmann::json::parse(in).get<AssetMetadata>();
        }
        std::expected<std::string, core::Error> hash = compute_content_hash(source);
        if (!hash) {
            AURORE_LOG_WARN("Assets", "Could not refresh the content hash in {}: {}",
                            core::to_utf8(sidecar), hash.error().message);
            return;
        }
        metadata.content_hash = std::move(*hash);
        if (auto written = core::fs::write_atomic(sidecar, nlohmann::json(metadata).dump(2));
            !written) {
            AURORE_LOG_WARN("Assets", "Could not refresh the content hash in {}: {}",
                            core::to_utf8(sidecar), written.error().message);
        }
    } catch (const std::exception& e) {
        AURORE_LOG_WARN("Assets", "Could not refresh the content hash in {}: {}",
                        core::to_utf8(sidecar), e.what());
    }
}

} // namespace

SaveResult AssetManager::save_material(core::AssetId id) {
    const auto it = materials_.find(id);
    if (it == materials_.end()) {
        return {.saved = false, .detail = "material " + id.to_string() + " is not resident"};
    }
    if (!it->second.dirty) {
        return {.saved = true, .detail = {}};
    }
    const CatalogEntry* entry = project_ ? catalog_.find(id) : nullptr;
    if (entry == nullptr) {
        return {.saved = false,
                .detail = "material " + id.to_string() + " has no file in the open project"};
    }

    const std::filesystem::path path = project_->assets_dir() / entry->relative_path;
    std::string problem;
    try {
        write_material_file(path, it->second.asset);
    } catch (const std::exception& e) {
        problem = e.what();
    }
    if (!problem.empty()) {
        return {.saved = false, .detail = std::move(problem)};
    }
    refresh_sidecar_hash(path);
    it->second.dirty = false;
    return {.saved = true, .detail = {}};
}

core::AssetId AssetManager::create_material_asset(const std::filesystem::path& relative_path,
                                                  const MaterialAsset& material) {
    if (!project_) {
        throw std::runtime_error("create_material_asset: no project is open");
    }
    const std::filesystem::path relative = relative_path.lexically_normal();
    const std::string name = core::to_generic_utf8(relative.filename());
    const bool escapes = std::ranges::any_of(
        relative, [](const std::filesystem::path& part) { return part == ".."; });
    if (relative.empty() || relative.has_root_path() || escapes ||
        name.size() <= kMaterialFileSuffix.size() || !name.ends_with(kMaterialFileSuffix)) {
        throw std::runtime_error("create_material_asset: '" + core::to_generic_utf8(relative_path) +
                                 "' must be a relative path inside Assets/ ending in " +
                                 std::string(kMaterialFileSuffix));
    }

    const std::filesystem::path file = project_->assets_dir() / relative;
    std::filesystem::path sidecar = file;
    sidecar += ".meta.json";
    std::error_code ec;
    if (std::filesystem::exists(file, ec) || std::filesystem::exists(sidecar, ec) ||
        catalog_.find_path(relative) != nullptr) {
        throw std::runtime_error("create_material_asset: " + core::to_utf8(file) +
                                 " already exists");
    }
    validate_material(material);

    std::filesystem::create_directories(file.parent_path(), ec);
    NewFileGuard file_guard(file, false);
    write_material_file(file, material);
    NewFileGuard sidecar_guard(sidecar, false);
    const AssetMetadata metadata = sidecar_or_throw(file, "material_json", 1, AssetKind::Material);
    if (!catalog_.add(metadata.id, relative, AssetKind::Material)) {
        throw std::runtime_error("create_material_asset: id " + metadata.id.to_string() +
                                 " is already in the catalog");
    }
    file_guard.dismiss();
    sidecar_guard.dismiss();
    return metadata.id;
}

} // namespace aurore::assets
