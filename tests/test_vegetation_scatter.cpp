// 0038:T002a (ADR-0037 section 4): the deterministic scatter-by-rules fill, the Add and Erase
// brushes and the height re-snap after a terrain height edit; terrain_surface_at, the surface
// sampler they share with the editor's brushes.
#include <aurore/procedural/terrain_generation.hpp>
#include <aurore/procedural/vegetation_scatter.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/terrain_data.hpp>
#include <aurore/world/vegetation.hpp>
#include <aurore/world/vegetation_data.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <vector>

using aurore::core::Vec3;
using aurore::world::PlantInstance;
using aurore::world::PlantType;
using aurore::world::Terrain;
using aurore::world::Vegetation;
using Catch::Approx;
namespace procedural = aurore::procedural;
namespace world = aurore::world;

namespace {

constexpr Vec3 kTranslation{10.0F, -3.0F, -5.0F};

// A flat 64 m terrain at height `level` (of the 16-bit range) whose layer is `layer_of(x)` by
// sample column.
template <class LayerOf> Terrain flat_terrain(std::uint16_t level, LayerOf layer_of) {
    Terrain terrain;
    terrain.sample_count = 65;
    terrain.spacing = 1.0F;
    terrain.height_scale = 20.0F;
    const std::size_t n = terrain.sample_count;
    terrain.heights.assign(n * n, level);
    terrain.weights.assign(n * n * 4, 0);
    for (std::size_t z = 0; z < n; ++z) {
        for (std::size_t x = 0; x < n; ++x) {
            terrain.weights[(((z * n) + x) * 4) + layer_of(x)] = 255;
        }
    }
    return terrain;
}

Terrain grass_terrain() {
    return flat_terrain(32768, [](std::size_t) { return std::size_t{1}; });
}

// A generated hilly terrain (slopes and heights vary).
Terrain hilly_terrain() {
    Terrain settings;
    settings.sample_count = 65;
    settings.spacing = 1.0F;
    settings.height_scale = 30.0F;
    settings.generator.wavelength_meters = 32.0F;
    settings.generator.seed = 9;
    return procedural::make_generated_terrain(settings);
}

PlantType plant(float grass_density, float spacing, std::uint32_t seed = 1) {
    PlantType type;
    type.name = "fern";
    type.scatter.layer_density = {0.0F, grass_density, 0.0F, 0.0F};
    type.scatter.slope_min_degrees = 0.0F;
    type.scatter.slope_max_degrees = 90.0F;
    type.scatter.height_min = 0.0F;
    type.scatter.height_max = 1.0F;
    type.scatter.scale_min = 0.7F;
    type.scatter.scale_max = 1.3F;
    type.scatter.min_spacing = spacing;
    type.scatter.seed = seed;
    return type;
}

Vegetation vegetation_with(std::vector<PlantType> types) {
    Vegetation vegetation;
    vegetation.plant_types = std::move(types);
    return vegetation;
}

// The terrain covers x in [-22, 42] and z in [-37, 27] at kTranslation.
constexpr procedural::ScatterArea kArea{
    .min_x = -15.0F, .min_z = -30.0F, .max_x = 25.0F, .max_z = 10.0F};

const std::array<std::uint32_t, 1> kFirst{0};

float min_distance_of_type(const std::vector<PlantInstance>& instances, std::uint32_t type) {
    float closest = std::numeric_limits<float>::infinity();
    for (std::size_t a = 0; a < instances.size(); ++a) {
        for (std::size_t b = a + 1; b < instances.size(); ++b) {
            if (instances[a].plant_type != type || instances[b].plant_type != type) {
                continue;
            }
            const float dx = instances[a].position[0] - instances[b].position[0];
            const float dz = instances[a].position[2] - instances[b].position[2];
            closest = std::min(closest, std::sqrt((dx * dx) + (dz * dz)));
        }
    }
    return closest;
}

bool on_surface(const PlantInstance& instance, const Terrain& terrain) {
    const auto height = world::terrain_height_at(terrain, instance.position[0] - kTranslation.x,
                                                 instance.position[2] - kTranslation.z);
    return height.has_value() && instance.position[1] == kTranslation.y + *height;
}

} // namespace

