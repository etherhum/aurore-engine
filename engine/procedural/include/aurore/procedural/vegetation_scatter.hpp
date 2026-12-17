#pragma once

// Vegetation placement (ADR-0037 section 4, 0038:T002a): the deterministic "scatter by rules" fill,
// the Add and Erase brushes on the stored instances and the height re-snap after a terrain height
// edit. Window-free CPU logic on world positions; the terrain is centred on `translation`
// (world::Terrain: rotation and scale are not applied). No undo and no UI here: the editor
// (0038:T004) records each fill or stroke as one undo entry and calls the re-snap after a height
// edit.

#include <aurore/core/math.hpp>
#include <aurore/world/terrain_data.hpp>
#include <aurore/world/vegetation_data.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>

namespace aurore::procedural {

// The most jittered-grid cells one fill or one dab examines per plant type; a larger area at that
// density is refused rather than stalling the editor.
inline constexpr std::size_t kMaxScatterCells = std::size_t{1} << 24U;

// A world-space XZ rectangle: a position is inside for min <= p < max on both axes.
struct ScatterArea {
    float min_x = 0.0F;
    float min_z = 0.0F;
    float max_x = 0.0F;
    float max_z = 0.0F;
};

// The instances an operation added and removed (the editor's undo entry holds them, 0038:T004).
struct VegetationEdit {
    std::size_t added = 0;
    std::size_t removed = 0;
};

// Fills `area` with the plant types `plant_types` by their scatter rules: the instances of those
// types inside the area are replaced, every other instance is kept (in order, the new ones
// appended). Per type, candidates lie on a world-anchored jittered grid whose cell is
// max(min_spacing, sqrt(100 / densest layer)) meters, so a fill is a pure function of the rules,
// the terrain and the area, and adjacent fills line up. A candidate is kept when it is on the
// terrain, a random draw is under its expected count (the layer densities weighted by the
// surface's layer weights, per 100 m², times the cell area), its slope and its height fraction
// (of the height scale) are within the limits and no plant of its type lies closer than
// min_spacing; it gets a random yaw and a scale in the range, and sits on the surface. Refuses,
// changing nothing, invalid settings (validate_vegetation_settings) or terrain data
// (validate_terrain), a type out of range, a non-finite or reversed area, more than
// kMaxScatterCells cells for a type and a result over world::kMaxPlantInstances.
[[nodiscard]] std::expected<VegetationEdit, std::string>
scatter_vegetation(world::Vegetation& vegetation, const world::Terrain& terrain,
                   core::Vec3 translation, ScatterArea area,
                   std::span<const std::uint32_t> plant_types);

// One Add brush dab: within `radius` meters (XZ) of `center`, plants of `plant_type` at `density`
// per 100 m² on the same kind of jittered grid (`seed` varies the draw between dabs), keeping the
// type's slope and height limits, scale range and minimum spacing against every plant of the type,
// so repeated dabs fill up to the spacing and never stack. Appends the new instances. Refuses,
// changing nothing, like scatter_vegetation, and a density outside (0, world::kMaxPlantDensity] or
// a radius that is not positive and finite.
struct PlantBrush {
    float center_x = 0.0F;
    float center_z = 0.0F;
    float radius = 5.0F;   // m
    float density = 10.0F; // plants per 100 m²
    std::uint32_t plant_type = 0;
    std::uint32_t seed = 1; // the dab's draw
};
[[nodiscard]] std::expected<VegetationEdit, std::string> add_plants(world::Vegetation& vegetation,
                                                                    const world::Terrain& terrain,
                                                                    core::Vec3 translation,
                                                                    const PlantBrush& brush);

// One Erase brush dab: removes the instances within `radius` meters (XZ) of the centre, of
// `plant_type` only or of every type (nullopt); the others keep their order. A radius that is not
// positive and finite removes nothing.
VegetationEdit erase_plants(world::Vegetation& vegetation, float center_x, float center_z,
                            float radius, std::optional<std::uint32_t> plant_type);

// Puts every instance over the terrain back on its surface after a height edit (sculpt,
// regenerate, import): the height changes, XZ, yaw and scale are kept; instances outside the
// terrain stay where they are. Painting the layers moves nothing (ADR-0037 section 4), so it needs
// no call. Returns the number of instances whose height changed; unusable terrain data moves none.
std::size_t resnap_vegetation(world::Vegetation& vegetation, const world::Terrain& terrain,
                              core::Vec3 translation);

} // namespace aurore::procedural
