#include "aurore/assets/asset_database.hpp"

#include <aurore/core/fs.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <system_error>
#include <utility>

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

// The import paths report failures as exceptions: a metadata error becomes a runtime_error.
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

// "a mesh", "a texture", "an environment": the noun with its article, for the kind messages.
std::string with_article(AssetKind kind) {
    return std::string(kind == AssetKind::Environment ? "an " : "a ") +
           std::string(to_string(kind));
}

const char* importer_of(AssetKind kind) noexcept {
    switch (kind) {
    case AssetKind::Mesh:
        return "gltf_mesh_importer";
    case AssetKind::Texture:
        return "texture_image";
    case AssetKind::Material:
        return "material_json";
    case AssetKind::Environment:
        return "environment_hdr";
    }
    return "unknown";
}

// Runs `work` and returns the message of what it threw, or an empty string. Callers report the
// cause outside the handler: a throw from inside a catch block with temporary strings trips the
// Windows clang-cl ASan exception-cleanup defect (TD-0005).
template <typename Work> std::string problem_of(Work&& work) {
    try {
        std::forward<Work>(work)();
    } catch (const std::exception& e) {
        return *e.what() != '\0' ? e.what() : "unknown error";
    }
    return {};
}

// `verb` words the failure ("decoding <file> failed: <cause>").
template <typename Decode>
auto read_with(const std::filesystem::path& source, std::string_view verb, Decode&& decode)
    -> LoadResult<decltype(decode(source))> {
    decltype(decode(source)) data;
    if (const std::string problem = problem_of([&] { data = decode(source); }); !problem.empty()) {
        return std::unexpected(ResolveResult{
            .status = ResolveStatus::ImportFailed,
            .detail = std::string(verb) + " " + core::to_utf8(source) + " failed: " + problem});
    }
    return data;
}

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
                             const std::filesystem::path& source, std::string_view who) {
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

LoadResult<ImportedModel> read_mesh(const std::filesystem::path& source) {
    return read_with(source, "importing",
                     [](const std::filesystem::path& path) { return import_gltf_mesh(path); });
}

LoadResult<DecodedImage> read_texture(const std::filesystem::path& source) {
    return read_with(source, "decoding", decode_image_file);
}

LoadResult<HdrImage> read_environment(const std::filesystem::path& source) {
    return read_with(source, "decoding", decode_hdr_image_file);
}

LoadResult<MaterialAsset> read_material(core::AssetId id, const std::filesystem::path& source) {
    MaterialAsset asset;
    if (const std::string problem = problem_of([&] { asset = load_material_file(source); });
        !problem.empty()) {
        return std::unexpected(
            ResolveResult{.status = ResolveStatus::ImportFailed,
                          .detail = "reading material " + id.to_string() + " failed: " + problem});
    }
    return asset;
}

PendingImport::PendingImport(AssetDatabase& database, core::AssetId id, AssetKind kind,
                             std::filesystem::path source, std::filesystem::path relative,
                             std::filesystem::path new_sidecar) noexcept
    : database_(&database), id_(id), kind_(kind), source_(std::move(source)),
      relative_(std::move(relative)), new_sidecar_(std::move(new_sidecar)) {}

PendingImport::PendingImport(PendingImport&& other) noexcept
    : database_(other.database_), id_(other.id_), kind_(other.kind_),
      source_(std::move(other.source_)), relative_(std::move(other.relative_)),
      new_sidecar_(std::exchange(other.new_sidecar_, {})) {}

PendingImport::~PendingImport() {
    if (!new_sidecar_.empty()) {
        std::error_code ec;
        std::filesystem::remove(new_sidecar_, ec);
    }
}

void PendingImport::commit() {
    static_cast<void>(database_->catalog_.add(id_, relative_, kind_));
    new_sidecar_.clear();
}

PendingImport AssetDatabase::begin_import(const std::filesystem::path& source, AssetKind kind,
                                          std::string_view who) {
    ProjectFile file = locate_in_assets(project_, source, who);

    // A file that does not decode is refused before any sidecar exists. A model is decoded by the
    // caller, who keeps the result.
    if (kind == AssetKind::Texture) {
        if (const std::string problem = problem_of([&] { (void)decode_image_file(file.path); });
            !problem.empty()) {
            throw std::runtime_error(std::string(who) + ": " + core::to_utf8(file.path) +
                                     " is not a usable PNG or JPEG image: " + problem);
        }
    } else if (kind == AssetKind::Environment) {
        if (const std::string problem = problem_of([&] { (void)decode_hdr_image_file(file.path); });
            !problem.empty()) {
            throw std::runtime_error(std::string(who) + ": " + core::to_utf8(file.path) +
                                     " is not a usable Radiance environment image: " + problem);
        }
    }

    std::filesystem::path sidecar = file.path;
    sidecar += ".meta.json";
    std::error_code ec;
    const bool existed = std::filesystem::exists(sidecar, ec);
    NewFileGuard guard(sidecar, existed);

    const AssetMetadata metadata = sidecar_or_throw(file.path, importer_of(kind), 1, kind);
    if (metadata.kind != kind) {
        throw std::runtime_error(std::string(who) + ": " + core::to_utf8(file.path) + " is " +
                                 with_article(metadata.kind) + " asset, not " + with_article(kind));
    }
    const CatalogEntry* existing = catalog_.find(metadata.id);
    if (existing != nullptr && existing->relative_path.lexically_normal() != file.relative) {
        throw std::runtime_error(std::string(who) + ": id " + metadata.id.to_string() + " of " +
                                 core::to_utf8(file.path) + " is already used by " +
                                 core::to_generic_utf8(existing->relative_path));
    }
    PendingImport pending(*this, metadata.id, kind, std::move(file.path), std::move(file.relative),
                          existed ? std::filesystem::path() : std::move(sidecar));
    guard.dismiss();
    return pending;
}

PendingImport AssetDatabase::begin_project_mesh_import(const std::filesystem::path& source) {
    return begin_import(source, AssetKind::Mesh, "import_project_mesh");
}

ProjectImport AssetDatabase::import_project_mesh(const std::filesystem::path& source) {
    PendingImport pending = begin_project_mesh_import(source);
    ProjectImport result{.id = pending.id(), .warnings = {}};
    result.warnings = import_gltf_mesh(pending.source()).warnings;
    pending.commit();
    return result;
}

core::AssetId AssetDatabase::import_project_texture(const std::filesystem::path& source) {
    PendingImport pending = begin_import(source, AssetKind::Texture, "import_project_texture");
    pending.commit();
    return pending.id();
}

core::AssetId AssetDatabase::import_project_environment(const std::filesystem::path& source) {
    PendingImport pending =
        begin_import(source, AssetKind::Environment, "import_project_environment");
    pending.commit();
    return pending.id();
}

void AssetDatabase::open_project(Project project) {
    AssetCatalog catalog = AssetCatalog::scan(project.assets_dir());
    project_ = std::move(project);
    catalog_.replace(std::move(catalog));
    AURORE_LOG_INFO("Assets", "Opened project '{}' ({}): {} catalog entries, {} diagnostics",
                    project_->name, core::to_utf8(project_->root), catalog_.size(),
                    catalog_.diagnostics().size());
}

RescanResult AssetDatabase::rescan_project() {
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

std::optional<core::AssetId>
AssetDatabase::resolve_path(const std::filesystem::path& relative_path) const {
    if (!project_) {
        return std::nullopt;
    }
    const CatalogEntry* entry = catalog_.find_path(relative_path);
    if (entry == nullptr) {
        return std::nullopt;
    }
    return entry->id;
}

LoadResult<std::filesystem::path> AssetDatabase::locate(core::AssetId id, AssetKind kind) const {
    if (!project_) {
        return std::unexpected(ResolveResult{.status = ResolveStatus::NotInCatalog,
                                             .detail = "no project is open, so " + id.to_string() +
                                                       " cannot be resolved"});
    }
    const CatalogEntry* entry = catalog_.find(id);
    if (entry == nullptr) {
        return std::unexpected(ResolveResult{.status = ResolveStatus::NotInCatalog,
                                             .detail = id.to_string() + " has no sidecar under " +
                                                       core::to_utf8(project_->assets_dir()) +
                                                       " (stale id or lost sidecar)"});
    }
    if (entry->kind != kind) {
        return std::unexpected(ResolveResult{
            .status = ResolveStatus::WrongKind,
            .detail = id.to_string() + " (" + core::to_generic_utf8(entry->relative_path) +
                      ") is " + with_article(entry->kind) + " asset, not " + with_article(kind)});
    }

    std::filesystem::path path = project_->assets_dir() / entry->relative_path;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) {
        return std::unexpected(ResolveResult{.status = ResolveStatus::SourceMissing,
                                             .detail = "source file for " + id.to_string() +
                                                       " is missing: " + core::to_utf8(path)});
    }
    return path;
}

LoadResult<ImportedModel> AssetDatabase::load_mesh(core::AssetId id) const {
    return locate(id, AssetKind::Mesh).and_then(read_mesh);
}

LoadResult<DecodedImage> AssetDatabase::load_texture(core::AssetId id) const {
    return locate(id, AssetKind::Texture).and_then(read_texture);
}

LoadResult<HdrImage> AssetDatabase::load_environment(core::AssetId id) const {
    return locate(id, AssetKind::Environment).and_then(read_environment);
}

LoadResult<MaterialAsset> AssetDatabase::load_material(core::AssetId id) const {
    return locate(id, AssetKind::Material).and_then([id](const std::filesystem::path& source) {
        return read_material(id, source);
    });
}

core::AssetId AssetDatabase::create_material_asset(const std::filesystem::path& relative_path,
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

SaveResult AssetDatabase::save_material(core::AssetId id, const MaterialAsset& material) const {
    const CatalogEntry* entry = project_ ? catalog_.find(id) : nullptr;
    if (entry == nullptr) {
        return {.saved = false,
                .detail = "material " + id.to_string() + " has no file in the open project"};
    }
    const std::filesystem::path path = project_->assets_dir() / entry->relative_path;
    if (std::string problem = problem_of([&] { write_material_file(path, material); });
        !problem.empty()) {
        return {.saved = false, .detail = std::move(problem)};
    }
    refresh_sidecar_hash(path);
    return {.saved = true, .detail = {}};
}

} // namespace aurore::assets