TEST_CASE("terrain_surface_at gives the triangle's height and slope and blended weights",
          "[vegetation][terrain]") {
    Terrain terrain = flat_terrain(0, [](std::size_t x) { return x < 32 ? 0U : 1U; });
    // A ramp along +x: 1000 16-bit steps per sample.
    const std::size_t n = terrain.sample_count;
    for (std::size_t z = 0; z < n; ++z) {
        for (std::size_t x = 0; x < n; ++x) {
            terrain.heights[(z * n) + x] = static_cast<std::uint16_t>(x * 1000);
        }
    }
    const float rise = 1000.0F / 65535.0F * terrain.height_scale; // meters per meter
    const auto point = world::terrain_surface_at(terrain, 0.25F, 0.5F);
    REQUIRE(point.has_value());
    CHECK(point->height == Approx(32.25F * rise));
    CHECK(point->slope_degrees ==
          Approx(std::atan(rise) * 180.0F / std::numbers::pi_v<float>).margin(1.0e-3));
    // Between column 32 (layer 1) and 31 (layer 0): x = -0.5 is half way.
    const auto border = world::terrain_surface_at(terrain, -0.5F, 0.0F);
    REQUIRE(border.has_value());
    CHECK(border->weights[0] == Approx(0.5F));
    CHECK(border->weights[1] == Approx(0.5F));
    CHECK(world::terrain_height_at(terrain, 0.25F, 0.5F) == point->height);
    CHECK_FALSE(world::terrain_surface_at(terrain, 32.5F, 0.0F).has_value());
    CHECK_FALSE(world::terrain_surface_at(terrain, std::nanf(""), 0.0F).has_value());
    terrain.heights.pop_back();
    CHECK_FALSE(world::terrain_surface_at(terrain, 0.0F, 0.0F).has_value());
}

TEST_CASE("a fill is deterministic per seed and replaces its types inside the area",
          "[vegetation][scatter]") {
    const Terrain terrain = grass_terrain();
    Vegetation first = vegetation_with({plant(20.0F, 1.0F)});
    const auto edit = procedural::scatter_vegetation(first, terrain, kTranslation, kArea, kFirst);
    REQUIRE(edit.has_value());
    CHECK(edit->added == first.instances.size());
    CHECK(edit->removed == 0);
    // 1600 m² at 20 per 100 m² is 320 expected.
    CHECK(first.instances.size() > 240);
    CHECK(first.instances.size() < 400);

    Vegetation second = vegetation_with({plant(20.0F, 1.0F)});
    REQUIRE(
        procedural::scatter_vegetation(second, terrain, kTranslation, kArea, kFirst).has_value());
    CHECK(second.instances == first.instances);

    // Filling again replaces rather than adds.
    const std::vector<PlantInstance> before = first.instances;
    const auto again = procedural::scatter_vegetation(first, terrain, kTranslation, kArea, kFirst);
    REQUIRE(again.has_value());
    CHECK(first.instances == before);
    CHECK(again->removed == before.size());
    CHECK(again->added == before.size());

    Vegetation other_seed = vegetation_with({plant(20.0F, 1.0F, 2)});
    REQUIRE(procedural::scatter_vegetation(other_seed, terrain, kTranslation, kArea, kFirst)
                .has_value());
    CHECK(other_seed.instances != first.instances);
}

