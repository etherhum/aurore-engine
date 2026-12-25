#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>

namespace aurore::core {

inline constexpr std::uint64_t kFnv1a64Basis = 0xcbf29ce484222325ULL;
inline constexpr std::uint64_t kFnv1a64Prime = 0x100000001b3ULL;

// FNV-1a64 of `bytes`, continuing from `hash` so a stream can be hashed in chunks. Stable across
// processes and platforms (file names and staleness checks depend on it); not cryptographic.
[[nodiscard]] constexpr std::uint64_t fnv1a64(std::span<const std::uint8_t> bytes,
                                              std::uint64_t hash = kFnv1a64Basis) noexcept {
    for (const std::uint8_t byte : bytes) {
        hash ^= byte;
        hash *= kFnv1a64Prime;
    }
    return hash;
}

// A hash of a large block, eight bytes at a time and so many times faster than FNV-1a64. For data
// that stays on this machine, such as a cache: the byte order of the host shows in it. Any change
// of up to eight aligned bytes changes the result. Not cryptographic.
[[nodiscard]] inline std::uint64_t hash_block(std::span<const std::byte> bytes,
                                              std::uint64_t hash = kFnv1a64Basis) noexcept {
    const auto add = [&hash](const std::uint64_t word) {
        hash = (hash ^ word) * 0x9E3779B97F4A7C15ULL;
        hash ^= hash >> 32U;
    };
    add(bytes.size());
    std::size_t offset = 0;
    for (; bytes.size() - offset >= sizeof(std::uint64_t); offset += sizeof(std::uint64_t)) {
        std::uint64_t word = 0;
        std::memcpy(&word, bytes.data() + offset, sizeof(word));
        add(word);
    }
    if (offset < bytes.size()) {
        std::uint64_t word = 0;
        std::memcpy(&word, bytes.data() + offset, bytes.size() - offset);
        add(word);
    }
    return hash;
}

// The 16 lowercase hex digits of `value`, most significant first.
[[nodiscard]] inline std::string to_hex16(std::uint64_t value) {
    static constexpr char kHexDigits[] = "0123456789abcdef";
    std::string hex(16, '0');
    for (std::size_t i = 16; i-- > 0;) {
        hex[i] = kHexDigits[value & 0x0FU];
        value >>= 4U;
    }
    return hex;
}

} // namespace aurore::core
