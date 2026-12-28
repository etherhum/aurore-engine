#include <aurore/core/camera.hpp>
#include <aurore/lighting/cluster_config.hpp>
#include <aurore/lighting/fog.hpp>
#include <aurore/lighting/light_culling.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <glm/geometric.hpp>
#include <glm/vec3.hpp>
#include <random>
#include <vector>

using namespace aurore;
using namespace aurore::lighting;

namespace {

struct View {
    core::Camera camera;
    ClusterView clusters;

    explicit View(float far_plane) {
        camera.position = {2.0F, 3.0F, 9.0F};
        camera.target = {-1.0F, 1.0F, 0.0F};
        camera.aspect = 16.0F / 9.0F;
        camera.near_plane = 0.1F;
        clusters = {.view = camera.view(),
                    .near_plane = camera.near_plane,
                    .far_plane = far_plane,
                    .tan_half_fov_y = std::tan(camera.fov_radians * 0.5F),
                    .aspect = camera.aspect};
    }
    // A place on the screen (0 to 1, y down) at a view depth.
    [[nodiscard]] glm::vec3 place(float u, float v, float depth) const {
        const glm::vec3 seen{((u * 2.0F) - 1.0F) * clusters.tan_half_fov_y * clusters.aspect *
                                 depth,
                             (1.0F - (v * 2.0F)) * clusters.tan_half_fov_y * depth, -depth};
        return {glm::inverse(clusters.view) * glm::vec4(seen, 1.0F)};
    }
    [[nodiscard]] ClusterBounds bounds(std::uint32_t cell) const {
        return cluster_bounds(clusters, cell % kClusterGridX, cell / kClusterGridX % kClusterGridY,
                              cell / (kClusterGridX * kClusterGridY));
    }
    [[nodiscard]] std::uint32_t count(const LightData& light) const {
        std::uint32_t found = 0;
        for (std::uint32_t cell = 0; cell < kClusterCount; ++cell) {
            found += light_reaches_cluster(light, clusters.view, bounds(cell)) ? 1U : 0U;
        }
        return found;
    }
};

LightData spot(const glm::vec3& position, const glm::vec3& direction, float outer, float range) {
    LightData light;
    light.type = static_cast<std::uint32_t>(LightType::Spot);
    light.range = range;
    const glm::vec3 unit = glm::normalize(direction);
    for (int i = 0; i < 3; ++i) {
        light.position_or_direction[i] = position[i];
        light.direction[i] = unit[i];
    }
    const SpotCone cone = spot_cone(outer * 0.7F, outer);
    light.cone_scale = cone.scale;
    light.cone_offset = cone.offset;
    return light;
}

} // namespace

TEST_CASE("no cluster that a cone lights is missed", "[lighting][light_culling]") {
    std::mt19937 random(25);
    std::uniform_real_distribution<float> unit(0.0F, 1.0F);
    const auto direction = [&] {
        glm::vec3 found;
        do {
            found = (glm::vec3(unit(random), unit(random), unit(random)) * 2.0F) - 1.0F;
        } while (glm::dot(found, found) > 1.0F || glm::dot(found, found) < 0.01F);
        return glm::normalize(found);
    };
    struct Case {
        float outer;
        float light_depth; // from the camera, in m
        float range;
    };
    for (const Case& test :
         {Case{1.0F, 2.0F, 20.0F}, Case{5.0F, 20.0F, 40.0F}, Case{45.0F, 0.5F, 10.0F},
          Case{45.0F, 30.0F, 10.0F}, Case{170.0F, 3.0F, 15.0F}, Case{170.0F, 80.0F, 30.0F},
          Case{1.0F, 280.0F, 300.0F}, Case{5.0F, 280.0F, 300.0F}}) {
        CAPTURE(test.outer, test.light_depth, test.range);
        const View view(300.0F);
        std::uint32_t lit = 0;
        std::uint32_t missed = 0;
        for (int i = 0; i < 60; ++i) {
            const glm::vec3 apex = view.place(unit(random), unit(random), test.light_depth);
            // Every third one shines at the camera, where the clusters are smallest.
            const glm::vec3 axis =
                i % 3 == 0 ? glm::normalize(view.camera.position - apex) : direction();
            const LightData light = spot(apex, axis, test.outer, test.range);
            // Places inside the cone, up to its very edge.
            for (int j = 0; j < 400; ++j) {
                const glm::vec3 side = glm::normalize(glm::cross(axis, direction()));
                const float edge = j % 2 == 0 ? 1.0F : std::sqrt(unit(random));
                const float angle = edge * test.outer * 0.4999F * 0.017453293F;
                const float distance = unit(random) * test.range;
                const glm::vec3 toward = (axis * std::cos(angle)) + (side * std::sin(angle));
                const glm::vec3 place = apex + (toward * distance);
                const glm::vec3 seen{view.clusters.view * glm::vec4(place, 1.0F)};
                const float depth = -seen.z;
                const float tan_y = view.clusters.tan_half_fov_y;
                const glm::vec2 uv{((seen.x / (depth * tan_y * view.clusters.aspect)) + 1.0F) *
                                       0.5F,
                                   (1.0F - (seen.y / (depth * tan_y))) * 0.5F};
                if (depth < 0.1F || depth > 300.0F || uv.x < 0.0F || uv.x > 1.0F || uv.y < 0.0F ||
                    uv.y > 1.0F) {
                    continue;
                }
                const glm::vec3 to_light = apex - place;
                const float reach = glm::length(to_light);
                if (punctual_light_attenuation(light, to_light / std::max(reach, 1e-4F), reach) <=
                    0.0F) {
                    continue;
                }
                ++lit;
                const std::uint32_t cell = fog_cluster_index(uv, depth, 0.1F, 300.0F);
                if (!light_reaches_cluster(light, view.clusters.view, view.bounds(cell))) {
                    ++missed;
                }
            }
        }
        CHECK(lit > 200);
        CHECK(missed == 0);
    }
}

