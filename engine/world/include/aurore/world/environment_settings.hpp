#pragma once

// The scene-level environment (ADR-0023 section 6, 0024:T004): one optional record per Scene, not
// an entity. The asset is only an id: whether it resolves, and what it decodes to, is the
// caller's business, so an environment that cannot be resolved is still kept and re-saved.

#include <aurore/core/asset_id.hpp>
#include <aurore/core/light_units.hpp>

namespace aurore::world {

struct EnvironmentSettings {
    core::AssetId asset;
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

} // namespace aurore::world
