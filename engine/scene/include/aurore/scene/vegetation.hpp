#pragma once

// Vegetation logic (ADR-0037 sections 4 and 7, 0038:T002): the ranges of ecs::Vegetation, the
// binary `.veg` sidecar that stores its instances beside the scene, and the choice of the one
// vegetation a scene has. Window-free and CPU-tested; no rendering, no editor.

#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/ecs/vegetation.hpp>
#include <aurore/physics/physics_backend.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace aurore::scene {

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

// The `.veg` sidecar (ADR-0037 section 7): little endian, a 16 B header {magic "AVEG", version,
// record size, record count} then `count` 24 B records {plant type uint32, position x, y, z, yaw,
// scale float32}.
inline constexpr std::uint32_t kVegetationFileVersion = 1;
inline constexpr std::size_t kVegetationHeaderSize = 16;
inline constexpr std::size_t kVegetationRecordSize = 24;

// Checks the plant types and the grass settings; the instances are not looked at. The error names
// the first unusable value.
[[nodiscard]] std::expected<void, std::string>
validate_vegetation_settings(const ecs::Vegetation& vegetation);

// validate_vegetation_settings plus the instances: at most kMaxPlantInstances, each with a plant
// type in range, a finite position and yaw, and a scale in [kMinPlantScale, kMaxPlantScale].
[[nodiscard]] std::expected<void, std::string>
validate_vegetation(const ecs::Vegetation& vegetation);

// The `.veg` bytes of `instances` (any values; validation is the reader's).
[[nodiscard]] std::vector<std::uint8_t>
encode_vegetation_instances(std::span<const ecs::PlantInstance> instances);

// The instances of `.veg` bytes, or the cause when they are not one: a short or wrong-size file, a
// wrong magic, an unknown version or record size, more than kMaxPlantInstances records. The values
// are not checked here (validate_vegetation does, with the plant types).
[[nodiscard]] std::expected<std::vector<ecs::PlantInstance>, std::string>
decode_vegetation_instances(std::span<const std::uint8_t> bytes);

// Writes the instances of a valid vegetation to `path` as a `.veg` file.
[[nodiscard]] std::expected<void, std::string>
write_vegetation_data(const ecs::Vegetation& vegetation, const std::filesystem::path& path);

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
[[nodiscard]] physics::BodyDesc tree_trunk_body(const ecs::PlantType& type,
                                                const ecs::PlantInstance& instance);

// The trunks that collide in Play (ADR-0037 section 6, 0038:T004a): one tree_trunk_body per stored
// instance whose plant type is a tree, in instance order, for choose_vegetation's vegetation when
// it is valid data (validate_vegetation); none otherwise (no vegetation, or invalid data). Grass
// and the other plant types never collide. The one copy of the rule: the simulation's PhysicsSync
// creates the bodies at Play start and the editor counts them as Play bodies.
[[nodiscard]] std::vector<physics::BodyDesc> tree_trunk_bodies(ecs::Registry& registry);

} // namespace aurore::scene
