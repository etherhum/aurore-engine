#include <aurore/assets/asset_metadata.hpp>

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>

using aurore::assets::AssetMetadata;
using aurore::assets::compute_content_hash;
using aurore::assets::load_or_create_sidecar;

namespace {

std::filesystem::path temp_source_path(const std::string& name) {
    return std::filesystem::temp_directory_path() / ("aurore_asset_metadata_test_" + name);
}

void write_file(const std::filesystem::path& path, const std::string& contents) {
    std::ofstream file(path, std::ios::binary);
    file << contents;
}

// Cleans up a source file and its sidecar (if either was created) when
// destroyed - keeps each TEST_CASE below tidy even on assertion failure.
struct ScopedTestFile {
    std::filesystem::path source;
    explicit ScopedTestFile(const std::string& name) : source(temp_source_path(name)) {}
    ~ScopedTestFile() {
        std::filesystem::remove(source);
        std::filesystem::path sidecar = source;
        sidecar += ".meta.json";
        std::filesystem::remove(sidecar);
    }
};

} // namespace

TEST_CASE("compute_content_hash() is deterministic and content-sensitive", "[assets]") {
    ScopedTestFile file{"hash_test.txt"};
    write_file(file.source, "hello world");

    const std::string hash_a = compute_content_hash(file.source).value();
    const std::string hash_b = compute_content_hash(file.source).value();
    CHECK(hash_a == hash_b);
    CHECK(hash_a.size() == 16); // 64-bit FNV-1a64 hex digest.

    write_file(file.source, "different contents");
    const std::string hash_c = compute_content_hash(file.source).value();
    CHECK(hash_c != hash_a);
}

TEST_CASE("compute_content_hash() fails for a missing file", "[assets]") {
    CHECK_FALSE(compute_content_hash(temp_source_path("does_not_exist.txt")).has_value());
}

TEST_CASE("load_or_create_sidecar() mints and persists a new AssetId for a fresh source",
          "[assets]") {
    ScopedTestFile file{"fresh_source.txt"};
    write_file(file.source, "some content");

    const AssetMetadata metadata = load_or_create_sidecar(file.source, "test_importer", 1).value();
    CHECK_FALSE(metadata.id.is_null());
    CHECK(metadata.importer_name == "test_importer");
    CHECK(metadata.importer_version == 1);
    CHECK(metadata.content_hash == compute_content_hash(file.source).value());

    std::filesystem::path sidecar = file.source;
    sidecar += ".meta.json";
    CHECK(std::filesystem::exists(sidecar));
}

TEST_CASE("load_or_create_sidecar() reads an existing sidecar rather than re-minting", "[assets]") {
    ScopedTestFile file{"existing_sidecar.txt"};
    write_file(file.source, "some content");

    const AssetMetadata first = load_or_create_sidecar(file.source, "test_importer", 1).value();
    const AssetMetadata second = load_or_create_sidecar(file.source, "test_importer", 1).value();

    CHECK(first.id == second.id); // NOT re-minted on the second call.
    CHECK(first == second);
}

TEST_CASE("load_or_create_sidecar() fails for a missing source file", "[assets]") {
    const auto result =
        load_or_create_sidecar(temp_source_path("does_not_exist.txt"), "test_importer", 1);
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error().code == aurore::core::ErrorCode::Io);
}

TEST_CASE("A changed source file is detected as stale via content_hash comparison", "[assets]") {
    ScopedTestFile file{"stale_detection.txt"};
    write_file(file.source, "original content");

    const AssetMetadata metadata = load_or_create_sidecar(file.source, "test_importer", 1).value();

    // Modify the source file after the sidecar was written - spec.md's
    // non-goals: no automatic reimport, but the mismatch itself must be
    // detectable via a plain comparison (Phase 12b will act on this;
    // this milestone only proves the signal exists and is correct).
    write_file(file.source, "modified content");
    const std::string current_hash = compute_content_hash(file.source).value();

    CHECK(current_hash != metadata.content_hash);
}
