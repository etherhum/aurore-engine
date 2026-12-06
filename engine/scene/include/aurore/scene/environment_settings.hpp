#pragma once

// The scene-level environment (ADR-0023 section 6, 0024:T004): one optional record per Scene, not
// an entity. The asset is only an id: whether it resolves, and what it decodes to, is the
// caller's business, so an environment that cannot be resolved is still kept and re-saved.

#include <aurore/assets/asset_id.hpp>
#include <aurore/core/light_units.hpp>

#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

namespace aurore::scene {

struct EnvironmentSettings {
    assets::AssetId asset;
    // Linear multiplier of the environment's radiance in cd/m2 per unit of the image (ADR-0033
    // section 5; the scene's exposure brings it to the display); finite and not negative. The
    // default is version 1's 1.0 times core::kRelativeIntensityScale, so an image looks as it did
    // at the default exposure.
    float intensity = core::kRelativeIntensityScale;
    // Rotation of the environment about +Y in degrees, positive counter-clockwise seen from above.
    float yaw_degrees = 0.0F;
    // Show the environment as the background of the lit view (drawn from 0024:T005).
    bool visible = false;

    [[nodiscard]] friend bool operator==(const EnvironmentSettings&,
                                         const EnvironmentSettings&) = default;
};

// The scene file's `environment` object: {"asset", "intensity", "yaw_degrees", "visible"}.
[[nodiscard]] nlohmann::json environment_settings_to_json(const EnvironmentSettings& settings);

struct EnvironmentParse {
    std::optional<EnvironmentSettings> settings; // empty when the value is malformed
    std::string error;                           // the one cause when it is
};

// Parses an `environment` value. `asset` must be a canonical, non-null id string; `intensity`
// (default core::kRelativeIntensityScale) a finite number >= 0; `yaw_degrees` (default 0) a finite
// number; `visible` (default false) a boolean; any other type, an extra non-object value or a
// missing `asset` is malformed. Never throws.
[[nodiscard]] EnvironmentParse environment_settings_from_json(const nlohmann::json& value);

} // namespace aurore::scene
