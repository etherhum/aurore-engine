// Behavioural tests of the terrain's collision (ADR-0035 section 3, 0037:T001a): the private Jolt
// height field against its documented layout, its descriptor checks and rebuild, the one colliding
// terrain that PhysicsSync builds in Play, and the character standing, walking and jumping on a
// generated terrain with the camera's sphere cast seeing it. Window- and ImGui-free, against the
// real Jolt backend.
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/input/actions.hpp>
#include <aurore/physics/physics_backend.hpp>
#include <aurore/procedural/terrain_generation.hpp>
#include <aurore/simulation/character_system.hpp>
#include <aurore/simulation/physics_sync.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>
#include <aurore/world/terrain.hpp>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <vector>

using aurore::core::Vec3;
using aurore::ecs::Entity;
using aurore::ecs::Name;
using aurore::ecs::Registry;
using aurore::input::ActionState;
using aurore::input::Axis2;
using aurore::physics::BodyHandle;
using aurore::physics::HeightFieldDesc;
using aurore::physics::PhysicsBackend;
using aurore::physics::SphereCast;
using aurore::simulation::CharacterSystem;
using aurore::simulation::PhysicsSync;
using aurore::world::CharacterController;
using aurore::world::Terrain;
using aurore::world::Transform;
using Catch::Matchers::WithinAbs;

namespace {

// A vertical sphere cast probes the surface. Jolt's cast stops within a tolerance that grows with
// the cast's length, so a second short cast refines the first; the sphere touches a slope beside
// the cast line, so the touch point (centre minus radius along the normal) is what is compared.
constexpr float kProbeRadius = 0.05F;
constexpr float kProbeTop = 200.0F;
constexpr float kRefineStart = 0.5F;
// Jolt's 16-bit quantization of the height range and the short cast's own tolerance.
constexpr float kSurfaceTolerance = 2e-3F;
// Collide-and-slide keeps a small padding off surfaces (test_character_system.cpp).
constexpr float kContactTolerance = 0.05F;

// Where a sphere falling at (x, z) first touches a surface, or none.
std::optional<Vec3> touch_below(const PhysicsBackend& backend, float x, float z) {
    const auto cast_down = [&](float top, float distance) -> std::optional<Vec3> {
        const auto hit = backend.cast_sphere(SphereCast{.origin = {x, top, z},
                                                        .direction = {0.0F, -1.0F, 0.0F},
                                                        .max_distance = distance,
                                                        .radius = kProbeRadius});
        if (!hit) {
            return std::nullopt;
        }
        return Vec3{x, top - hit->distance, z} - (hit->normal * kProbeRadius);
    };
    const auto rough = cast_down(kProbeTop, 2.0F * kProbeTop);
    if (!rough) {
        return std::nullopt;
    }
    const float centre = rough->y + kProbeRadius + kRefineStart;
    return cast_down(centre, 2.0F * kRefineStart).or_else([&] { return rough; });
}

// The documented height-field surface at a world point: sample (x, z) at origin + (x * spacing,
// h / 65535 * scale, z * spacing), each square split along its (x, z)-(x + 1, z + 1) diagonal.
float expected_surface(const HeightFieldDesc& desc, float world_x, float world_z) {
    const float gx = (world_x - desc.origin.x) / desc.spacing;
    const float gz = (world_z - desc.origin.z) / desc.spacing;
    const auto last = static_cast<float>(desc.sample_count - 2);
    const float x0 = std::clamp(std::floor(gx), 0.0F, last);
    const float z0 = std::clamp(std::floor(gz), 0.0F, last);
    const float fx = gx - x0;
    const float fz = gz - z0;
    const auto at = [&](float x, float z) {
        const auto index =
            (static_cast<std::size_t>(z) * desc.sample_count) + static_cast<std::size_t>(x);
        return desc.origin.y +
               (static_cast<float>(desc.heights[index]) / 65535.0F * desc.height_scale);
    };
    const float h00 = at(x0, z0);
    const float h10 = at(x0 + 1.0F, z0);
    const float h01 = at(x0, z0 + 1.0F);
    const float h11 = at(x0 + 1.0F, z0 + 1.0F);
    if (fz >= fx) {
        return h00 + (fx * (h11 - h01)) + (fz * (h01 - h00));
    }
    return h00 + (fx * (h10 - h00)) + (fz * (h11 - h10));
}

// Checks that `touch` lies on the documented surface.
void check_on_surface(const HeightFieldDesc& desc, const std::optional<Vec3>& touch) {
    REQUIRE(touch);
    CHECK_THAT(touch->y, WithinAbs(expected_surface(desc, touch->x, touch->z), kSurfaceTolerance));
}

// The height field a terrain centred on `translation` documents.
HeightFieldDesc terrain_desc(const Terrain& terrain, Vec3 translation) {
    return HeightFieldDesc{.origin = aurore::world::terrain_origin(terrain, translation),
                           .sample_count = terrain.sample_count,
                           .spacing = terrain.spacing,
                           .height_scale = terrain.height_scale,
                           .heights = terrain.heights};
}

// A 65-sample generated terrain, 64 m wide, gentle enough to walk everywhere.
Terrain gentle_terrain() {
    Terrain settings{};
    settings.sample_count = 65;
    settings.spacing = 1.0F;
    settings.height_scale = 4.0F;
    settings.generator.seed = 7;
    settings.generator.octaves = 3;
    settings.generator.wavelength_meters = 32.0F;
    return aurore::procedural::make_generated_terrain(settings);
}

Entity add_terrain(Registry& registry, Vec3 translation, Terrain terrain) {
    const Entity entity = registry.create();
    registry.emplace<Transform>(entity, Transform{.position = translation});
    registry.emplace<Name>(entity, Name{.value = "Terrain"});
    registry.emplace<Terrain>(entity, std::move(terrain));
    return entity;
}

} // namespace

