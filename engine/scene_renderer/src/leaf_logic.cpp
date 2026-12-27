#include <aurore/scene_renderer/leaf_logic.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <limits>
#include <optional>
#include <utility>

namespace aurore::scene_renderer {

namespace {

struct Box {
    core::Vec3 min{std::numeric_limits<float>::max()};
    core::Vec3 max{std::numeric_limits<float>::lowest()};
};

// The box of a tree's crown at the plant's origin and scale 1.
[[nodiscard]] std::optional<Box> crown_box(const VegetationTypeInput& type,
                                           std::span<const VegetationDrawInput> draws) {
    if (!type.tree) {
        return std::nullopt;
    }
    const auto parts = draws.subspan(type.first_draw, type.draw_count);
    const bool any_masked = std::ranges::any_of(parts, &VegetationDrawInput::alpha_masked);
    Box box;
    for (const VegetationDrawInput& part : parts) {
        if (part.alpha_masked || !any_masked) {
            box.min = glm::min(box.min, part.center - part.half_size);
            box.max = glm::max(box.max, part.center + part.half_size);
        }
    }
    if (!any_masked) {
        box.min.y += 0.4F * (box.max.y - box.min.y); // the trunk
    }
    const core::Vec3 size = box.max - box.min;
    const bool usable =
        std::isfinite(size.x + size.y + size.z) && size.x + size.z > 0.0F && size.y > 0.0F;
    return usable ? std::optional(box) : std::nullopt;
}

[[nodiscard]] core::Vec3 center_of(const LeafCrown& crown) noexcept {
    return glm::make_vec3(crown.center);
}

[[nodiscard]] float area_of(const LeafCrown& crown) noexcept {
    return glm::pi<float>() * crown.half_width * crown.half_width;
}

template <std::size_t N> void put(float (&destination)[N], const core::Vec3& value) noexcept {
    static_assert(N == 3);
    std::memcpy(destination, glm::value_ptr(value), sizeof(destination));
}

} // namespace

std::array<std::uint32_t, kLeafIndexCount> leaf_indices() noexcept {
    std::array<std::uint32_t, kLeafIndexCount> indices{};
    std::size_t next = 0;
    for (std::uint32_t section = 0; section + 1 < kLeafSections; ++section) {
        for (std::uint32_t half = 0; half < 2; ++half) {
            const std::uint32_t corner = (section * 3) + half;
            for (const std::uint32_t index :
                 {corner, corner + 1, corner + 3, corner + 3, corner + 1, corner + 4}) {
                indices.at(next++) = index;
            }
        }
    }
    return indices;
}

std::vector<LeafCrown> tree_crowns(const VegetationInput& vegetation) {
    std::vector<std::optional<Box>> boxes;
    boxes.reserve(vegetation.types.size());
    for (const VegetationTypeInput& type : vegetation.types) {
        boxes.push_back(crown_box(type, vegetation.draws));
    }
    std::vector<LeafCrown> crowns;
    for (const VegetationInstance& plant : vegetation.instances) {
        const std::optional<Box>& box = boxes[plant.plant_type];
        if (!box.has_value()) {
            continue;
        }
        const core::Vec3 middle = (box->min + box->max) * (0.5F * plant.scale);
        const core::Vec3 half = (box->max - box->min) * (0.5F * plant.scale);
        const float c = std::cos(plant.yaw);
        const float s = std::sin(plant.yaw);
        LeafCrown crown{};
        put(crown.center,
            glm::make_vec3(plant.position) + core::Vec3{(c * middle.x) + (s * middle.z), middle.y,
                                                        (c * middle.z) - (s * middle.x)});
        crown.half_width = 0.5F * (half.x + half.z);
        crown.half_height = half.y;
        crowns.push_back(crown);
    }
    return crowns;
}

std::vector<LeafCrown> crowns_near(std::span<const LeafCrown> crowns, const core::Vec3& camera) {
    std::vector<std::pair<float, std::size_t>> found; // the distance to its edge, and its index
    for (std::size_t i = 0; i < crowns.size(); ++i) {
        const core::Vec3 apart = center_of(crowns[i]) - camera;
        const float distance = std::hypot(apart.x, apart.z) - crowns[i].half_width;
        if (distance < kLeafRange) {
            found.emplace_back(distance, i);
        }
    }
    if (found.size() > gpu_layouts::kMaxLeafCrowns) {
        std::ranges::nth_element(found, found.begin() + gpu_layouts::kMaxLeafCrowns);
        found.resize(gpu_layouts::kMaxLeafCrowns);
        std::ranges::sort(found, {}, &std::pair<float, std::size_t>::second);
    }
    std::vector<LeafCrown> near;
    near.reserve(found.size());
    float area = 0.0F;
    for (const auto& [distance, index] : found) {
        area += area_of(crowns[index]);
        near.push_back(crowns[index]);
        near.back().share = area;
    }
    for (LeafCrown& crown : near) {
        crown.share = area > 0.0F ? crown.share / area : 1.0F;
    }
    return near;
}

float leaves_on(std::span<const LeafCrown> near) noexcept {
    float leaves = 0.0F;
    for (const LeafCrown& crown : near) {
        leaves += kLeavesPerSquareMetre * area_of(crown);
    }
    return leaves;
}

glm::vec2 pusher_velocity(std::span<const GrassPusher> pushers) noexcept {
    // The strength tells the age. The latest sample may be of this very moment.
    for (std::size_t i = 1; i < pushers.size(); ++i) {
        const double age = kGrassRecoverySeconds * (1.0 - pushers[i].strength);
        if (age >= 0.5 * kGrassTrailInterval) {
            const glm::vec2 velocity =
                glm::vec2{pushers[0].x - pushers[i].x, pushers[0].z - pushers[i].z} /
                static_cast<float>(age);
            // False for a velocity that is no number.
            return glm::length(velocity) <= kLeafMaxWalkSpeed ? velocity : glm::vec2{0.0F};
        }
    }
    return glm::vec2{0.0F};
}

LeafParams make_leaf_params(const ParticleInput& input, std::uint32_t slots,
                            std::span<const LeafCrown> near, const core::Vec3& camera,
                            double time_seconds, double time_step, bool spread) noexcept {
    LeafParams params{};
    put(params.camera_position, camera);
    params.time = wind_time_seconds(time_seconds);
    params.time_step = particle_time_step(time_step);
    const core::Vec3& wind = input.wind_velocity;
    if (std::isfinite(wind.x) && std::isfinite(wind.y) && std::isfinite(wind.z)) {
        put(params.wind, wind);
    }
    params.gustiness =
        std::isfinite(input.wind_gustiness) ? std::clamp(input.wind_gustiness, 0.0F, 1.0F) : 0.0F;
    put(params.color_first, input.leaf_color_first);
    put(params.color_second, input.leaf_color_second);
    params.in_use = particles_in_use(input.leaves, slots);
    const float part = slots > 0 ? params.in_use / static_cast<float>(slots) : 0.0F;
    params.births =
        static_cast<std::uint32_t>(std::ceil(std::min(params.in_use, part * leaves_on(near))));
    params.crown_count = static_cast<std::uint32_t>(near.size());
    params.flags = spread ? gpu_layouts::kLeavesSpread : 0U;
    if (!input.pushers.empty()) {
        const GrassPusher& now = input.pushers.front();
        const glm::vec2 velocity = pusher_velocity(input.pushers);
        put(params.feet, {now.x, input.feet_height, now.z});
        params.feet_radius = now.radius;
        params.feet_velocity[0] = velocity.x;
        params.feet_velocity[1] = velocity.y;
    }
    return params;
}

} // namespace aurore::scene_renderer
