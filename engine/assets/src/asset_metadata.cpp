#include "aurore/assets/asset_metadata.hpp"

#include <aurore/core/fs.hpp>
#include <aurore/core/hash.hpp>
#include <aurore/core/utf8.hpp>

#include <fstream>
#include <nlohmann/json.hpp>
#include <span>
#include <stdexcept>
#include <system_error>
#include <vector>

namespace aurore::assets {

namespace {

std::filesystem::path sidecar_path_for(const std::filesystem::path& source_path) {
    // Appends to the filename itself (not a new path component) - e.g.
    // "cube.gltf" -> "cube.gltf.meta.json", matching spec.md R1's
    // documented convention exactly. std::filesystem::path::operator+=
    // (not operator/=) is what does this - it concatenates onto the
    // native path string directly.
    std::filesystem::path sidecar = source_path;
    sidecar += ".meta.json";
    return sidecar;
}

} // namespace

std::string_view to_string(AssetKind kind) noexcept {
    switch (kind) {
    case AssetKind::Mesh:
        return "mesh";
    case AssetKind::Texture:
        return "texture";
    case AssetKind::Material:
        return "material";
    case AssetKind::Environment:
        return "environment";
    }
    return "unknown";
}

std::optional<AssetKind> parse_asset_kind(std::string_view text) noexcept {
    for (const AssetKind kind :
         {AssetKind::Mesh, AssetKind::Texture, AssetKind::Material, AssetKind::Environment}) {
        if (text == to_string(kind)) {
            return kind;
        }
    }
    return std::nullopt;
}

std::expected<std::string, core::Error> compute_content_hash(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        return std::unexpected(core::Error{.code = core::ErrorCode::Io,
                                           .message = "compute_content_hash: cannot open " +
                                                      core::to_utf8(path) + " for reading"});
    }

    // FNV-1a64 over the raw file bytes, read in fixed-size chunks
    // rather than the whole file at once (plan.md's "Risks" - this
    // project's own general precedent of not assuming file sizes are
    // small, e.g. engine/shader_system's own file-reading helpers).
    std::uint64_t hash = core::kFnv1a64Basis;
    std::vector<char> buffer(4096);
    while (file) {
        file.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        const auto read_count = static_cast<std::size_t>(file.gcount());
        hash = core::fnv1a64(
            std::span(reinterpret_cast<const std::uint8_t*>(buffer.data()), read_count), hash);
    }
    if (file.bad()) {
        return std::unexpected(
            core::Error{.code = core::ErrorCode::Io,
                        .message = "compute_content_hash: cannot read " + core::to_utf8(path)});
    }
    return core::to_hex16(hash);
}

void to_json(nlohmann::json& j, const AssetMetadata& metadata) {
    j = nlohmann::json{
        {"id", metadata.id},
        {"content_hash", metadata.content_hash},
        {"importer_name", metadata.importer_name},
        {"importer_version", metadata.importer_version},
    };
    // Meshes omit the key: it keeps every sidecar written before kinds existed byte-identical.
    if (metadata.kind != AssetKind::Mesh) {
        j["kind"] = to_string(metadata.kind);
    }
}

void from_json(const nlohmann::json& j, AssetMetadata& metadata) {
    j.at("id").get_to(metadata.id);
    j.at("content_hash").get_to(metadata.content_hash);
    j.at("importer_name").get_to(metadata.importer_name);
    j.at("importer_version").get_to(metadata.importer_version);

    metadata.kind = AssetKind::Mesh;
    const auto kind = j.find("kind");
    if (kind != j.end()) {
        const std::string* text = kind->is_string() ? kind->get_ptr<const std::string*>() : nullptr;
        const std::optional<AssetKind> parsed =
            text != nullptr ? parse_asset_kind(*text) : std::nullopt;
        if (!parsed) {
            throw UnknownAssetKind(
                "unknown asset kind " + kind->dump() +
                " (expected \"mesh\", \"texture\", \"material\" or \"environment\")");
        }
        metadata.kind = *parsed;
    }
}

std::expected<AssetMetadata, core::Error>
load_or_create_sidecar(const std::filesystem::path& source_path, const std::string& importer_name,
                       int importer_version, AssetKind kind) {
    std::error_code ec;
    if (!std::filesystem::exists(source_path, ec)) {
        return std::unexpected(
            core::Error{.code = core::ErrorCode::Io,
                        .message = "load_or_create_sidecar: source file does not exist: " +
                                   core::to_utf8(source_path)});
    }

    const std::filesystem::path sidecar_path = sidecar_path_for(source_path);

    if (std::filesystem::exists(sidecar_path, ec)) {
        std::ifstream file(sidecar_path);
        if (!file.is_open()) {
            return std::unexpected(
                core::Error{.code = core::ErrorCode::Io,
                            .message = "load_or_create_sidecar: failed to open sidecar: " +
                                       core::to_utf8(sidecar_path)});
        }
        // The handlers only record the failure: a new exception thrown from a catch block trips
        // clang-cl's AddressSanitizer (0020:T001), and errors are values at this boundary.
        core::Error error;
        try {
            return nlohmann::json::parse(file).get<AssetMetadata>();
        } catch (const UnknownAssetKind& e) {
            error = {.code = core::ErrorCode::Unsupported, .message = e.what()};
        } catch (const nlohmann::json::exception& e) {
            error = {.code = core::ErrorCode::Parse, .message = e.what()};
        } catch (const std::exception& e) {
            // A malformed "id" (AssetId::from_string throws std::invalid_argument).
            error = {.code = core::ErrorCode::Parse, .message = e.what()};
        }
        error.message =
            "load_or_create_sidecar: " + core::to_utf8(sidecar_path) + ": " + error.message;
        return std::unexpected(std::move(error));
    }

    // No sidecar yet - this is the only place a new AssetId is minted
    // (spec.md R1).
    std::expected<std::string, core::Error> hash = compute_content_hash(source_path);
    if (!hash) {
        return std::unexpected(std::move(hash.error()));
    }
    AssetMetadata metadata{
        .id = core::AssetId::generate(),
        .content_hash = std::move(*hash),
        .importer_name = importer_name,
        .importer_version = importer_version,
        .kind = kind,
    };

    const nlohmann::json j = metadata;
    if (auto written = core::fs::write_atomic(sidecar_path, j.dump(2)); !written) {
        return std::unexpected(std::move(written.error()));
    }
    return metadata;
}

} // namespace aurore::assets
