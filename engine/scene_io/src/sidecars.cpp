#include <aurore/core/hash.hpp>
#include <aurore/scene_io/sidecars.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/vegetation.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <string>
#include <utility>

namespace aurore::scene_io {
namespace {

constexpr std::array<std::uint8_t, 4> kVegetationMagic = {'A', 'V', 'E', 'G'};

core::Error parse_error(std::string message) {
    return core::Error{.code = core::ErrorCode::Parse, .message = std::move(message)};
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

std::string content_addressed_name(std::string_view scene_stem, std::string_view role,
                                   std::span<const std::uint8_t> bytes,
                                   std::string_view extension) {
    std::string name;
    name.reserve(scene_stem.size() + role.size() + extension.size() + 18);
    name.append(scene_stem).append(".").append(role).append(".");
    name.append(core::to_hex16(core::fnv1a64(bytes))).append(extension);
    return name;
}

std::expected<TerrainSidecarBytes, core::Error> encode_terrain_data(const world::Terrain& terrain) {
    if (auto valid = world::validate_terrain(terrain); !valid) {
        return std::unexpected(
            core::Error{.code = core::ErrorCode::Invalid, .message = std::move(valid.error())});
    }
    TerrainSidecarBytes bytes;
    bytes.heights.resize(terrain.heights.size() * 2);
    for (std::size_t i = 0; i < terrain.heights.size(); ++i) {
        bytes.heights[2 * i] = static_cast<std::uint8_t>(terrain.heights[i] & 0xFFU);
        bytes.heights[(2 * i) + 1] = static_cast<std::uint8_t>(terrain.heights[i] >> 8U);
    }
    bytes.weights.assign(terrain.weights.begin(), terrain.weights.end());
    return bytes;
}

std::vector<std::uint8_t>
encode_vegetation_instances(std::span<const world::PlantInstance> instances) {
    std::vector<std::uint8_t> bytes;
    bytes.reserve(kVegetationHeaderSize + (instances.size() * kVegetationRecordSize));
    bytes.insert(bytes.end(), kVegetationMagic.begin(), kVegetationMagic.end());
    put_u32(bytes, kVegetationFileVersion);
    put_u32(bytes, static_cast<std::uint32_t>(kVegetationRecordSize));
    put_u32(bytes, static_cast<std::uint32_t>(instances.size()));
    for (const world::PlantInstance& instance : instances) {
        put_u32(bytes, instance.plant_type);
        for (const float axis : instance.position) {
            put_u32(bytes, std::bit_cast<std::uint32_t>(axis));
        }
        put_u32(bytes, std::bit_cast<std::uint32_t>(instance.yaw));
        put_u32(bytes, std::bit_cast<std::uint32_t>(instance.scale));
    }
    return bytes;
}

std::expected<std::vector<world::PlantInstance>, core::Error>
decode_vegetation_instances(std::span<const std::uint8_t> bytes) {
    if (bytes.size() < kVegetationHeaderSize) {
        return std::unexpected(parse_error("the file is shorter than its " +
                                           std::to_string(kVegetationHeaderSize) + " B header"));
    }
    if (!std::equal(kVegetationMagic.begin(), kVegetationMagic.end(), bytes.begin())) {
        return std::unexpected(parse_error("the file does not start with \"AVEG\""));
    }
    const std::uint32_t version = get_u32(bytes, 4);
    if (version != kVegetationFileVersion) {
        return std::unexpected(
            core::Error{.code = core::ErrorCode::Unsupported,
                        .message = "unknown vegetation file version " + std::to_string(version)});
    }
    const std::uint32_t record_size = get_u32(bytes, 8);
    if (record_size != kVegetationRecordSize) {
        return std::unexpected(parse_error("unknown record size " + std::to_string(record_size)));
    }
    const std::uint32_t count = get_u32(bytes, 12);
    if (count > world::kMaxPlantInstances) {
        return std::unexpected(parse_error(
            "more than " + std::to_string(world::kMaxPlantInstances) + " plant instances"));
    }
    const std::size_t expected = kVegetationHeaderSize + (std::size_t{count} * record_size);
    if (bytes.size() != expected) {
        return std::unexpected(parse_error("the file holds " + std::to_string(bytes.size()) +
                                           " B, not the " + std::to_string(expected) + " B of " +
                                           std::to_string(count) + " records"));
    }
    std::vector<world::PlantInstance> instances(count);
    std::size_t offset = kVegetationHeaderSize;
    for (world::PlantInstance& instance : instances) {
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

std::expected<std::vector<std::uint8_t>, core::Error>
encode_vegetation_data(const world::Vegetation& vegetation) {
    if (auto valid = world::validate_vegetation(vegetation); !valid) {
        return std::unexpected(
            core::Error{.code = core::ErrorCode::Invalid, .message = std::move(valid.error())});
    }
    return encode_vegetation_instances(vegetation.instances);
}

} // namespace aurore::scene_io