TEST_CASE("a fill keeps every rule", "[vegetation][scatter]") {
    const Terrain terrain = grass_terrain();
    Vegetation vegetation = vegetation_with({plant(60.0F, 1.5F)});
    REQUIRE(procedural::scatter_vegetation(vegetation, terrain, kTranslation, kArea, kFirst)
                .has_value());
    REQUIRE_FALSE(vegetation.instances.empty());
    for (const PlantInstance& instance : vegetation.instances) {
        CHECK(instance.plant_type == 0);
        CHECK(instance.position[0] >= kArea.min_x);
        CHECK(instance.position[0] < kArea.max_x);
        CHECK(instance.position[2] >= kArea.min_z);
        CHECK(instance.position[2] < kArea.max_z);
        CHECK(on_surface(instance, terrain));
        CHECK(instance.scale >= 0.7F);
        CHECK(instance.scale <= 1.3F);
        CHECK(instance.yaw >= 0.0F);
        CHECK(instance.yaw < 2.0F * std::numbers::pi_v<float>);
    }
    CHECK(min_distance_of_type(vegetation.instances, 0) >= 1.5F);
    CHECK(world::validate_vegetation(vegetation).has_value());

    // Only the layers with a density get plants: layer 1 lies at x >= 0 local, x >= 10 world.
    const Terrain halves = flat_terrain(32768, [](std::size_t x) { return x < 32 ? 0U : 1U; });
    Vegetation layered = vegetation_with({plant(60.0F, 0.5F)});
    REQUIRE(
        procedural::scatter_vegetation(layered, halves, kTranslation, kArea, kFirst).has_value());
    REQUIRE_FALSE(layered.instances.empty());
    for (const PlantInstance& instance : layered.instances) {
        CHECK(instance.position[0] > kTranslation.x - 1.0F);
    }

    // Slope and height limits on a hilly terrain.
    const Terrain hills = hilly_terrain();
    PlantType picky = plant(200.0F, 0.0F);
    picky.scatter.slope_max_degrees = 15.0F;
    picky.scatter.height_min = 0.4F;
    picky.scatter.height_max = 0.8F;
    Vegetation limited = vegetation_with({picky});
    REQUIRE(
        procedural::scatter_vegetation(limited, hills, kTranslation, kArea, kFirst).has_value());
    REQUIRE_FALSE(limited.instances.empty());
    for (const PlantInstance& instance : limited.instances) {
        const auto surface = world::terrain_surface_at(hills, instance.position[0] - kTranslation.x,
                                                       instance.position[2] - kTranslation.z);
        REQUIRE(surface.has_value());
        CHECK(surface->slope_degrees <= 15.0F);
        CHECK(surface->height / hills.height_scale >= 0.4F);
        CHECK(surface->height / hills.height_scale <= 0.8F);
    }
}

TEST_CASE("a fill keeps other types and instances outside the area, and adjacent fills line up",
          "[vegetation][scatter]") {
    const Terrain terrain = grass_terrain();
    Vegetation vegetation = vegetation_with({plant(20.0F, 0.0F), plant(20.0F, 0.0F, 7)});
    const PlantInstance outside{.plant_type = 0, .position = {100.0F, 0.0F, 0.0F}};
    const PlantInstance other_type{.plant_type = 1, .position = {0.0F, 0.0F, 0.0F}};
    const PlantInstance replaced{.plant_type = 0, .position = {0.0F, 0.0F, 0.0F}};
    vegetation.instances = {outside, other_type, replaced};
    const auto edit =
        procedural::scatter_vegetation(vegetation, terrain, kTranslation, kArea, kFirst);
    REQUIRE(edit.has_value());
    CHECK(edit->removed == 1);
    REQUIRE(vegetation.instances.size() == 2 + edit->added);
    CHECK(vegetation.instances[0] == outside);
    CHECK(vegetation.instances[1] == other_type);

    // One fill over the whole area places the same plants as two fills over its halves.
    Vegetation whole = vegetation_with({plant(20.0F, 0.0F)});
    REQUIRE(
        procedural::scatter_vegetation(whole, terrain, kTranslation, kArea, kFirst).has_value());
    Vegetation halves = vegetation_with({plant(20.0F, 0.0F)});
    procedural::ScatterArea left = kArea;
    left.max_x = 5.0F;
    procedural::ScatterArea right = kArea;
    right.min_x = 5.0F;
    REQUIRE(
        procedural::scatter_vegetation(halves, terrain, kTranslation, left, kFirst).has_value());
    REQUIRE(
        procedural::scatter_vegetation(halves, terrain, kTranslation, right, kFirst).has_value());
    const auto sorted = [](std::vector<PlantInstance> instances) {
        std::ranges::sort(instances, [](const PlantInstance& a, const PlantInstance& b) {
            return a.position < b.position;
        });
        return instances;
    };
    CHECK(sorted(whole.instances) == sorted(halves.instances));
}

