#include <aurore/core/math.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/world/vegetation.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/gtc/quaternion.hpp>
#include <map>
#include <utility>
#include <variant>
#include <vector>

namespace aurore::world {

namespace {

using Result = std::expected<void, std::string>;

Result fail(std::string message) {
    return std::unexpected(std::move(message));
}

bool in_range(float value, float low, float high) noexcept {
    return std::isfinite(value) && value >= low && value <= high;
}

Result check(bool ok, const std::string& what) {
    return ok ? Result{} : fail(what);
}

// "plant type 3 (fern) <what>", so the error names the value.
std::string type_label(std::size_t index, const PlantType& type) {
    return "plant type " + std::to_string(index) + " (" + type.name + ")";
}

Result validate_part(const std::string& label, std::size_t index, const PlantPart& part) {
    const std::string where = label + " part " + std::to_string(index);
    const glm::quat& rotation = part.rotation;
    if (!core::is_finite(part.position) || !core::is_finite(rotation)) {
        return fail(where + " has a non-finite position or rotation");
    }
    const core::Vec3& scale = part.scale;
    return check(core::is_finite(scale) && scale.x != 0.0F && scale.y != 0.0F && scale.z != 0.0F,
                 where + " has a zero or non-finite scale");
}

Result validate_trunk(const std::string& label, const Collider& trunk) {
    if (!core::is_finite(trunk.center)) {
        return fail(label + " has a non-finite trunk centre");
    }
    if (const auto* box = std::get_if<physics::BoxShape>(&trunk.shape); box != nullptr) {
        const core::Vec3& half = box->half_extents;
        return check(core::is_finite(half) && half.x > 0.0F && half.y > 0.0F && half.z > 0.0F,
                     label + " has a trunk box with a non-positive half extent");
    }
    const float radius = std::get<physics::SphereShape>(trunk.shape).radius;
    return check(std::isfinite(radius) && radius > 0.0F,
                 label + " has a trunk sphere with a non-positive radius");
}

Result validate_scatter(const std::string& label, const PlantScatterRules& rules) {
    for (const float density : rules.layer_density) {
        if (!in_range(density, 0.0F, kMaxPlantDensity)) {
            return fail(label + " has a layer density outside [0, " +
                        std::to_string(kMaxPlantDensity) + "]");
        }
    }
    if (!in_range(rules.slope_min_degrees, 0.0F, 90.0F) ||
        !in_range(rules.slope_max_degrees, rules.slope_min_degrees, 90.0F)) {
        return fail(label + " has a slope range outside 0 <= min <= max <= 90 degrees");
    }
    if (!in_range(rules.height_min, 0.0F, 1.0F) ||
        !in_range(rules.height_max, rules.height_min, 1.0F)) {
        return fail(label + " has a height range outside 0 <= min <= max <= 1");
    }
    if (!in_range(rules.scale_min, kMinPlantScale, kMaxPlantScale) ||
        !in_range(rules.scale_max, rules.scale_min, kMaxPlantScale)) {
        return fail(label + " has a scale range outside its bounds or with min > max");
    }
    return check(in_range(rules.min_spacing, 0.0F, kMaxPlantSpacing),
                 label + " has a minimum spacing outside [0, " + std::to_string(kMaxPlantSpacing) +
                     "] m");
}

Result validate_type(std::size_t index, const PlantType& type) {
    const std::string label = type_label(index, type);
    if (type.parts.size() > kMaxPlantParts) {
        return fail(label + " has more than " + std::to_string(kMaxPlantParts) + " parts");
    }
    for (std::size_t part = 0; part < type.parts.size(); ++part) {
        if (auto result = validate_part(label, part, type.parts[part]); !result) {
            return result;
        }
    }
    if (!std::isfinite(type.draw_distance) || type.draw_distance <= 0.0F ||
        type.draw_distance > kMaxPlantDrawDistance) {
        return fail(label + " has a draw distance outside (0, " +
                    std::to_string(kMaxPlantDrawDistance) + "] m");
    }
    if (!in_range(type.stiffness, 0.0F, 1.0F)) {
        return fail(label + " has a stiffness outside [0, 1]");
    }
    if (auto result = validate_trunk(label, type.trunk); !result) {
        return result;
    }
    return validate_scatter(label, type.scatter);
}

Result validate_grass(const GrassSettings& grass) {
    for (const float density : grass.layer_density) {
        if (!in_range(density, 0.0F, kMaxGrassDensity)) {
            return fail("the grass has a layer density outside [0, " +
                        std::to_string(kMaxGrassDensity) + "] blades per m²");
        }
    }
    if (!in_range(grass.height_min, 0.0F, kMaxGrassBladeSize) || grass.height_min <= 0.0F ||
        !in_range(grass.height_max, grass.height_min, kMaxGrassBladeSize)) {
        return fail("the grass has a blade height range outside 0 < min <= max <= " +
                    std::to_string(kMaxGrassBladeSize) + " m");
    }
    if (!in_range(grass.width_min, 0.0F, kMaxGrassBladeSize) || grass.width_min <= 0.0F ||
        !in_range(grass.width_max, grass.width_min, kMaxGrassBladeSize)) {
        return fail("the grass has a blade width range outside 0 < min <= max <= " +
                    std::to_string(kMaxGrassBladeSize) + " m");
    }
    if (!in_range(grass.color_variation, 0.0F, 1.0F)) {
        return fail("the grass has a colour variation outside [0, 1]");
    }
    return check(std::isfinite(grass.draw_distance) && grass.draw_distance > 0.0F &&
                     grass.draw_distance <= kMaxGrassDrawDistance,
                 "the grass has a draw distance outside (0, " +
                     std::to_string(kMaxGrassDrawDistance) + "] m");
}

} // namespace

std::expected<void, std::string> validate_vegetation_settings(const Vegetation& vegetation) {
    if (vegetation.plant_types.size() > kMaxPlantTypes) {
        return fail("more than " + std::to_string(kMaxPlantTypes) + " plant types");
    }
    for (std::size_t index = 0; index < vegetation.plant_types.size(); ++index) {
        if (auto result = validate_type(index, vegetation.plant_types[index]); !result) {
            return result;
        }
    }
    return validate_grass(vegetation.grass);
}

std::expected<void, std::string> validate_vegetation(const Vegetation& vegetation) {
    if (auto result = validate_vegetation_settings(vegetation); !result) {
        return result;
    }
    if (vegetation.instances.size() > kMaxPlantInstances) {
        return fail("more than " + std::to_string(kMaxPlantInstances) + " plant instances");
    }
    for (std::size_t index = 0; index < vegetation.instances.size(); ++index) {
        const PlantInstance& instance = vegetation.instances[index];
        const std::string label = "plant instance " + std::to_string(index);
        if (instance.plant_type >= vegetation.plant_types.size()) {
            return fail(label + " has plant type " + std::to_string(instance.plant_type) + " of " +
                        std::to_string(vegetation.plant_types.size()));
        }
        for (const float axis : instance.position) {
            if (!std::isfinite(axis)) {
                return fail(label + " has a non-finite position");
            }
        }
        if (!std::isfinite(instance.yaw)) {
            return fail(label + " has a non-finite yaw");
        }
        if (!in_range(instance.scale, kMinPlantScale, kMaxPlantScale)) {
            return fail(label + " has a scale outside [" + std::to_string(kMinPlantScale) + ", " +
                        std::to_string(kMaxPlantScale) + "]");
        }
    }
    return {};
}

VegetationChoice choose_vegetation(ecs::Registry& registry) {
    VegetationChoice choice;
    for (auto [entity, vegetation] : ecs::View<Vegetation>(registry)) {
        (void)vegetation;
        if (!choice.found) {
            choice.entity = entity;
            choice.found = true;
        } else {
            ++choice.ignored;
        }
    }
    return choice;
}

physics::BodyDesc tree_trunk_body(const PlantType& type, const PlantInstance& instance) {
    const float scale = instance.scale;
    physics::Shape shape = type.trunk.shape;
    if (auto* box = std::get_if<physics::BoxShape>(&shape); box != nullptr) {
        box->half_extents *= scale;
    } else {
        std::get<physics::SphereShape>(shape).radius *= scale;
    }
    return physics::BodyDesc{
        .motion_type = physics::MotionType::Static,
        .position = {instance.position[0], instance.position[1], instance.position[2]},
        // The drawn plant's rotate_y(yaw) (scene_renderer::vegetation_instance_model).
        .rotation = glm::angleAxis(instance.yaw, core::Vec3{0.0F, 1.0F, 0.0F}),
        .shape = shape,
        .shape_offset = type.trunk.center * scale,
    };
}

std::vector<TreeTrunkTile> tree_trunk_tiles(ecs::Registry& registry) {
    const VegetationChoice choice = choose_vegetation(registry);
    if (!choice.found) {
        return {};
    }
    const Vegetation& vegetation = registry.get<Vegetation>(choice.entity);
    if (!validate_vegetation(vegetation)) {
        return {};
    }
    // Keyed by the tile's origin: it stays a float, as far out as a position can be.
    std::map<std::pair<float, float>, TreeTrunkTile> tiles;
    for (std::size_t i = 0; i < vegetation.instances.size(); ++i) {
        const PlantInstance& instance = vegetation.instances[i];
        const PlantType& type = vegetation.plant_types[instance.plant_type];
        if (!type.tree) {
            continue;
        }
        const float x = std::floor(instance.position[0] / kTreeTileSize) * kTreeTileSize;
        const float z = std::floor(instance.position[2] / kTreeTileSize) * kTreeTileSize;
        TreeTrunkTile& tile = tiles[{x, z}];
        tile.origin = {x, 0.0F, z};
        tile.trunks.push_back(tree_trunk_body(type, instance));
        tile.instances.push_back(static_cast<std::uint32_t>(i));
    }
    std::vector<TreeTrunkTile> ordered;
    ordered.reserve(tiles.size());
    for (auto& [key, tile] : tiles) {
        ordered.push_back(std::move(tile));
    }
    return ordered;
}

} // namespace aurore::world