TEST_CASE("A height field body follows its documented sample layout and diagonal",
          "[physics][terrain]") {
    auto backend = PhysicsBackend::create();
    // One raised corner tells the two diagonals apart: on (0, 0)-(1, 1) the point (0.75, 0.25) of
    // the first square lies a quarter of the way up; on the other diagonal it would stay at 0.
    const std::vector<std::uint16_t> heights{0, 0, 0, 0, 65535, 32768, 0, 16384, 49152};
    const HeightFieldDesc desc{.origin = {10.0F, -2.0F, 20.0F},
                               .sample_count = 3,
                               .spacing = 2.0F,
                               .height_scale = 8.0F,
                               .heights = heights};
    const BodyHandle body = backend->create_height_field(desc);

    const auto transform = backend->get_transform(body);
    CHECK(transform.position == desc.origin);
    CHECK(transform.rotation == glm::quat{1.0F, 0.0F, 0.0F, 0.0F});

    // The raised sample (1, 1) at 8 m is the peak; the documented diagonal puts (0.75, 0.25) of the
    // first square a quarter of the way up.
    const auto peak = touch_below(*backend, 12.0F, 22.0F);
    REQUIRE(peak);
    CHECK_THAT(peak->y, WithinAbs(-2.0F + 8.0F, kSurfaceTolerance));
    CHECK_THAT(expected_surface(desc, 11.5F, 20.5F), WithinAbs(-2.0F + 2.0F, 1e-5));
    // Points on both triangles of each square, on the diagonals and on the samples.
    for (int i = 0; i <= 10; ++i) {
        const float x = 10.1F + (0.37F * static_cast<float>(i));
        for (int j = 0; j <= 9; ++j) {
            const float z = 20.1F + (0.41F * static_cast<float>(j));
            check_on_surface(desc, touch_below(*backend, x, z));
            check_on_surface(desc, touch_below(*backend, x, x + 10.0F));
        }
    }
    // Nothing outside its extent: the padding Jolt adds to an odd sample count does not collide.
    CHECK_FALSE(touch_below(*backend, 14.5F, 21.0F));
    CHECK_FALSE(touch_below(*backend, 11.0F, 24.5F));
    CHECK_FALSE(touch_below(*backend, 9.5F, 21.0F));

    // Moving the origin moves the surface; destroying the body removes it.
    backend->set_driven_transform(body, {{10.0F, 1.0F, 20.0F}, glm::quat{1.0F, 0.0F, 0.0F, 0.0F}});
    const auto moved = touch_below(*backend, 12.0F, 22.0F);
    REQUIRE(moved);
    CHECK_THAT(moved->y, WithinAbs(1.0F + 8.0F, kSurfaceTolerance));
    backend->destroy_body(body);
    CHECK_FALSE(touch_below(*backend, 12.0F, 22.0F));
}

