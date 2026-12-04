// Behavioural tests of the sphere cast on the physics boundary (ADR-0029 section 3), against the
// real Jolt backend.
#include <aurore/physics/physics_backend.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <stdexcept>

using namespace aurore::physics;
using aurore::core::Vec3;
using Catch::Matchers::WithinAbs;

namespace {

constexpr float nan_value = std::numeric_limits<float>::quiet_NaN();
constexpr float infinity = std::numeric_limits<float>::infinity();
// The cast's collision tolerance and the box's convex radius keep distances within a millimetre.
constexpr float distance_tolerance = 0.005F;
constexpr float normal_tolerance = 0.01F;

BodyDesc box(Vec3 center, Vec3 half_extents, MotionType motion = MotionType::Static) {
    BodyDesc desc;
    desc.motion_type = motion;
    desc.position = center;
    desc.shape = BoxShape{.half_extents = half_extents};
    return desc;
}

BodyDesc ball(Vec3 center, float radius, MotionType motion = MotionType::Static) {
    BodyDesc desc;
    desc.motion_type = motion;
    desc.position = center;
    desc.shape = SphereShape{.radius = radius};
    return desc;
}

// A 1 m cube centred at x = 5: its -X face is the plane x = 4.
BodyDesc wall_at_five(MotionType motion = MotionType::Static) {
    return box({5.0F, 0.0F, 0.0F}, {1.0F, 1.0F, 1.0F}, motion);
}

SphereCast cast_along_x(float max_distance = 10.0F, float radius = 0.5F) {
    return SphereCast{.origin = {0.0F, 0.0F, 0.0F},
                      .direction = {1.0F, 0.0F, 0.0F},
                      .max_distance = max_distance,
                      .radius = radius};
}

void check_normal(const SphereCastHit& hit, Vec3 expected) {
    CHECK_THAT(hit.normal.x, WithinAbs(expected.x, normal_tolerance));
    CHECK_THAT(hit.normal.y, WithinAbs(expected.y, normal_tolerance));
    CHECK_THAT(hit.normal.z, WithinAbs(expected.z, normal_tolerance));
    CHECK_THAT(glm::length(hit.normal), WithinAbs(1.0F, 1.0e-4F));
}

} // namespace

TEST_CASE("Sphere cast reports the distance and normal of a box face", "[physics][sphere-cast]") {
    const auto backend = PhysicsBackend::create();
    static_cast<void>(backend->create_body(wall_at_five()));

    const std::optional<SphereCastHit> hit = backend->cast_sphere(cast_along_x());
    REQUIRE(hit.has_value());
    // The sphere's surface touches x = 4 when its centre is at 3.5.
    CHECK_THAT(hit->distance, WithinAbs(3.5F, distance_tolerance));
    check_normal(*hit, {-1.0F, 0.0F, 0.0F});

    SECTION("the direction need not be normalized") {
        SphereCast longer = cast_along_x();
        longer.direction = {4.0F, 0.0F, 0.0F};
        const auto same = backend->cast_sphere(longer);
        REQUIRE(same.has_value());
        CHECK_THAT(same->distance, WithinAbs(3.5F, distance_tolerance));
    }

    SECTION("a larger sphere touches sooner") {
        const auto big = backend->cast_sphere(cast_along_x(10.0F, 1.5F));
        REQUIRE(big.has_value());
        CHECK_THAT(big->distance, WithinAbs(2.5F, distance_tolerance));
    }
}

TEST_CASE("Sphere cast reports a sphere body and a tilted face", "[physics][sphere-cast]") {
    const auto backend = PhysicsBackend::create();

    SECTION("a sphere body") {
        static_cast<void>(backend->create_body(ball({0.0F, 0.0F, -6.0F}, 1.0F)));
        const auto hit = backend->cast_sphere({.origin = {0.0F, 0.0F, 0.0F},
                                               .direction = {0.0F, 0.0F, -1.0F},
                                               .max_distance = 10.0F,
                                               .radius = 0.5F});
        REQUIRE(hit.has_value());
        CHECK_THAT(hit->distance, WithinAbs(4.5F, distance_tolerance));
        check_normal(*hit, {0.0F, 0.0F, 1.0F});
    }

    SECTION("a box tilted 30 degrees about Z") {
        const float angle = 30.0F * std::numbers::pi_v<float> / 180.0F;
        BodyDesc slab = box({0.0F, 0.0F, 0.0F}, {5.0F, 0.5F, 5.0F});
        slab.rotation = glm::angleAxis(angle, glm::vec3{0.0F, 0.0F, 1.0F});
        static_cast<void>(backend->create_body(slab));
        const auto hit = backend->cast_sphere({.origin = {0.0F, 5.0F, 0.0F},
                                               .direction = {0.0F, -1.0F, 0.0F},
                                               .max_distance = 10.0F,
                                               .radius = 0.25F});
        REQUIRE(hit.has_value());
        check_normal(*hit, {-std::sin(angle), std::cos(angle), 0.0F});
        // The top face passes through (0, 0.5 / cos 30, 0) on the vertical through the origin;
        // a sphere touches it when its centre is radius / cos 30 above that point.
        const float expected = 5.0F - (0.75F / std::cos(angle));
        CHECK_THAT(hit->distance, WithinAbs(expected, distance_tolerance));
    }
}

