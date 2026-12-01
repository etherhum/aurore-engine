#include "aurore/assets/asset_metadata.hpp"

#include <fstream>
#include <nlohmann/json.hpp>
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

void write_file_atomic(const std::filesystem::path& path, std::string_view text) {
    std::filesystem::path temporary = path;
    // A name no user file has (random suffix), so an existing "<file>.tmp" is never overwritten
    // or deleted.
    temporary += "." + AssetId::generate().to_string() + ".tmp";
    bool written = false;
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        if (out.is_open()) {
            out.write(text.data(), static_cast<std::streamsize>(text.size()));
            out.flush();
            written = out.good();
        }
    }
    std::error_code ec;
    if (written) {
        std::filesystem::rename(temporary, path, ec);
    }
    if (!written || ec) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        throw std::runtime_error("write_file_atomic: cannot write " + path.string() +
                                 (ec ? ": " + ec.message() : std::string()));
    }
}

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

std::string compute_content_hash(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        throw std::runtime_error("compute_content_hash: failed to open file for reading: " +
                                 path.string());
    }

    // FNV-1a64 over the raw file bytes, read in fixed-size chunks
    // rather than the whole file at once (plan.md's "Risks" - this
    // project's own general precedent of not assuming file sizes are
    // small, e.g. engine/shader_system's own file-reading helpers).
    std::uint64_t hash = 0xcbf29ce484222325ULL; // FNV offset basis
    std::vector<char> buffer(4096);
    while (file) {
        file.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        const std::streamsize read_count = file.gcount();
        for (std::streamsize i = 0; i < read_count; ++i) {
            hash ^= static_cast<std::uint8_t>(buffer[static_cast<std::size_t>(i)]);
            hash *= 0x100000001b3ULL; // FNV prime
        }
    }

    static constexpr char kHexDigits[] = "0123456789abcdef";
    std::string hex(16, '0');
    for (int i = 15; i >= 0; --i) {
        hex[static_cast<std::size_t>(i)] = kHexDigits[hash & 0x0F];
        hash >>= 4;
    }
    return hex;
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

AssetMetadata load_or_create_sidecar(const std::filesystem::path& source_path,
                                     const std::string& importer_name, int importer_version,
                                     AssetKind kind) {
    if (!std::filesystem::exists(source_path)) {
        throw std::runtime_error("load_or_create_sidecar: source file does not exist: " +
                                 source_path.string());
    }

    const std::filesystem::path sidecar_path = sidecar_path_for(source_path);

    if (std::filesystem::exists(sidecar_path)) {
        std::ifstream file(sidecar_path);
        if (!file.is_open()) {
            throw std::runtime_error("load_or_create_sidecar: failed to open sidecar: " +
                                     sidecar_path.string());
        }
        nlohmann::json j;
        file >> j;
        return j.get<AssetMetadata>();
    }

    // No sidecar yet - this is the only place a new AssetId is minted
    // (spec.md R1).
    AssetMetadata metadata{
        .id = AssetId::generate(),
        .content_hash = compute_content_hash(source_path),
        .importer_name = importer_name,
        .importer_version = importer_version,
        .kind = kind,
    };

    nlohmann::json j = metadata;
    std::ofstream out(sidecar_path);
    if (!out.is_open()) {
        throw std::runtime_error("load_or_create_sidecar: failed to open sidecar for writing: " +
                                 sidecar_path.string());
    }
    out << j.dump(2);

    return metadata;
}

} // namespace aurore::assets
