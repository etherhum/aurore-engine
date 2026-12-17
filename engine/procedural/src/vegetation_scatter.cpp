#include <aurore/core/math.hpp>
#include <aurore/procedural/vegetation_scatter.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/vegetation.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <unordered_map>
#include <utility>
#include <vector>

namespace aurore::procedural {

namespace {

// Salts that keep the fill's and the brush's random streams apart.
constexpr std::uint64_t kFillSalt = 0x46494C4CULL;  // "FILL"
constexpr std::uint64_t kBrushSalt = 0x42525348ULL; // "BRSH"
// Grid cell indices are clamped to this range, so a far instance cannot overflow them.
constexpr double kMaxCellIndex = 1.0e9;

// splitmix64's finalizer: a well-mixed, platform-independent 64-bit hash.
[[nodiscard]] std::uint64_t mix(std::uint64_t value) noexcept {
    value += 0x9E3779B97F4A7C15ULL;
    value = (value ^ (value >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    value = (value ^ (value >> 27U)) * 0x94D049BB133111EBULL;
    return value ^ (value >> 31U);
}

// The random stream of one plant type's fill (or of one brush dab).
[[nodiscard]] std::uint64_t stream_of(std::uint32_t rules_seed, std::uint32_t plant_type,
                                      std::uint64_t salt, std::uint32_t dab_seed) noexcept {
    return mix(mix(mix(salt ^ rules_seed) ^ plant_type) ^ dab_seed);
}

// The draws of one grid cell, each in [0, 1).
struct CellDraws {
    float u = 0.0F;     // jitter along x
    float v = 0.0F;     // jitter along z
    float keep = 0.0F;  // compared with the expected count
    float yaw = 0.0F;   // times 2 pi
    float scale = 0.0F; // across the scale range
};

[[nodiscard]] CellDraws cell_draws(std::uint64_t stream, std::int64_t ix,
                                   std::int64_t iz) noexcept {
    std::uint64_t state =
        mix(stream ^ mix(static_cast<std::uint64_t>(ix) ^ mix(static_cast<std::uint64_t>(iz))));
    const auto next = [&state] {
        state = mix(state);
        return static_cast<float>(state >> 40U) * 0x1.0p-24F; // 24 bits: exact in a float
    };
    CellDraws draws;
    draws.u = next();
    draws.v = next();
    draws.keep = next();
    draws.yaw = next();
    draws.scale = next();
    return draws;
}

[[nodiscard]] std::int64_t cell_index(double coordinate, double cell) noexcept {
    return static_cast<std::int64_t>(
        std::clamp(std::floor(coordinate / cell), -kMaxCellIndex, kMaxCellIndex));
}

// The plants of one type on a grid of `cell` meters (>= spacing), to test the minimum spacing.
class SpacingIndex {
public:
    SpacingIndex(double cell, float spacing) : cell_(cell), spacing_(spacing) {}

    [[nodiscard]] bool clear(float x, float z) const {
        if (spacing_ <= 0.0F) {
            return true;
        }
        const std::int64_t cx = cell_index(x, cell_);
        const std::int64_t cz = cell_index(z, cell_);
        for (std::int64_t dz = -1; dz <= 1; ++dz) {
            for (std::int64_t dx = -1; dx <= 1; ++dx) {
                const auto found = cells_.find(key(cx + dx, cz + dz));
                if (found == cells_.end()) {
                    continue;
                }
                for (const auto& [px, pz] : found->second) {
                    const float ex = px - x;
                    const float ez = pz - z;
                    if ((ex * ex) + (ez * ez) < spacing_ * spacing_) {
                        return false;
                    }
                }
            }
        }
        return true;
    }

    void insert(float x, float z) {
        if (spacing_ > 0.0F) {
            cells_[key(cell_index(x, cell_), cell_index(z, cell_))].push_back({x, z});
        }
    }

private:
    [[nodiscard]] static std::uint64_t key(std::int64_t x, std::int64_t z) noexcept {
        return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) << 32U) |
               static_cast<std::uint32_t>(z);
    }

    double cell_;
    float spacing_;
    std::unordered_map<std::uint64_t, std::vector<std::array<float, 2>>> cells_;
};

[[nodiscard]] bool inside(const ScatterArea& area, float x, float z) noexcept {
    return x >= area.min_x && x < area.max_x && z >= area.min_z && z < area.max_z;
}

// The jittered grid over `bounds` for one plant type: the cell size and the cell range.
struct Grid {
    double cell = 1.0;
    std::int64_t min_x = 0;
    std::int64_t min_z = 0;
    std::int64_t max_x = -1; // inclusive; empty when below min
    std::int64_t max_z = -1;

