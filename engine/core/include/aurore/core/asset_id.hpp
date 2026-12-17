#pragma once

// engine/core - the asset-identity module (spec 0014-asset-pipeline-
// foundation, Phase 12a, human-approved 2026-09-16).

#include <array>
#include <cstdint>
#include <functional>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace aurore::core {

// A 128-bit UUID identifying an asset (spec.md R1) - mirrors this
// project's existing "strongly-typed handle, not a bare integer/
// string" precedent (aurore::ecs::Entity, aurore::rhi::Handle<Tag>).
// Minted once per source file on first import (AssetMetadata::
// load_or_create_sidecar, T004) and persisted in that file's
// `.meta.json` sidecar - never regenerated for the same source file
// as long as its sidecar survives.
struct AssetId {
    std::array<std::uint8_t, 16> bytes{};

    friend constexpr bool operator==(const AssetId&, const AssetId&) noexcept = default;

    // Generates a new random UUIDv4 (RFC 4122) - the only place a new
    // AssetId is ever minted (AssetMetadata::load_or_create_sidecar,
    // T004, is the only caller in normal operation).
    [[nodiscard]] static AssetId generate();

    // The all-zero sentinel representing "no asset" - mirrors
    // ecs::kNullEntity's identical precedent. Distinct from any id
    // generate() can produce (UUIDv4's version/variant bits are never
    // all-zero).
    [[nodiscard]] static AssetId null() noexcept;

    [[nodiscard]] bool is_null() const noexcept {
        return *this == null();
    }

    // Canonical hex-string form, e.g.
    // "3fa85f64-5717-4562-b3fc-2c963f66afa6" - used by to_json/
    // from_json below and by AssetMetadata's sidecar format (T004).
    [[nodiscard]] std::string to_string() const;
    [[nodiscard]] static AssetId from_string(const std::string& text);
};

void to_json(nlohmann::json& j, const AssetId& id);
void from_json(const nlohmann::json& j, AssetId& id);

} // namespace aurore::core

template <> struct std::hash<aurore::core::AssetId> {
    // FNV-1a64 over the 16 id bytes (plan.md's "Risks" - the same
    // hash family this project's content-hashing (T004) also uses,
    // though this is a distinct computation over different input data)
    // - needed so AssetId works as a std::unordered_map/set key
    // (AssetManager::cache_, T006).
    std::size_t operator()(const aurore::core::AssetId& id) const noexcept {
        std::uint64_t hash = 0xcbf29ce484222325ULL; // FNV offset basis
        for (const std::uint8_t byte : id.bytes) {
            hash ^= byte;
            hash *= 0x100000001b3ULL; // FNV prime
        }
        return static_cast<std::size_t>(hash);
    }
};