TEST_CASE("a narrow cone fills far fewer clusters than a point light of its range",
          "[lighting][light_culling]") {
    const View view(100.0F);
    const glm::vec3 above{-1.0F, 6.0F, 0.0F};
    LightData light = spot(above, {0.0F, -1.0F, 0.0F}, 15.0F, 10.0F);
    const std::uint32_t narrow = view.count(light);
    light = spot(above, {0.0F, -1.0F, 0.0F}, 170.0F, 10.0F);
    const std::uint32_t wide = view.count(light);
    light.type = static_cast<std::uint32_t>(LightType::Point);
    const std::uint32_t point = view.count(light);
    CAPTURE(narrow, wide, point);
    CHECK(narrow > 0);
    CHECK(narrow * 4 < point);
    CHECK(narrow < wide);
    CHECK(wide < point);
    light.type = static_cast<std::uint32_t>(LightType::Directional);
    CHECK(view.count(light) == 0);
}

TEST_CASE("clusters overflow when more lights than they list reach one of them",
          "[lighting][light_culling]") {
    const View view(100.0F);
    const LightData beam = spot({-1.0F, 6.0F, 0.0F}, {0.0F, -1.0F, 0.0F}, 15.0F, 10.0F);
    std::vector<LightData> lights(1 + kMaxLightsPerCluster, beam);
    lights[0] = LightData{}; // the sun is in no cluster
    CHECK_FALSE(clusters_overflow(lights, view.clusters));
    lights.push_back(beam);
    CHECK(clusters_overflow(lights, view.clusters));
    // As many lights that do not meet.
    for (std::size_t i = 1; i < lights.size(); ++i) {
        lights[i].position_or_direction[0] = static_cast<float>(i) * 50.0F;
    }
    CHECK_FALSE(clusters_overflow(lights, view.clusters));

    // The same answer as from every cluster, with crowds of many sizes.
    std::mt19937 random(7);
    std::uniform_real_distribution<float> unit(0.0F, 1.0F);
    std::uint32_t overflows = 0;
    for (int i = 0; i < 24; ++i) {
        const float spread = 2.0F + static_cast<float>(i);
        lights.clear();
        for (int j = 0; j < 63; ++j) {
            const glm::vec3 place =
                (glm::vec3(unit(random), unit(random), unit(random)) - 0.5F) * (spread * 2.0F);
            lights.push_back(spot(place, {unit(random) - 0.5F, -1.0F, unit(random) - 0.5F},
                                  20.0F + (unit(random) * 100.0F), 8.0F));
        }
        bool overflow = false;
        for (std::uint32_t cell = 0; cell < kClusterCount && !overflow; ++cell) {
            const ClusterBounds bounds = view.bounds(cell);
            std::uint32_t count = 0;
            for (const LightData& light : lights) {
                count += light_reaches_cluster(light, view.clusters.view, bounds) ? 1U : 0U;
            }
            overflow = count > kMaxLightsPerCluster;
        }
        CHECK(clusters_overflow(lights, view.clusters) == overflow);
        overflows += overflow ? 1U : 0U;
    }
    CHECK(overflows > 0);
    CHECK(overflows < 24);
}
