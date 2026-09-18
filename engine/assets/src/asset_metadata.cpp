#include "aurore/assets/asset_metadata.hpp"

#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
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
}

void from_json(const nlohmann::json& j, AssetMetadata& metadata) {
    j.at("id").get_to(metadata.id);
    j.at("content_hash").get_to(metadata.content_hash);
    j.at("importer_name").get_to(metadata.importer_name);
    j.at("importer_version").get_to(metadata.importer_version);
}

AssetMetadata load_or_create_sidecar(const std::filesystem::path& source_path,
                                     const std::string& importer_name, int importer_version) {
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
