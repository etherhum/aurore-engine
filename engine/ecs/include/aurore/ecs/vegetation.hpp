#pragma once

// The vegetation component (ADR-0037 sections 1, 4, 6 and 7; 0038:T002). Data only: the plant
// types, the procedural grass settings and the stored plant instances of a scene (one per scene,
// like the terrain: scene::choose_vegetation). The logic (validation, the `.veg` sidecar codec,
// the choice of the one vegetation) lives in `aurore::scene` (vegetation.hpp); scattering (T002a),
// drawing (T003, T003a, T003b), authoring (T004) and tree collision (T004a) read and write it.

#include <aurore/assets/asset_id.hpp>
#include <aurore/core/math.hpp>
#include <aurore/ecs/components.hpp>
#include <aurore/ecs/terrain.hpp>

#include <array>
#include <cstdint>
#include <glm/gtc/quaternion.hpp>
#include <string>
#include <vector>

namespace aurore::ecs {

// One drawn primitive of a plant type: the primitive of the type's mesh asset (an imported glTF
// has one entity per primitive, MeshRenderer::first_index), its material (null: the default
// material) and its placement inside the plant (the imported node's transform), so a plant draws
// like the entities its model imports as.
struct PlantPart {
    std::uint32_t first_index = 0;
    assets::AssetId material;
    core::Vec3 position{0.0F, 0.0F, 0.0F};
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F};
    core::Vec3 scale{1.0F, 1.0F, 1.0F};
    friend bool operator==(const PlantPart&, const PlantPart&) = default;
};

// The rules "Scatter by rules" fills a plant type with (ADR-0037 section 4; 0038:T002a): per
// terrain layer a density in plants per 100 m² at full layer weight; the terrain slope and the
// height (a fraction of the terrain's height scale, as TerrainRules) the plant accepts; the
// uniform scale range; the minimum spacing between plants of the type in meters; the seed.
// Ranges need min <= max (scene::validate_vegetation).
struct PlantScatterRules {
    std::array<float, kTerrainLayerCount> layer_density{}; // plants per 100 m², >= 0
    float slope_min_degrees = 0.0F;
    float slope_max_degrees = 30.0F;
    float height_min = 0.0F;
    float height_max = 1.0F;
    float scale_min = 0.8F;
    float scale_max = 1.2F;
    float min_spacing = 1.0F; // m
    std::uint32_t seed = 1;
    friend bool operator==(const PlantScatterRules&, const PlantScatterRules&) = default;
};

// A kind of plant (ADR-0037 sections 1, 5 and 6): its model (`mesh` and its parts), the distance
// beyond which it is not drawn (it fades over the last 10 %), whether it casts the sun's shadow,
// its bending stiffness in [0, 1] (1: rigid), whether it is a tree whose trunk collides in Play
// (`trunk`, in the plant's local space before its instance scale) and its scatter rules.
struct PlantType {
    std::string name;
    assets::AssetId mesh;
    std::vector<PlantPart> parts;
    float draw_distance = 80.0F; // m
    bool cast_shadows = true;
    float stiffness = 0.5F;
    bool tree = false;
    Collider trunk{};
    PlantScatterRules scatter{};
    friend bool operator==(const PlantType&, const PlantType&) = default;
};

// The procedural ground grass (ADR-0037 section 1; drawn by 0038:T003b): blades per m² at full
// layer weight near the camera, the blade height and width ranges in meters, the colour variation
// in [0, 1] and the distance at which it ends. No stored data: it follows the terrain's layers.
struct GrassSettings {
    bool enabled = true;
    std::array<float, kTerrainLayerCount> layer_density{0.0F, 40.0F, 0.0F, 0.0F}; // blades per m²
    float height_min = 0.25F;
    float height_max = 0.6F;
    float width_min = 0.02F;
    float width_max = 0.05F;
    float color_variation = 0.2F;
    float draw_distance = 60.0F; // m
    friend bool operator==(const GrassSettings&, const GrassSettings&) = default;
};

// One stored plant (ADR-0037 section 4): the index of its plant type, its world position (the
// base of the plant on the terrain), its yaw in radians about +y and its uniform scale (> 0).
// 24 B, the record of the `.veg` sidecar (scene::kVegetationRecordSize).
struct PlantInstance {
    std::uint32_t plant_type = 0;
    std::array<float, 3> position{0.0F, 0.0F, 0.0F};
    float yaw = 0.0F;
    float scale = 1.0F;
    friend bool operator==(const PlantInstance&, const PlantInstance&) = default;
};
static_assert(sizeof(PlantInstance) == 24);

// The scene's vegetation. Valid data (scene::validate_vegetation): at most
// scene::kMaxPlantTypes types and scene::kMaxPlantInstances instances, every instance's type in
// range, every value finite and in its range.
struct Vegetation {
    std::vector<PlantType> plant_types;
    GrassSettings grass{};
    std::vector<PlantInstance> instances;
    friend bool operator==(const Vegetation&, const Vegetation&) = default;
};

} // namespace aurore::ecs
