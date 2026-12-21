#pragma once

// Vegetation limits, selection and collision shapes (ADR-0037).

#include <aurore/core/math.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/physics/types.hpp>
#include <aurore/world/vegetation_data.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <vector>

namespace aurore::world {

// Bounds of a valid vegetation (validate_vegetation).
inline constexpr std::size_t kMaxPlantTypes = 64;
inline constexpr std::size_t kMaxPlantParts = 64;          // per plant type
inline constexpr std::size_t kMaxPlantInstances = 1000000; // 24 MB of records
inline constexpr float kMaxPlantDrawDistance = 2000.0F;    // m
inline constexpr float kMaxPlantDensity = 10000.0F;        // plants per 100 m²
inline constexpr float kMaxPlantSpacing = 100.0F;          // m
inline constexpr float kMinPlantScale = 0.01F;
inline constexpr float kMaxPlantScale = 100.0F;
inline constexpr float kMaxGrassDensity = 400.0F;      // blades per m²
inline constexpr float kMaxGrassBladeSize = 10.0F;     // m, height and width
inline constexpr float kMaxGrassDrawDistance = 500.0F; // m

// Checks the plant types and the grass settings; the instances are not looked at. The error names
// the first unusable value.
[[nodiscard]] std::expected<void, std::string>
validate_vegetation_settings(const Vegetation& vegetation);

// validate_vegetation_settings plus the instances: at most kMaxPlantInstances, each with a plant
// type in range, a finite position and yaw, and a scale in [kMinPlantScale, kMaxPlantScale].
[[nodiscard]] std::expected<void, std::string> validate_vegetation(const Vegetation& vegetation);

// The vegetation of a scene (ADR-0037 section 7: one per scene): the first entity with a
// Vegetation in the registry's iteration order; `ignored` counts the others, which the caller
// refuses with a diagnostic.
struct VegetationChoice {
    ecs::Entity entity = ecs::kNullEntity;
    bool found = false;
    std::size_t ignored = 0;
};
[[nodiscard]] VegetationChoice choose_vegetation(ecs::Registry& registry);

// The static trunk body of one tree (ADR-0037 section 6, 0038:T004a): the plant type's trunk
// collider placed like the drawn plant (translate(position) * rotate_y(yaw) * uniform scale), so
// its box half extents or sphere radius and its centre are multiplied by the instance's scale.
// Preconditions: valid data (validate_vegetation), `type` is the instance's plant type.
[[nodiscard]] physics::BodyDesc tree_trunk_body(const PlantType& type,
                                                const PlantInstance& instance);

// The side of a tree trunk tile in meters (ADR-0045 Decision 3), on a grid through the world
// origin.
inline constexpr float kTreeTileSize = 64.0F;

// The trunks of the trees that stand in one tile: they share one static body.
struct TreeTrunkTile {
    // The tile's corner with the smallest x and z, at height 0.
    core::Vec3 origin{0.0F, 0.0F, 0.0F};
    // One tree_trunk_body per tree, in world space and in instance order.
    std::vector<physics::BodyDesc> trunks;
    // The index in Vegetation::instances of each trunk.
    std::vector<std::uint32_t> instances;
};

// The trunks that collide in Play (ADR-0037 section 6, ADR-0045 Decision 3): every stored instance
// whose plant type is a tree, grouped by the tile that holds its position and ordered by tile x
// then z, for choose_vegetation's vegetation when it is valid data (validate_vegetation); none
// otherwise (no vegetation, or invalid data). Grass and the other plant types never collide. The
// one copy of the rule: the simulation's PhysicsSync creates one body per tile at Play start and
// the editor counts the tiles as Play bodies.
[[nodiscard]] std::vector<TreeTrunkTile> tree_trunk_tiles(ecs::Registry& registry);

} // namespace aurore::world