TEST_CASE("Sphere cast misses what lies outside the sweep", "[physics][sphere-cast]") {
    const auto backend = PhysicsBackend::create();
    static_cast<void>(backend->create_body(wall_at_five()));

    // Away from the wall.
    SphereCast away = cast_along_x();
    away.direction = {-1.0F, 0.0F, 0.0F};
    CHECK_FALSE(backend->cast_sphere(away).has_value());
    // Short of it: the centre would need 3.5 m.
    CHECK_FALSE(backend->cast_sphere(cast_along_x(3.4F)).has_value());
    // Beside it: 2 m above the top face, the 0.5 m sphere passes over.
    SphereCast above = cast_along_x();
    above.origin = {0.0F, 2.6F, 0.0F};
    CHECK_FALSE(backend->cast_sphere(above).has_value());
    // An empty world.
    const auto empty = PhysicsBackend::create();
    CHECK_FALSE(empty->cast_sphere(cast_along_x()).has_value());
}

TEST_CASE("Sphere cast reports the nearest of several bodies", "[physics][sphere-cast]") {
    const auto backend = PhysicsBackend::create();
    // Created far first, so the answer does not follow creation order.
    static_cast<void>(backend->create_body(box({8.0F, 0.0F, 0.0F}, {1.0F, 1.0F, 1.0F})));
    static_cast<void>(backend->create_body(wall_at_five()));

    const auto hit = backend->cast_sphere(cast_along_x());
    REQUIRE(hit.has_value());
    CHECK_THAT(hit->distance, WithinAbs(3.5F, distance_tolerance));
}

TEST_CASE("Sphere cast reports a start overlap at distance zero", "[physics][sphere-cast]") {
    const auto backend = PhysicsBackend::create();
    static_cast<void>(backend->create_body(wall_at_five()));

    SECTION("starting inside the body and moving out of it") {
        SphereCast inside = cast_along_x();
        inside.origin = {5.0F, 0.0F, 0.0F};
        inside.direction = {-1.0F, 0.0F, 0.0F};
        const auto hit = backend->cast_sphere(inside);
        REQUIRE(hit.has_value());
        CHECK(hit->distance == 0.0F);
        CHECK_THAT(glm::length(hit->normal), WithinAbs(1.0F, 1.0e-4F));
    }

    SECTION("starting partly overlapping and moving into it") {
        SphereCast touching = cast_along_x();
        touching.origin = {3.8F, 0.0F, 0.0F};
        const auto hit = backend->cast_sphere(touching);
        REQUIRE(hit.has_value());
        CHECK(hit->distance == 0.0F);
    }

    SECTION("a zero-length cast reports only an overlap") {
        SphereCast still = cast_along_x(0.0F);
        CHECK_FALSE(backend->cast_sphere(still).has_value());
        still.origin = {3.8F, 0.0F, 0.0F};
        const auto hit = backend->cast_sphere(still);
        REQUIRE(hit.has_value());
        CHECK(hit->distance == 0.0F);
    }
}

TEST_CASE("Sphere cast sees every motion type as the bodies are after the last tick",
          "[physics][sphere-cast]") {
    const auto backend = PhysicsBackend::create();

    SECTION("a kinematic body, before and after a driven move") {
        const BodyHandle wall = backend->create_body(wall_at_five(MotionType::Kinematic));
        auto hit = backend->cast_sphere(cast_along_x());
        REQUIRE(hit.has_value());
        CHECK_THAT(hit->distance, WithinAbs(3.5F, distance_tolerance));

        backend->set_driven_transform(
            wall, {.position = {7.0F, 0.0F, 0.0F}, .rotation = glm::quat{1.0F, 0.0F, 0.0F, 0.0F}});
        backend->step_one_tick();
        hit = backend->cast_sphere(cast_along_x());
        REQUIRE(hit.has_value());
        CHECK_THAT(hit->distance, WithinAbs(5.5F, distance_tolerance));
    }

    SECTION("a dynamic body where it has fallen to") {
        static_cast<void>(backend->create_body(box({0.0F, -0.5F, 0.0F}, {5.0F, 0.5F, 5.0F})));
        const BodyHandle crate =
            backend->create_body(box({0.0F, 3.0F, 0.0F}, {0.5F, 0.5F, 0.5F}, MotionType::Dynamic));
        for (int tick = 0; tick < 180; ++tick) {
            backend->step_one_tick();
        }
        const float top = backend->get_transform(crate).position.y + 0.5F;
        const auto hit = backend->cast_sphere({.origin = {0.0F, 10.0F, 0.0F},
                                               .direction = {0.0F, -1.0F, 0.0F},
                                               .max_distance = 20.0F,
                                               .radius = 0.25F});
        REQUIRE(hit.has_value());
        CHECK_THAT(hit->distance, WithinAbs(10.0F - top - 0.25F, distance_tolerance));
        check_normal(*hit, {0.0F, 1.0F, 0.0F});
    }

    SECTION("a destroyed body is no longer seen") {
        const BodyHandle wall = backend->create_body(wall_at_five());
        backend->destroy_body(wall);
        CHECK_FALSE(backend->cast_sphere(cast_along_x()).has_value());
    }
}