TEST_CASE("Height field descriptors are checked before creation and rebuild",
          "[physics][terrain]") {
    auto backend = PhysicsBackend::create();
    const std::vector<std::uint16_t> heights(9, 1000);
    const HeightFieldDesc valid{.origin = {0.0F, 0.0F, 0.0F},
                                .sample_count = 3,
                                .spacing = 1.0F,
                                .height_scale = 10.0F,
                                .heights = heights};
    const std::vector<std::uint16_t> four(4, 0);
    const float nan = std::numeric_limits<float>::quiet_NaN();

    auto too_small = valid;
    too_small.sample_count = 2;
    too_small.heights = four;
    auto wrong_size = valid;
    wrong_size.heights = four;
    auto bad_origin = valid;
    bad_origin.origin.y = nan;
    auto bad_spacing = valid;
    bad_spacing.spacing = 0.0F;
    auto bad_scale = valid;
    bad_scale.height_scale = -1.0F;
    auto bad_friction = valid;
    bad_friction.friction = nan;
    auto bad_restitution = valid;
    bad_restitution.restitution = 2.0F;
    auto too_large = valid;
    too_large.sample_count = aurore::physics::kMaxHeightFieldSampleCount + 1;
    for (const auto& invalid : {too_small, wrong_size, bad_origin, bad_spacing, bad_scale,
                                bad_friction, bad_restitution, too_large}) {
        CHECK_THROWS_AS(backend->create_height_field(invalid), std::invalid_argument);
    }
    CHECK_FALSE(touch_below(*backend, 1.0F, 1.0F));

    const BodyHandle field = backend->create_height_field(valid);
    const float before = touch_below(*backend, 1.0F, 1.0F)->y;
    CHECK_THAT(before, WithinAbs(1000.0F / 65535.0F * 10.0F, kSurfaceTolerance));
    // A rejected rebuild changes nothing; a box body is not a height field.
    CHECK_THROWS_AS(backend->rebuild_height_field(field, bad_spacing), std::invalid_argument);
    CHECK_THAT(touch_below(*backend, 1.0F, 1.0F)->y, WithinAbs(before, 1e-6));
    const BodyHandle box =
        backend->create_body(aurore::physics::BodyDesc{.position = {50.0F, 0.0F, 0.0F}});
    CHECK_THROWS_AS(backend->rebuild_height_field(box, valid), std::invalid_argument);
    CHECK_THROWS_AS(backend->rebuild_height_field(BodyHandle{}, valid), std::invalid_argument);

    // A rebuild replaces the samples, size, spacing and origin under the same handle.
    const std::vector<std::uint16_t> raised(25, 65535);
    const HeightFieldDesc larger{.origin = {-1.0F, 2.0F, -1.0F},
                                 .sample_count = 5,
                                 .spacing = 1.5F,
                                 .height_scale = 3.0F,
                                 .heights = raised};
    backend->rebuild_height_field(field, larger);
    CHECK(backend->get_transform(field).position == larger.origin);
    CHECK_THAT(touch_below(*backend, 1.0F, 1.0F)->y, WithinAbs(5.0F, kSurfaceTolerance));
    CHECK_THAT(touch_below(*backend, 4.5F, 4.5F)->y, WithinAbs(5.0F, kSurfaceTolerance));
}

TEST_CASE("The largest terrain size makes a height field", "[physics][terrain]") {
    auto backend = PhysicsBackend::create();
    constexpr std::uint32_t kSide = aurore::physics::kMaxHeightFieldSampleCount;
    std::vector<std::uint16_t> heights(static_cast<std::size_t>(kSide) * kSide);
    for (std::uint32_t z = 0; z < kSide; ++z) {
        for (std::uint32_t x = 0; x < kSide; ++x) {
            heights[(static_cast<std::size_t>(z) * kSide) + x] =
                static_cast<std::uint16_t>((x * 13U + z * 7U) % 65536U);
        }
    }
    const HeightFieldDesc desc{.origin = {-1024.0F, 0.0F, -1024.0F},
                               .sample_count = kSide,
                               .spacing = 1.0F,
                               .height_scale = 100.0F,
                               .heights = heights};
    backend->create_height_field(desc);
    for (const float x : {-1023.5F, 0.25F, 1023.75F}) {
        check_on_surface(desc, touch_below(*backend, x, 511.4F));
    }
}

