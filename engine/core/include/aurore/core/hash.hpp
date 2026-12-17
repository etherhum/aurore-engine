#pragma once

#include <cstddef>
#include <cstdint>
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