    [[nodiscard]] double cells() const noexcept {
        if (max_x < min_x || max_z < min_z) {
            return 0.0;
        }
        return static_cast<double>(max_x - min_x + 1) * static_cast<double>(max_z - min_z + 1);
    }
};

// The grid for plants at up to `densest` per 100 m² and the type's minimum spacing.
[[nodiscard]] Grid make_grid(const ScatterArea& bounds, float densest, float spacing) noexcept {
    Grid grid;
    grid.cell = std::max(static_cast<double>(spacing), std::sqrt(100.0 / densest));
    grid.min_x = cell_index(bounds.min_x, grid.cell);
    grid.min_z = cell_index(bounds.min_z, grid.cell);
    grid.max_x = cell_index(bounds.max_x, grid.cell);
    grid.max_z = cell_index(bounds.max_z, grid.cell);
    return grid;
}

// The common checks of a fill and a dab: the settings, the terrain data and the translation.
[[nodiscard]] std::expected<void, std::string> check_inputs(const world::Vegetation& vegetation,
                                                            const world::Terrain& terrain,
                                                            core::Vec3 translation) {
    if (auto valid = validate_vegetation_settings(vegetation); !valid) {
        return valid;
    }
    if (auto valid = validate_terrain(terrain); !valid) {
        return std::unexpected("the terrain is not usable: " + valid.error());
    }
    if (!core::is_finite(translation)) {
        return std::unexpected(std::string("the terrain's translation is not finite"));
    }
    return {};
}

// Places one type's candidates of `grid` that `accept_position` keeps, at the expected count
// `density(surface)` per 100 m², by the type's slope, height, scale and spacing rules.
template <class AcceptPosition, class Density>
void fill_grid(const Grid& grid, std::uint64_t stream, std::uint32_t plant_type,
               const world::PlantScatterRules& rules, const world::Terrain& terrain,
               core::Vec3 translation, AcceptPosition accept_position, Density density,
               SpacingIndex& spacing, std::vector<world::PlantInstance>& out) {
    const double cell_area = grid.cell * grid.cell;
    for (std::int64_t iz = grid.min_z; iz <= grid.max_z; ++iz) {
        for (std::int64_t ix = grid.min_x; ix <= grid.max_x; ++ix) {
            const CellDraws draws = cell_draws(stream, ix, iz);
            const auto x = static_cast<float>((static_cast<double>(ix) + draws.u) * grid.cell);
            const auto z = static_cast<float>((static_cast<double>(iz) + draws.v) * grid.cell);
            if (!accept_position(x, z)) {
                continue;
            }
            const auto surface = terrain_surface_at(terrain, x - translation.x, z - translation.z);
            if (!surface) {
                continue; // off the terrain
            }
            const double expected = static_cast<double>(density(*surface)) * cell_area / 100.0;
            if (static_cast<double>(draws.keep) >= expected) {
                continue;
            }
            const float fraction = surface->height / terrain.height_scale;
            if (surface->slope_degrees < rules.slope_min_degrees ||
                surface->slope_degrees > rules.slope_max_degrees || fraction < rules.height_min ||
                fraction > rules.height_max) {
                continue;
            }
            if (!spacing.clear(x, z)) {
                continue;
            }
            spacing.insert(x, z);
            out.push_back(world::PlantInstance{
                .plant_type = plant_type,
                .position = {x, translation.y + surface->height, z},
                .yaw = draws.yaw * 2.0F * std::numbers::pi_v<float>,
                .scale = rules.scale_min + (draws.scale * (rules.scale_max - rules.scale_min))});
        }
    }
}

// The spacing index of the plants of `plant_type` in `instances`.
[[nodiscard]] SpacingIndex index_of(std::span<const world::PlantInstance> instances,
                                    std::uint32_t plant_type, double cell, float spacing) {
    SpacingIndex index(cell, spacing);
    for (const world::PlantInstance& instance : instances) {
        if (instance.plant_type == plant_type) {
            index.insert(instance.position[0], instance.position[2]);
        }
    }
    return index;
}

[[nodiscard]] std::unexpected<std::string> too_many(std::size_t count) {
    return std::unexpected("the result would hold " + std::to_string(count) +
                           " plants, more than " + std::to_string(world::kMaxPlantInstances));
}

[[nodiscard]] std::unexpected<std::string> too_large(std::uint32_t plant_type) {
    return std::unexpected("plant type " + std::to_string(plant_type) + " needs more than " +
                           std::to_string(kMaxScatterCells) +
                           " grid cells here; fill a smaller area or lower its density");
}

} // namespace

std::expected<VegetationEdit, std::string>
scatter_vegetation(world::Vegetation& vegetation, const world::Terrain& terrain,
                   core::Vec3 translation, ScatterArea area,
                   std::span<const std::uint32_t> plant_types) {
    if (auto valid = check_inputs(vegetation, terrain, translation); !valid) {
        return std::unexpected(valid.error());
    }
    if (!std::isfinite(area.min_x) || !std::isfinite(area.min_z) || !std::isfinite(area.max_x) ||
        !std::isfinite(area.max_z) || area.min_x > area.max_x || area.min_z > area.max_z) {
        return std::unexpected(std::string("the area is not a finite min-max rectangle"));
    }
    std::vector<std::uint32_t> types(plant_types.begin(), plant_types.end());
    std::ranges::sort(types);
    const auto [last, end] = std::ranges::unique(types);
    types.erase(last, end);
    for (const std::uint32_t type : types) {
        if (type >= vegetation.plant_types.size()) {
            return std::unexpected("plant type " + std::to_string(type) + " does not exist");
        }
    }

    // Each type's grid, checked before any work.
    std::vector<std::pair<std::uint32_t, Grid>> grids;
    for (const std::uint32_t type : types) {
        const world::PlantScatterRules& rules = vegetation.plant_types[type].scatter;
        const float densest = std::ranges::max(rules.layer_density);
        if (densest <= 0.0F) {
            continue; // the fill only clears this type
        }
        const Grid grid = make_grid(area, densest, rules.min_spacing);
        if (grid.cells() > static_cast<double>(kMaxScatterCells)) {
            return too_large(type);
        }
        grids.emplace_back(type, grid);
    }

    // The kept instances: every instance not of a filled type inside the area.
    std::vector<world::PlantInstance> result;
    result.reserve(vegetation.instances.size());
    for (const world::PlantInstance& instance : vegetation.instances) {
        const bool filled = std::ranges::binary_search(types, instance.plant_type) &&
                            inside(area, instance.position[0], instance.position[2]);
        if (!filled) {
            result.push_back(instance);
        }
    }
    const std::size_t kept = result.size();

    for (const auto& [type, grid] : grids) {
        const world::PlantScatterRules& rules = vegetation.plant_types[type].scatter;
        SpacingIndex spacing =
            index_of(std::span(result.data(), kept), type, grid.cell, rules.min_spacing);
        fill_grid(
            grid, stream_of(rules.seed, type, kFillSalt, 0), type, rules, terrain, translation,
            [&area](float x, float z) { return inside(area, x, z); },
            [&rules](const world::TerrainSurfacePoint& surface) {
                float density = 0.0F;
                for (std::size_t layer = 0; layer < rules.layer_density.size(); ++layer) {
                    density += rules.layer_density.at(layer) * surface.weights.at(layer);
                }
                return density;
            },
            spacing, result);
        if (result.size() > world::kMaxPlantInstances) {
            return too_many(result.size());
        }
    }

    const VegetationEdit edit{.added = result.size() - kept,
                              .removed = vegetation.instances.size() - kept};
    vegetation.instances = std::move(result);
    return edit;
}

std::expected<VegetationEdit, std::string> add_plants(world::Vegetation& vegetation,
                                                      const world::Terrain& terrain,
                                                      core::Vec3 translation,
                                                      const PlantBrush& brush) {
    if (auto valid = check_inputs(vegetation, terrain, translation); !valid) {
        return std::unexpected(valid.error());
    }
    if (brush.plant_type >= vegetation.plant_types.size()) {
        return std::unexpected("plant type " + std::to_string(brush.plant_type) +
                               " does not exist");
    }
    if (!std::isfinite(brush.center_x) || !std::isfinite(brush.center_z) ||
        !std::isfinite(brush.radius) || brush.radius <= 0.0F) {
        return std::unexpected(std::string("the brush needs a finite centre and radius > 0"));
    }
    if (!std::isfinite(brush.density) || brush.density <= 0.0F ||
        brush.density > world::kMaxPlantDensity) {
        return std::unexpected("the brush density is outside (0, " +
                               std::to_string(world::kMaxPlantDensity) + "]");
    }
    const world::PlantScatterRules& rules = vegetation.plant_types[brush.plant_type].scatter;
    const ScatterArea bounds{.min_x = brush.center_x - brush.radius,
                             .min_z = brush.center_z - brush.radius,
                             .max_x = brush.center_x + brush.radius,
                             .max_z = brush.center_z + brush.radius};
    const Grid grid = make_grid(bounds, brush.density, rules.min_spacing);
    if (grid.cells() > static_cast<double>(kMaxScatterCells)) {
        return too_large(brush.plant_type);
    }

    std::vector<world::PlantInstance> added;
    SpacingIndex spacing =
        index_of(vegetation.instances, brush.plant_type, grid.cell, rules.min_spacing);
    const float radius_squared = brush.radius * brush.radius;
    fill_grid(
        grid, stream_of(rules.seed, brush.plant_type, kBrushSalt, brush.seed), brush.plant_type,
        rules, terrain, translation,
        [&brush, radius_squared](float x, float z) {
            const float dx = x - brush.center_x;
            const float dz = z - brush.center_z;
            return (dx * dx) + (dz * dz) < radius_squared;
        },
        [&brush](const world::TerrainSurfacePoint&) { return brush.density; }, spacing, added);
    if (vegetation.instances.size() + added.size() > world::kMaxPlantInstances) {
        return too_many(vegetation.instances.size() + added.size());
    }
    vegetation.instances.insert(vegetation.instances.end(), added.begin(), added.end());
    return VegetationEdit{.added = added.size(), .removed = 0};
}

VegetationEdit erase_plants(world::Vegetation& vegetation, float center_x, float center_z,
                            float radius, std::optional<std::uint32_t> plant_type) {
    if (!std::isfinite(center_x) || !std::isfinite(center_z) || !std::isfinite(radius) ||
        radius <= 0.0F) {
        return {};
    }
    const float radius_squared = radius * radius;
    const std::size_t removed =
        std::erase_if(vegetation.instances, [&](const world::PlantInstance& instance) {
            if (plant_type.has_value() && instance.plant_type != *plant_type) {
                return false;
            }
            const float dx = instance.position[0] - center_x;
            const float dz = instance.position[2] - center_z;
            return (dx * dx) + (dz * dz) <= radius_squared;
        });
    return VegetationEdit{.added = 0, .removed = removed};
}

std::size_t resnap_vegetation(world::Vegetation& vegetation, const world::Terrain& terrain,
                              core::Vec3 translation) {
    if (!core::is_finite(translation)) {
        return 0;
    }
    std::size_t moved = 0;
    for (world::PlantInstance& instance : vegetation.instances) {
        const auto height = terrain_height_at(terrain, instance.position[0] - translation.x,
                                              instance.position[2] - translation.z);
        if (!height) {
            continue; // off the terrain: it stays
        }
        const float y = translation.y + *height;
        if (instance.position[1] != y) {
            instance.position[1] = y;
            ++moved;
        }
    }
    return moved;
}

} // namespace aurore::procedural