TEST_CASE("PhysicsSync builds the one colliding terrain and follows its edits",
          "[physics][physics_sync][terrain]") {
    Registry registry;
    auto backend = PhysicsBackend::create();
    PhysicsSync sync(registry, *backend);
    const Vec3 translation{5.0F, -3.0F, 7.0F};
    const Entity ground = add_terrain(registry, translation, gentle_terrain());
    CHECK(aurore::world::colliding_terrain(registry) == ground);
    sync.reconcile();
    REQUIRE(sync.terrain_body());

    // Points across the whole terrain, as fractions of its side around its centre.
    const auto check_surface = [&](Vec3 at_translation) {
        const auto& terrain = registry.get<Terrain>(ground);
        const auto desc = terrain_desc(terrain, at_translation);
        const float extent = aurore::world::terrain_extent(terrain);
        for (const float u : {-0.49F, -0.16F, 0.0F, 0.057F, 0.484F}) {
            for (const float v : {-0.483F, -0.006F, 0.197F, 0.49F}) {
                check_on_surface(desc, touch_below(*backend, at_translation.x + (u * extent),
                                                   at_translation.z + (v * extent)));
            }
        }
    };
    // The surface matches the sampled heights at the entity's translation (centred).
    check_surface(translation);

    SECTION("a moved translation moves the same body") {
        const auto body = *sync.terrain_body();
        const Vec3 moved{-4.0F, 2.0F, 1.0F};
        registry.get<Transform>(ground).position = moved;
        sync.reconcile();
        REQUIRE(sync.terrain_body());
        CHECK(sync.terrain_body()->value == body.value);
        check_surface(moved);
    }
    SECTION("edited heights collide after rebuild_terrain, not before") {
        const float x = translation.x + 0.3F;
        const float z = translation.z - 0.6F;
        const float before = touch_below(*backend, x, z)->y;
        auto& terrain = registry.get<Terrain>(ground);
        for (auto& height : terrain.heights) {
            height = static_cast<std::uint16_t>(height / 2U);
        }
        sync.reconcile();
        CHECK_THAT(touch_below(*backend, x, z)->y, WithinAbs(before, 1e-6));
        sync.rebuild_terrain();
        check_surface(translation);
        CHECK(touch_below(*backend, x, z)->y < before - 0.1F);
    }
    SECTION("changed settings rebuild it") {
        auto& terrain = registry.get<Terrain>(ground);
        terrain.height_scale = 12.0F;
        terrain.spacing = 0.5F;
        sync.reconcile();
        check_surface(translation);
        CHECK_FALSE(touch_below(*backend, translation.x + 20.0F, translation.z));
    }
    SECTION("a terrain that stops being eligible stops colliding") {
        SECTION("its component is removed") {
            registry.remove<Terrain>(ground);
        }
        SECTION("its data no longer matches its size") {
            registry.get<Terrain>(ground).heights.pop_back();
        }
        SECTION("its translation is not finite") {
            registry.get<Transform>(ground).position.x = std::numeric_limits<float>::infinity();
        }
        SECTION("it gains a parent") {
            const Entity parent = registry.create();
            registry.emplace<Transform>(parent, Transform{});
            registry.emplace<aurore::world::Parent>(ground,
                                                    aurore::world::Parent{.parent = parent});
        }
        SECTION("its entity is destroyed") {
            registry.destroy(ground);
        }
        CHECK_FALSE(aurore::world::colliding_terrain(registry));
        sync.reconcile();
        CHECK_FALSE(sync.terrain_body());
        CHECK_FALSE(touch_below(*backend, translation.x, translation.z));
    }
    SECTION("a second terrain never collides, even when the first cannot") {
        const Vec3 far{500.0F, 0.0F, 0.0F};
        const Entity second = add_terrain(registry, far, gentle_terrain());
        sync.reconcile();
        CHECK(aurore::world::colliding_terrain(registry) == ground);
        CHECK_FALSE(touch_below(*backend, far.x, far.z));
        registry.get<Terrain>(ground).heights.clear();
        sync.reconcile();
        CHECK_FALSE(sync.terrain_body());
        CHECK_FALSE(touch_below(*backend, far.x, far.z));
        registry.destroy(ground);
        sync.reconcile();
        CHECK(aurore::world::colliding_terrain(registry) == second);
        CHECK(sync.terrain_body());
        CHECK(touch_below(*backend, far.x, far.z));
    }
    SECTION("reset removes it and a later reconcile brings it back") {
        sync.reset();
        CHECK_FALSE(sync.terrain_body());
        CHECK_FALSE(touch_below(*backend, translation.x, translation.z));
        sync.reconcile();
        check_surface(translation);
    }
}

