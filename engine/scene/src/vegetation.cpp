#include <aurore/ecs/view.hpp>
#include <aurore/scene/vegetation.hpp>

#include <bit>
#include <cmath>
#include <cstring>
#include <fstream>
#include <glm/gtc/quaternion.hpp>
#include <variant>
#include <vector>

namespace aurore::scene {

namespace {

using Result = std::expected<void, std::string>;

constexpr std::array<std::uint8_t, 4> kVegetationMagic = {'A', 'V', 'E', 'G'};

Result fail(std::string message) {
    return std::unexpected(std::move(message));
}

bool in_range(float value, float low, float high) noexcept {
    return std::isfinite(value) && value >= low && value <= high;
}

bool finite(const core::Vec3& value) noexcept {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

Result check(bool ok, const std::string& what) {
    return ok ? Result{} : fail(what);
}

// "plant type 3 (fern) <what>", so the error names the value.
std::string type_label(std::size_t index, const ecs::PlantType& type) {
    return "plant type " + std::to_string(index) + " (" + type.name + ")";
}

Result validate_part(const std::string& label, std::size_t index, const ecs::PlantPart& part) {
    const std::string where = label + " part " + std::to_string(index);
    const glm::quat& rotation = part.rotation;
    if (!finite(part.position) || !std::isfinite(rotation.w) || !std::isfinite(rotation.x) ||
        !std::isfinite(rotation.y) || !std::isfinite(rotation.z)) {
        return fail(where + " has a non-finite position or rotation");
    }
    const core::Vec3& scale = part.scale;
    return check(finite(scale) && scale.x != 0.0F && scale.y != 0.0F && scale.z != 0.0F,
                 where + " has a zero or non-finite scale");
}

Result validate_trunk(const std::string& label, const ecs::Collider& trunk) {
    if (!finite(trunk.center)) {
        return fail(label + " has a non-finite trunk centre");
    }
    if (const auto* box = std::get_if<physics::BoxShape>(&trunk.shape); box != nullptr) {
        const core::Vec3& half = box->half_extents;
        return check(finite(half) && half.x > 0.0F && half.y > 0.0F && half.z > 0.0F,
                     label + " has a trunk box with a non-positive half extent");
    }
    const float radius = std::get<physics::SphereShape>(trunk.shape).radius;
    return check(std::isfinite(radius) && radius > 0.0F,
                 label + " has a trunk sphere with a non-positive radius");
}

Result validate_scatter(const std::string& label, const ecs::PlantScatterRules& rules) {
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

Result validate_type(std::size_t index, const ecs::PlantType& type) {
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

Result validate_grass(const ecs::GrassSettings& grass) {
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

void put_u32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8) {
        out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xFFU));
    }
}

std::uint32_t get_u32(std::span<const std::uint8_t> bytes, std::size_t offset) {
    std::uint32_t value = 0;
    for (unsigned i = 0; i < 4; ++i) {
        value |= static_cast<std::uint32_t>(bytes[offset + i]) << (8U * i);
    }
    return value;
}

} // namespace

std::expected<void, std::string> validate_vegetation_settings(const ecs::Vegetation& vegetation) {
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

std::expected<void, std::string> validate_vegetation(const ecs::Vegetation& vegetation) {
    if (auto result = validate_vegetation_settings(vegetation); !result) {
        return result;
    }
    if (vegetation.instances.size() > kMaxPlantInstances) {
        return fail("more than " + std::to_string(kMaxPlantInstances) + " plant instances");
    }
    for (std::size_t index = 0; index < vegetation.instances.size(); ++index) {
        const ecs::PlantInstance& instance = vegetation.instances[index];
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

std::vector<std::uint8_t>
encode_vegetation_instances(std::span<const ecs::PlantInstance> instances) {
    std::vector<std::uint8_t> bytes;
    bytes.reserve(kVegetationHeaderSize + (instances.size() * kVegetationRecordSize));
    bytes.insert(bytes.end(), kVegetationMagic.begin(), kVegetationMagic.end());
    put_u32(bytes, kVegetationFileVersion);
    put_u32(bytes, static_cast<std::uint32_t>(kVegetationRecordSize));
    put_u32(bytes, static_cast<std::uint32_t>(instances.size()));
    for (const ecs::PlantInstance& instance : instances) {
        put_u32(bytes, instance.plant_type);
        for (const float axis : instance.position) {
            put_u32(bytes, std::bit_cast<std::uint32_t>(axis));
        }
        put_u32(bytes, std::bit_cast<std::uint32_t>(instance.yaw));
        put_u32(bytes, std::bit_cast<std::uint32_t>(instance.scale));
    }
    return bytes;
}

std::expected<std::vector<ecs::PlantInstance>, std::string>
decode_vegetation_instances(std::span<const std::uint8_t> bytes) {
    if (bytes.size() < kVegetationHeaderSize) {
        return std::unexpected("the file is shorter than its " +
                               std::to_string(kVegetationHeaderSize) + " B header");
    }
    if (!std::equal(kVegetationMagic.begin(), kVegetationMagic.end(), bytes.begin())) {
        return std::unexpected(std::string("the file does not start with \"AVEG\""));
    }
    const std::uint32_t version = get_u32(bytes, 4);
    if (version != kVegetationFileVersion) {
        return std::unexpected("unknown vegetation file version " + std::to_string(version));
    }
    const std::uint32_t record_size = get_u32(bytes, 8);
    if (record_size != kVegetationRecordSize) {
        return std::unexpected("unknown record size " + std::to_string(record_size));
    }
    const std::uint32_t count = get_u32(bytes, 12);
    if (count > kMaxPlantInstances) {
        return std::unexpected("more than " + std::to_string(kMaxPlantInstances) +
                               " plant instances");
    }
    const std::size_t expected = kVegetationHeaderSize + (std::size_t{count} * record_size);
    if (bytes.size() != expected) {
        return std::unexpected("the file holds " + std::to_string(bytes.size()) + " B, not the " +
                               std::to_string(expected) + " B of " + std::to_string(count) +
                               " records");
    }
    std::vector<ecs::PlantInstance> instances(count);
    std::size_t offset = kVegetationHeaderSize;
    for (ecs::PlantInstance& instance : instances) {
        instance.plant_type = get_u32(bytes, offset);
        for (std::size_t axis = 0; axis < 3; ++axis) {
            instance.position[axis] = std::bit_cast<float>(get_u32(bytes, offset + 4 + (4 * axis)));
        }
        instance.yaw = std::bit_cast<float>(get_u32(bytes, offset + 16));
        instance.scale = std::bit_cast<float>(get_u32(bytes, offset + 20));
        offset += kVegetationRecordSize;
    }
    return instances;
}

std::expected<void, std::string> write_vegetation_data(const ecs::Vegetation& vegetation,
                                                       const std::filesystem::path& path) {
    if (auto result = validate_vegetation(vegetation); !result) {
        return result;
    }
    const std::vector<std::uint8_t> bytes = encode_vegetation_instances(vegetation.instances);
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file.is_open()) {
        return std::unexpected("cannot open " + path.string() + " for writing");
    }
    file.write(reinterpret_cast<const char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
    if (!file.good()) {
        return std::unexpected("cannot write " + path.string());
    }
    return {};
}

VegetationChoice choose_vegetation(ecs::Registry& registry) {
    VegetationChoice choice;
    for (auto [entity, vegetation] : ecs::View<ecs::Vegetation>(registry)) {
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

physics::BodyDesc tree_trunk_body(const ecs::PlantType& type, const ecs::PlantInstance& instance) {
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

std::vector<physics::BodyDesc> tree_trunk_bodies(ecs::Registry& registry) {
    std::vector<physics::BodyDesc> bodies;
    const VegetationChoice choice = choose_vegetation(registry);
    if (!choice.found) {
        return bodies;
    }
    const ecs::Vegetation& vegetation = registry.get<ecs::Vegetation>(choice.entity);
    if (!validate_vegetation(vegetation)) {
        return bodies;
    }
    for (const ecs::PlantInstance& instance : vegetation.instances) {
        const ecs::PlantType& type = vegetation.plant_types[instance.plant_type];
        if (type.tree) {
            bodies.push_back(tree_trunk_body(type, instance));
        }
    }
    return bodies;
}

} // namespace aurore::scene