TEST_CASE("Sphere cast does not see characters", "[physics][sphere-cast]") {
    const auto backend = PhysicsBackend::create();
    static_cast<void>(backend->create_body(box({0.0F, -0.5F, 0.0F}, {20.0F, 0.5F, 20.0F})));
    static_cast<void>(backend->create_body(box({8.0F, 1.0F, 0.0F}, {1.0F, 1.0F, 1.0F})));
    CharacterDesc desc;
    desc.position = {3.0F, 0.0F, 0.0F};
    const CharacterHandle character = backend->create_character(desc);
    backend->step_one_tick();
    const CharacterState before = backend->get_character_state(character);

    // The sweep passes straight through the character's capsule at x = 3 to the wall face at 7.
    const auto hit = backend->cast_sphere({.origin = {0.0F, 1.0F, 0.0F},
                                           .direction = {1.0F, 0.0F, 0.0F},
                                           .max_distance = 20.0F,
                                           .radius = 0.2F});
    REQUIRE(hit.has_value());
    CHECK_THAT(hit->distance, WithinAbs(6.8F, distance_tolerance));

    const CharacterState after = backend->get_character_state(character);
    CHECK(after.position == before.position);
    CHECK(after.velocity == before.velocity);
}

TEST_CASE("Sphere cast changes nothing: stepping with and without casts is bit-identical",
          "[physics][sphere-cast]") {
    const auto run = [](bool cast_every_tick) {
        const auto backend = PhysicsBackend::create();
        static_cast<void>(backend->create_body(box({0.0F, -0.5F, 0.0F}, {5.0F, 0.5F, 5.0F})));
        const BodyHandle crate =
            backend->create_body(box({0.0F, 2.0F, 0.0F}, {0.5F, 0.5F, 0.5F}, MotionType::Dynamic));
        static_cast<void>(
            backend->create_body(ball({0.3F, 4.0F, 0.2F}, 0.4F, MotionType::Dynamic)));
        for (int tick = 0; tick < 120; ++tick) {
            if (cast_every_tick) {
                static_cast<void>(backend->cast_sphere({.origin = {0.0F, 8.0F, 0.0F},
                                                        .direction = {0.0F, -1.0F, 0.0F},
                                                        .max_distance = 10.0F,
                                                        .radius = 0.3F}));
            }
            backend->step_one_tick();
        }
        return backend->get_transform(crate);
    };
    const BodyTransform plain = run(false);
    const BodyTransform cast = run(true);
    CHECK(plain.position == cast.position);
    CHECK(plain.rotation == cast.rotation);
}

TEST_CASE("Sphere cast rejects invalid casts without changing the world",
          "[physics][sphere-cast]") {
    const auto backend = PhysicsBackend::create();
    const BodyHandle wall = backend->create_body(wall_at_five());
    const SphereCast valid = cast_along_x();

    const auto rejects = [&](SphereCast cast) {
        CHECK_THROWS_AS(static_cast<void>(backend->cast_sphere(cast)), std::invalid_argument);
    };
    SphereCast bad = valid;
    bad.origin = {nan_value, 0.0F, 0.0F};
    rejects(bad);
    bad = valid;
    bad.origin = {0.0F, infinity, 0.0F};
    rejects(bad);
    bad = valid;
    bad.direction = {0.0F, 0.0F, 0.0F};
    rejects(bad);
    bad = valid;
    bad.direction = {nan_value, 0.0F, 0.0F};
    rejects(bad);
    bad = valid;
    bad.direction = {infinity, 0.0F, 0.0F};
    rejects(bad);
    bad = valid;
    bad.max_distance = -1.0F;
    rejects(bad);
    bad = valid;
    bad.max_distance = nan_value;
    rejects(bad);
    bad = valid;
    bad.max_distance = infinity;
    rejects(bad);
    bad = valid;
    bad.radius = 0.0F;
    rejects(bad);
    bad = valid;
    bad.radius = -0.1F;
    rejects(bad);
    bad = valid;
    bad.radius = nan_value;
    rejects(bad);

    CHECK(backend->get_transform(wall).position == Vec3{5.0F, 0.0F, 0.0F});
    const auto hit = backend->cast_sphere(valid);
    REQUIRE(hit.has_value());
    CHECK_THAT(hit->distance, WithinAbs(3.5F, distance_tolerance));
}
