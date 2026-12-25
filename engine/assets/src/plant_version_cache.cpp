#include "aurore/assets/plant_version_cache.hpp"

#include <aurore/core/fs.hpp>
#include <aurore/core/hash.hpp>
#include <aurore/core/utf8.hpp>

#include <array>
#include <cstddef>
#include <cstring>
#include <span>
#include <string>
#include <system_error>
#include <type_traits>
#include <vector>

namespace aurore::assets {

namespace {

// Change the last character with the layout of the file.
constexpr std::array<char, 8> kMagic{'A', 'U', 'R', 'P', 'L', 'N', 'T', '1'};

// The file is this header, then the positions, attributes, indices and versions.
struct Header {
    std::array<char, 8> magic{};
    std::uint64_t key = 0;
    std::uint64_t checksum = 0; // of the rest of the file
    std::uint64_t vertices = 0;
    std::uint64_t indices = 0;
    std::uint64_t versions = 0;
};
static_assert(sizeof(Header) == 48 && std::is_trivially_copyable_v<Header>);

std::filesystem::path file_of(const std::filesystem::path& folder, const std::uint64_t key) {
    return folder / (core::to_hex16(key) + ".plant");
}

// Calls `visit` with each array in the order of the file.
template <typename Versions, typename Visit> void for_each_array(Versions& made, Visit&& visit) {
    visit(std::span(made.positions));
    visit(std::span(made.attributes));
    visit(std::span(made.indices));
    visit(std::span(made.versions));
}

std::uint64_t payload_bytes(const PlantVersions& made) {
    std::uint64_t bytes = 0;
    for_each_array(made, [&bytes](const auto array) { bytes += array.size_bytes(); });
    return bytes;
}

} // namespace

std::optional<PlantVersions> load_plant_versions(const std::filesystem::path& folder,
                                                 const std::uint64_t key) {
    const auto file = core::fs::read_file(file_of(folder, key));
    if (!file || file->size() < sizeof(Header)) {
        return std::nullopt;
    }
    Header header;
    std::memcpy(&header, file->data(), sizeof(Header));
    const auto payload = std::as_bytes(std::span(*file)).subspan(sizeof(Header));
    // No count can pass the number of bytes: this also keeps the sizes below from overflowing.
    if (header.magic != kMagic || header.key != key || header.vertices > payload.size() ||
        header.indices > payload.size() || header.versions > payload.size()) {
        return std::nullopt;
    }
    PlantVersions made;
    const std::uint64_t expected =
        (header.vertices * (sizeof(made.positions[0]) + sizeof(made.attributes[0]))) +
        (header.indices * sizeof(made.indices[0])) + (header.versions * sizeof(made.versions[0]));
    if (payload.size() != expected || core::hash_block(payload) != header.checksum) {
        return std::nullopt;
    }
    made.positions.resize(static_cast<std::size_t>(header.vertices));
    made.attributes.resize(static_cast<std::size_t>(header.vertices));
    made.indices.resize(static_cast<std::size_t>(header.indices));
    made.versions.resize(static_cast<std::size_t>(header.versions));
    std::size_t offset = 0;
    for_each_array(made, [&](const auto array) {
        if (!array.empty()) {
            std::memcpy(array.data(), payload.data() + offset, array.size_bytes());
        }
        offset += array.size_bytes();
    });
    return made;
}

std::expected<void, core::Error> store_plant_versions(const std::filesystem::path& folder,
                                                      const std::uint64_t key,
                                                      const PlantVersions& made) {
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    if (ec) {
        return std::unexpected(
            core::Error{.code = core::ErrorCode::Io,
                        .message = "cannot create " + core::to_utf8(folder) + ": " + ec.message()});
    }
    std::vector<std::uint8_t> file(sizeof(Header) + static_cast<std::size_t>(payload_bytes(made)));
    std::size_t offset = sizeof(Header);
    for_each_array(made, [&](const auto array) {
        if (!array.empty()) {
            std::memcpy(file.data() + offset, array.data(), array.size_bytes());
        }
        offset += array.size_bytes();
    });
    const Header header{
        .magic = kMagic,
        .key = key,
        .checksum = core::hash_block(std::as_bytes(std::span(file)).subspan(sizeof(Header))),
        .vertices = made.positions.size(),
        .indices = made.indices.size(),
        .versions = made.versions.size()};
    std::memcpy(file.data(), &header, sizeof(Header));
    return core::fs::write_atomic(file_of(folder, key), file);
}

} // namespace aurore::assets
