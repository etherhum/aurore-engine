#include "aurore/assets/asset_id.hpp"

#include <cstdio>
#include <nlohmann/json.hpp>
#include <random>
#include <stdexcept>

namespace aurore::assets {

namespace {

// A thread-local engine so concurrent asset imports (a future
// possibility, not exercised this milestone - imports are single-
// threaded today) never share mutable RNG state. Seeded from
// std::random_device per instantiation - not cryptographically
// secure, not required to be (collision resistance for asset ids is a
// correctness property, not a security one; a 128-bit random value's
// collision probability is astronomically small for this project's
// realistic asset counts).
std::mt19937_64& rng_engine() {
    thread_local std::mt19937_64 engine{std::random_device{}()};
    return engine;
}

constexpr char kHexDigits[] = "0123456789abcdef";

void append_hex_byte(std::string& out, std::uint8_t byte) {
    out.push_back(kHexDigits[(byte >> 4) & 0x0F]);
    out.push_back(kHexDigits[byte & 0x0F]);
}

std::uint8_t parse_hex_byte(const std::string& text, std::size_t offset) {
    const auto parse_nibble = [&](char c) -> std::uint8_t {
        if (c >= '0' && c <= '9') {
            return static_cast<std::uint8_t>(c - '0');
        }
        if (c >= 'a' && c <= 'f') {
            return static_cast<std::uint8_t>(c - 'a' + 10);
        }
        if (c >= 'A' && c <= 'F') {
            return static_cast<std::uint8_t>(c - 'A' + 10);
        }
        throw std::invalid_argument("AssetId::from_string: invalid hex digit in '" + text + "'");
    };
    return static_cast<std::uint8_t>((parse_nibble(text.at(offset)) << 4) |
                                     parse_nibble(text.at(offset + 1)));
}

} // namespace

AssetId AssetId::generate() {
    AssetId id{};
    std::uniform_int_distribution<int> byte_dist(0, 255);
    for (std::uint8_t& byte : id.bytes) {
        byte = static_cast<std::uint8_t>(byte_dist(rng_engine()));
    }
    // RFC 4122 UUIDv4: set version (4) and variant (10xx) bits so a
    // generated id is a well-formed UUIDv4 - matches every surveyed
    // peer engine's own identical convention (research.md Question 1).
    id.bytes[6] = static_cast<std::uint8_t>((id.bytes[6] & 0x0F) | 0x40); // version 4
    id.bytes[8] = static_cast<std::uint8_t>((id.bytes[8] & 0x3F) | 0x80); // variant 10xx
    return id;
}

AssetId AssetId::null() noexcept {
    return AssetId{};
}

std::string AssetId::to_string() const {
    // Canonical 8-4-4-4-12 hex form, e.g.
    // "3fa85f64-5717-4562-b3fc-2c963f66afa6".
    std::string out;
    out.reserve(36);
    static constexpr std::array<std::size_t, 5> kGroupSizes = {4, 2, 2, 2, 6};
    std::size_t byte_index = 0;
    for (std::size_t group = 0; group < kGroupSizes.size(); ++group) {
        if (group != 0) {
            out.push_back('-');
        }
        for (std::size_t i = 0; i < kGroupSizes[group]; ++i) {
            append_hex_byte(out, bytes[byte_index]);
            ++byte_index;
        }
    }
    return out;
}

AssetId AssetId::from_string(const std::string& text) {
    // Expected length: 32 hex digits + 4 dashes = 36 characters, dashes
    // at positions 8, 13, 18, 23 (canonical form only - no attempt to
    // tolerate a bare 32-hex-digit-no-dashes variant; this project only
    // ever produces the canonical form itself, per to_string() above).
    if (text.size() != 36 || text[8] != '-' || text[13] != '-' || text[18] != '-' ||
        text[23] != '-') {
        throw std::invalid_argument("AssetId::from_string: malformed UUID string: " + text);
    }

    AssetId id{};
    static constexpr std::array<std::size_t, 16> kCharOffsets = {0,  2,  4,  6,  9,  11, 14, 16,
                                                                 19, 21, 24, 26, 28, 30, 32, 34};
    for (std::size_t i = 0; i < id.bytes.size(); ++i) {
        id.bytes[i] = parse_hex_byte(text, kCharOffsets[i]);
    }
    return id;
}

void to_json(nlohmann::json& j, const AssetId& id) {
    j = id.to_string();
}

void from_json(const nlohmann::json& j, AssetId& id) {
    id = AssetId::from_string(j.get<std::string>());
}

} // namespace aurore::assets