TEST_CASE("a fill refuses bad input and changes nothing", "[vegetation][scatter]") {
    const Terrain terrain = grass_terrain();
    Vegetation vegetation = vegetation_with({plant(20.0F, 1.0F)});
    vegetation.instances = {PlantInstance{.plant_type = 0, .position = {1.0F, 2.0F, 3.0F}}};
    const Vegetation before = vegetation;
    const std::array<std::uint32_t, 1> missing{1};
    CHECK_FALSE(procedural::scatter_vegetation(vegetation, terrain, kTranslation, kArea, missing));
    procedural::ScatterArea reversed = kArea;
    std::swap(reversed.min_x, reversed.max_x);
    CHECK_FALSE(
        procedural::scatter_vegetation(vegetation, terrain, kTranslation, reversed, kFirst));
    procedural::ScatterArea not_finite = kArea;
    not_finite.max_z = std::numeric_limits<float>::infinity();
    CHECK_FALSE(
        procedural::scatter_vegetation(vegetation, terrain, kTranslation, not_finite, kFirst));
    CHECK_FALSE(procedural::scatter_vegetation(vegetation, terrain, Vec3{std::nanf(""), 0.0F, 0.0F},
                                               kArea, kFirst));
    Terrain broken = terrain;
    broken.heights.pop_back();
    CHECK_FALSE(procedural::scatter_vegetation(vegetation, broken, kTranslation, kArea, kFirst));
    // Too many grid cells: the densest type over a huge area.
    Vegetation dense = vegetation_with({plant(world::kMaxPlantDensity, 0.0F)});
    const procedural::ScatterArea huge{
        .min_x = -1.0e5F, .min_z = -1.0e5F, .max_x = 1.0e5F, .max_z = 1.0e5F};
    CHECK_FALSE(procedural::scatter_vegetation(dense, terrain, kTranslation, huge, kFirst));
    CHECK(vegetation == before);
    // Invalid settings.
    vegetation.plant_types[0].scatter.min_spacing = -1.0F;
    CHECK_FALSE(procedural::scatter_vegetation(vegetation, terrain, kTranslation, kArea, kFirst));
    // A type with no density only clears its area.
    Vegetation empty = vegetation_with({plant(0.0F, 1.0F)});
    empty.instances = {PlantInstance{.plant_type = 0, .position = {0.0F, 0.0F, 0.0F}}};
    const auto cleared =
        procedural::scatter_vegetation(empty, terrain, kTranslation, kArea, kFirst);
    REQUIRE(cleared.has_value());
    CHECK(cleared->removed == 1);
    CHECK(empty.instances.empty());
}

TEST_CASE("the Add brush fills its circle up to the spacing and never stacks",
          "[vegetation][scatter]") {
    const Terrain terrain = grass_terrain();
    Vegetation vegetation = vegetation_with({plant(0.0F, 2.0F), plant(0.0F, 2.0F)});
    vegetation.instances = {PlantInstance{.plant_type = 1, .position = {12.0F, 0.0F, -4.0F}}};
    procedural::PlantBrush brush{.center_x = 12.0F,
                                 .center_z = -4.0F,
                                 .radius = 6.0F,
                                 .density = 400.0F,
                                 .plant_type = 0,
                                 .seed = 1};
    const auto first = procedural::add_plants(vegetation, terrain, kTranslation, brush);
    REQUIRE(first.has_value());
    CHECK(first->added > 0);
    CHECK(first->removed == 0);
    CHECK(vegetation.instances.size() == 1 + first->added);
    // The same dab is deterministic: nothing more fits where it already placed plants.
    Vegetation repeat = vegetation;
    const auto same = procedural::add_plants(repeat, terrain, kTranslation, brush);
    REQUIRE(same.has_value());
    CHECK(same->added == 0);
    for (std::uint32_t seed = 2; seed < 30; ++seed) {
        brush.seed = seed;
        REQUIRE(procedural::add_plants(vegetation, terrain, kTranslation, brush).has_value());
    }
    for (std::size_t i = 1; i < vegetation.instances.size(); ++i) {
        const PlantInstance& instance = vegetation.instances[i];
        CHECK(instance.plant_type == 0);
        const float dx = instance.position[0] - brush.center_x;
        const float dz = instance.position[2] - brush.center_z;
        CHECK((dx * dx) + (dz * dz) < brush.radius * brush.radius);
        CHECK(on_surface(instance, terrain));
    }
    CHECK(min_distance_of_type(vegetation.instances, 0) >= 2.0F);
    // A 6 m circle (113 m²) holds about 30 plants 2 m apart at best; random dabs jam near 20.
    CHECK(vegetation.instances.size() - 1 > 10);
    CHECK(vegetation.instances.size() - 1 < 40);

    const Vegetation before = vegetation;
    brush.density = 0.0F;
    CHECK_FALSE(procedural::add_plants(vegetation, terrain, kTranslation, brush));
    brush.density = 10.0F;
    brush.radius = 0.0F;
    CHECK_FALSE(procedural::add_plants(vegetation, terrain, kTranslation, brush));
    brush.radius = 5.0F;
    brush.plant_type = 2;
    CHECK_FALSE(procedural::add_plants(vegetation, terrain, kTranslation, brush));
    CHECK(vegetation == before);
    // Off the terrain nothing is added.
    brush.plant_type = 0;
    brush.center_x = 500.0F;
    const auto off = procedural::add_plants(vegetation, terrain, kTranslation, brush);
    REQUIRE(off.has_value());
    CHECK(off->added == 0);
}