TEST_CASE("A character stands, walks and jumps on a generated terrain and the camera cast sees it",
          "[character][terrain]") {
    Registry registry;
    auto backend = PhysicsBackend::create();
    auto sync = std::make_unique<PhysicsSync>(registry, *backend);
    auto characters = std::make_unique<CharacterSystem>(registry, *backend);
    const Vec3 translation{0.0F, -5.0F, 0.0F};
    const Entity ground = add_terrain(registry, translation, gentle_terrain());
    const Terrain authored = registry.get<Terrain>(ground);

    // Spawned above the surface: it falls onto the terrain and stays there.
    const Entity player = registry.create();
    registry.emplace<Transform>(player, Transform{.position = {2.0F, 10.0F, -3.0F}});
    registry.emplace<CharacterController>(player, CharacterController{.jump_height = 1.2F});
    sync->reconcile();
    characters->spawn();
    const auto tick = [&](const ActionState& actions) {
        characters->before_tick(actions);
        sync->tick();
        characters->after_tick();
    };
    const auto feet = [&] { return registry.get<Transform>(player).position; };
    const auto ground_at = [&](Vec3 at) {
        return expected_surface(terrain_desc(registry.get<Terrain>(ground), translation), at.x,
                                at.z);
    };
    for (int i = 0; i < 180; ++i) {
        tick({});
    }
    CHECK_THAT(feet().y, WithinAbs(ground_at(feet()), kContactTolerance));

    // Walking forward for four seconds across the relief: always on the surface, never under it.
    ActionState forward;
    forward.move = Axis2{.x = 0.0F, .y = 1.0F};
    const Vec3 start = feet();
    float lowest_clearance = std::numeric_limits<float>::max();
    float highest_ground = -std::numeric_limits<float>::max();
    float lowest_ground = std::numeric_limits<float>::max();
    for (int i = 0; i < 240; ++i) {
        tick(forward);
        const Vec3 at = feet();
        lowest_clearance = std::min(lowest_clearance, at.y - ground_at(at));
        highest_ground = std::max(highest_ground, ground_at(at));
        lowest_ground = std::min(lowest_ground, ground_at(at));
    }
    CHECK(start.z - feet().z > 15.0F);
    CHECK(lowest_clearance > -kContactTolerance);
    CHECK(highest_ground - lowest_ground > 0.2F); // it really crossed relief
    CHECK_THAT(feet().y, WithinAbs(ground_at(feet()), kContactTolerance));

    // A jump rises and lands back on the surface.
    const Vec3 before_jump = feet();
    ActionState jump;
    jump.jump = {.held = true, .pressed = true, .released = false};
    tick(jump);
    float peak = feet().y;
    for (int i = 0; i < 120; ++i) {
        tick({});
        peak = std::max(peak, feet().y);
    }
    CHECK(peak - before_jump.y > 1.0F);
    CHECK_THAT(feet().y, WithinAbs(ground_at(feet()), kContactTolerance));

    // The follow camera's sphere cast (ADR-0029 section 3) sees the terrain: a cast from above
    // and behind the character toward the ground stops on the surface.
    const Vec3 eye{feet().x + 6.0F, feet().y + 8.0F, feet().z + 6.0F};
    const auto hit = backend->cast_sphere(SphereCast{
        .origin = eye, .direction = feet() - eye, .max_distance = 100.0F, .radius = 0.2F});
    REQUIRE(hit);
    const Vec3 direction = glm::normalize(feet() - eye);
    const Vec3 touch = eye + (direction * hit->distance) - (hit->normal * 0.2F);
    CHECK_THAT(touch.y, WithinAbs(ground_at(touch), 0.02));
    CHECK(hit->normal.y > 0.5F);

    // Simulation never writes the terrain (Play/Stop's exact restore keeps it).
    CHECK(registry.get<Terrain>(ground) == authored);
    characters.reset();
    sync.reset();
}
