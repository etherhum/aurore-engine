#pragma once

// engine/assets - material assets (spec 0022-textured-pbr-material-assets, T002; ADR-0021
// section 1, human-approved 2026-11-03).
//
// A material asset is a `<name>.material.json` file (sidecar kind "material") with
// `format_version` 1. Texture references are texture asset ids only: no runtime slot, bindless
// index, pointer or path is ever stored.

#include <aurore/assets/asset_id.hpp>
#include <aurore/assets/texture_asset.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <nlohmann/json_fwd.hpp>
#include <stdexcept>
#include <string>
#include <string_view>

namespace aurore::assets {

inline constexpr int kMaterialFormatVersion = 1;
// Suffix of a material file name (the sidecar adds ".meta.json" after it).
inline constexpr std::string_view kMaterialFileSuffix = ".material.json";

// The five texture slots of a material, in the fixed order of the file's `textures` keys and of
// MaterialAsset::textures.
enum class TextureSlot : std::uint8_t {
    BaseColor,
    Normal,
    Roughness,
    Metallic,
    Occlusion,
};
inline constexpr std::size_t kTextureSlotCount = 5;

// The `textures` key of a slot: "base_color", "normal", "roughness", "metallic", "occlusion".
[[nodiscard]] std::string_view slot_key(TextureSlot slot) noexcept;

// The colour-space role of a slot (ADR-0021 section 2): base colour is sRGB colour, every other
// slot is linear data.
[[nodiscard]] constexpr TextureRole role_of(TextureSlot slot) noexcept {
    return slot == TextureSlot::BaseColor ? TextureRole::Color : TextureRole::Data;
}

// How a material treats its base-colour alpha (ADR-0037 section 2, 0038:T001 amendment): the
// file key `alpha_mode` is "opaque" (alpha ignored, ADR-0021 section 2) or "mask" (cut out below
// `alpha_cutoff`, like glTF's MASK). There is no blending mode.
enum class AlphaMode : std::uint8_t {
    Opaque,
    Mask,
};

// The file value of `mode`: "opaque" or "mask".
[[nodiscard]] std::string_view alpha_mode_key(AlphaMode mode) noexcept;

// The CPU form of a material file. Absent keys take the glTF defaults (every factor 1, no
// texture, opaque, single-sided, no translucency). A null id in `textures` means "no texture" in
// that slot.
struct MaterialAsset {
    std::array<float, 4> base_color_factor{1.0F, 1.0F, 1.0F, 1.0F};
    float roughness_factor = 1.0F;
    float metallic_factor = 1.0F;
    float normal_scale = 1.0F;
    float occlusion_strength = 1.0F;
    std::array<AssetId, kTextureSlotCount> textures{};
    // The foliage keys (ADR-0037, 0038:T001), all optional in the file with format_version 1.
    AlphaMode alpha_mode = AlphaMode::Opaque;
    float alpha_cutoff = 0.5F; // [0, 1]; used when alpha_mode is Mask
    bool double_sided =
        false; // drawn without back-face culling, back faces lit with a flipped normal
    float translucency = 0.0F; // [0, 1]; sun light transmitted through the surface

    friend bool operator==(const MaterialAsset&, const MaterialAsset&) = default;

    [[nodiscard]] AssetId& texture(TextureSlot slot) noexcept {
        return textures[static_cast<std::size_t>(slot)];
    }
    [[nodiscard]] const AssetId& texture(TextureSlot slot) const noexcept {
        return textures[static_cast<std::size_t>(slot)];
    }
};

// Thrown for a material that cannot be used (bad JSON, wrong type, a non-finite or out-of-range
// value, an unsupported `format_version`, a malformed or null texture id). The message names the
// offending key; a file is never half-loaded.
class MaterialFileError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Checks the value ranges of ADR-0021 section 1: every factor finite and >= 0, the base-colour
// components, `roughness_factor` and `metallic_factor` <= 1, `occlusion_strength` in [0, 1]; and
// of ADR-0037: `alpha_cutoff` and `translucency` in [0, 1]. Throws MaterialFileError.
void validate_material(const MaterialAsset& material);

// Builds a material from the parsed JSON document: absent keys default, unknown keys are ignored.
// Throws MaterialFileError.
[[nodiscard]] MaterialAsset parse_material(const nlohmann::json& document);

// Reads and parses `path`; every error message starts with the file name. Throws
// MaterialFileError.
[[nodiscard]] MaterialAsset load_material_file(const std::filesystem::path& path);

// The file text of `material` (pretty-printed, every ADR-0021 key explicit, texture keys only for
// occupied slots, unknown keys never carried). The ADR-0037 foliage keys are written only when
// they differ from their defaults, so an opaque material's file is byte-identical to the one an
// earlier build wrote. Validates first; throws MaterialFileError.
[[nodiscard]] std::string serialize_material(const MaterialAsset& material);

// Writes `serialize_material(material)` to `path` through a temporary file in the same folder
// plus a rename, so a failure never leaves a half-written material. Throws MaterialFileError for
// an invalid material and std::runtime_error when the file cannot be written.
void write_material_file(const std::filesystem::path& path, const MaterialAsset& material);

} // namespace aurore::assets