TEST_CASE("the Erase brush removes the plants of its type in its circle", "[vegetation][scatter]") {
    Vegetation vegetation = vegetation_with({plant(0.0F, 0.0F), plant(0.0F, 0.0F)});
    vegetation.instances = {
        PlantInstance{.plant_type = 0, .position = {0.0F, 0.0F, 0.0F}},
        PlantInstance{.plant_type = 1, .position = {1.0F, 5.0F, 0.0F}},
        PlantInstance{.plant_type = 0, .position = {3.0F, 0.0F, 0.0F}},
        PlantInstance{.plant_type = 0, .position = {0.0F, 0.0F, 1.5F}},
    };
    const auto typed = procedural::erase_plants(vegetation, 0.0F, 0.0F, 2.0F, 0U);
    CHECK(typed.removed == 2);
    REQUIRE(vegetation.instances.size() == 2);
    CHECK(vegetation.instances[0].plant_type == 1);
    CHECK(vegetation.instances[1].position[0] == 3.0F);
    const auto all = procedural::erase_plants(vegetation, 2.0F, 0.0F, 1.0F, std::nullopt);
    CHECK(all.removed == 2);
    CHECK(vegetation.instances.empty());
    vegetation.instances = {PlantInstance{}};
    CHECK(procedural::erase_plants(vegetation, 0.0F, 0.0F, 0.0F, std::nullopt).removed == 0);
    CHECK(procedural::erase_plants(vegetation, std::nanf(""), 0.0F, 5.0F, std::nullopt).removed ==
          0);
    CHECK(vegetation.instances.size() == 1);
}

TEST_CASE("the re-snap puts every plant over the terrain back on the edited surface",
          "[vegetation][scatter]") {
    Terrain terrain = hilly_terrain();
    Vegetation vegetation = vegetation_with({plant(0.0F, 0.0F)});
    vegetation.plant_types[0].scatter.layer_density = {30.0F, 30.0F, 30.0F, 30.0F};
    REQUIRE(procedural::scatter_vegetation(vegetation, terrain, kTranslation, kArea, kFirst)
                .has_value());
    REQUIRE(vegetation.instances.size() > 50);
    const PlantInstance outside{.plant_type = 0, .position = {500.0F, 7.0F, 0.0F}, .yaw = 1.0F};
    vegetation.instances.push_back(outside);
    const Vegetation before = vegetation;

    // Painting the layers moves nothing.
    std::ranges::fill(terrain.weights, std::uint8_t{0});
    CHECK(procedural::resnap_vegetation(vegetation, terrain, kTranslation) == 0);
    CHECK(vegetation == before);

    // A height edit (here a regenerate with another seed) moves the plants on it, XZ kept.
    Terrain edited = terrain;
    edited.generator.seed = 4;
    edited = procedural::make_generated_terrain(edited);
    const std::size_t moved = procedural::resnap_vegetation(vegetation, edited, kTranslation);
    CHECK(moved > 0);
    CHECK(moved <= before.instances.size() - 1);
    REQUIRE(vegetation.instances.size() == before.instances.size());
    for (std::size_t i = 0; i + 1 < vegetation.instances.size(); ++i) {
        const PlantInstance& instance = vegetation.instances[i];
        CHECK(on_surface(instance, edited));
        CHECK(instance.position[0] == before.instances[i].position[0]);
        CHECK(instance.position[2] == before.instances[i].position[2]);
        CHECK(instance.yaw == before.instances[i].yaw);
        CHECK(instance.scale == before.instances[i].scale);
    }
    CHECK(vegetation.instances.back() == outside);
    // A translation that is not finite or unusable data moves none.
    CHECK(procedural::resnap_vegetation(vegetation, terrain, Vec3{0.0F, std::nanf(""), 0.0F}) == 0);
    edited.heights.clear();
    CHECK(procedural::resnap_vegetation(vegetation, edited, kTranslation) == 0);
}
