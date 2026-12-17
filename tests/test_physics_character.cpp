// Behavioural tests of the character surface on the physics boundary (ADR-0028 sections 1, 2,
// 5 and 8), against the real Jolt backend, one fixed tick at a time.
#include <aurore/physics/physics_backend.hpp>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <vector>

#include "physics_frames.hpp"

using namespace aurore::physics;
using aurore::core::Vec3;
using Catch::Matchers::WithinAbs;

namespace {

constexpr float tick = 1.0F / 60.0F;
constexpr float gravity = kGravityMetersPerSecondSquared;
constexpr float nan_value = std::numeric_limits<float>::quiet_NaN();
constexpr float infinity = std::numeric_limits<float>::infinity();
// Collide-and-slide keeps a small padding off surfaces; positions agree to a few centimeters.
constexpr float contact_tolerance = 0.05F;

BodyDesc static_box(Vec3 center, Vec3 half_extents) {
    BodyDesc desc;
    desc.motion_type = MotionType::Static;
    desc.position = center;
    desc.shape = BoxShape{.half_extents = half_extents};
    return desc;
}

// A 40 m square floor whose top is y = 0.
BodyDesc floor_desc() {
    return static_box({0.0F, -0.5F, 0.0F}, {20.0F, 0.5F, 20.0F});
}

// A ramp rising along +X at `degrees`, whose top surface meets the floor at x = 1 and rises for
// about 9 m; its low end is buried under the floor.
BodyDesc ramp_desc(float degrees) {
    const float angle = degrees * std::numbers::pi_v<float> / 180.0F;
    const Vec3 along{std::cos(angle), std::sin(angle), 0.0F};
    const Vec3 normal{-std::sin(angle), std::cos(angle), 0.0F};
    auto desc =
        static_box(Vec3{1.0F, 0.0F, 0.0F} - 0.5F * normal + 4.0F * along, {5.0F, 0.5F, 2.0F});
    desc.rotation = glm::angleAxis(angle, glm::vec3{0.0F, 0.0F, 1.0F});
    return desc;
}

CharacterDesc character_at(Vec3 feet) {
    CharacterDesc desc;
    desc.position = feet;
    return desc;
}

// The minimal movement rule of ADR-0028 section 5, for driving the backend directly: horizontal
// velocity as given; vertical velocity zero on the ground (plus this tick's gravity, which keeps
// the contact) or the last tick's vertical motion plus gravity in the air; `jump_speed` replaces
// it on the tick it is given.
void drive(PhysicsBackend& backend, CharacterHandle character, Vec3 horizontal,
           float jump_speed = 0.0F) {
    const auto state = backend.get_character_state(character);
    float vertical = state.ground == GroundState::OnGround ? 0.0F : state.velocity.y;
    vertical -= gravity * tick;
    if (jump_speed > 0.0F) {
        vertical = jump_speed;
    }
    backend.set_character_velocity(character, {horizontal.x, vertical, horizontal.z});
    backend.step_one_tick();
}

void drive_for(PhysicsBackend& backend, CharacterHandle character, Vec3 horizontal, int ticks) {
    for (int i = 0; i < ticks; ++i) {
        drive(backend, character, horizontal);
    }
}

// Lets a character settle on what is under it.
void settle(PhysicsBackend& backend, CharacterHandle character) {
    drive_for(backend, character, {0.0F, 0.0F, 0.0F}, 10);
}

} // namespace

TEST_CASE("Character descriptors and handles are validated", "[physics][character]") {
    auto backend = PhysicsBackend::create();
    const auto rejects = [&](auto change) {
        auto desc = character_at({0.0F, 0.0F, 0.0F});
        change(desc);
        CHECK_THROWS_AS(backend->create_character(desc), std::invalid_argument);
    };
    rejects([](CharacterDesc& d) { d.position.x = nan_value; });
    rejects([](CharacterDesc& d) { d.radius = 0.0F; });
    rejects([](CharacterDesc& d) { d.radius = infinity; });
    rejects([](CharacterDesc& d) { d.radius = -0.3F; });
    rejects([](CharacterDesc& d) { d.radius = nan_value; });
    rejects([](CharacterDesc& d) { d.height = infinity; });
    rejects([](CharacterDesc& d) { d.height = 0.5F; }); // less than twice the 0.3 m radius
    rejects([](CharacterDesc& d) { d.height = nan_value; });
    rejects([](CharacterDesc& d) { d.max_slope_degrees = 0.0F; });
    rejects([](CharacterDesc& d) { d.max_slope_degrees = 90.0F; });
    rejects([](CharacterDesc& d) { d.max_slope_degrees = nan_value; });
    rejects([](CharacterDesc& d) { d.step_height = -0.1F; });
    rejects([](CharacterDesc& d) { d.step_height = infinity; });
    rejects([](CharacterDesc& d) { d.step_height = nan_value; });
    rejects([](CharacterDesc& d) { d.push_strength = -1.0F; });
    rejects([](CharacterDesc& d) { d.push_strength = nan_value; });

    const auto character = backend->create_character(character_at({0.0F, 1.0F, 0.0F}));
    CHECK(character.value != 0);
    CHECK_THROWS_AS(backend->set_character_velocity(character, {nan_value, 0.0F, 0.0F}),
                    std::invalid_argument);
    CHECK_THROWS_AS(backend->set_character_position(character, {0.0F, infinity, 0.0F}),
                    std::invalid_argument);
    // A rejected call changes nothing: still at rest where it was created.
    backend->step_one_tick();
    CHECK(backend->get_character_state(character).position == Vec3{0.0F, 1.0F, 0.0F});

    auto other = PhysicsBackend::create();
    const auto foreign = other->create_character(character_at({0.0F, 0.0F, 0.0F}));
    CHECK_THROWS_AS(backend->get_character_state(foreign), std::invalid_argument);
    CHECK_THROWS_AS(backend->get_character_state(CharacterHandle{}), std::invalid_argument);

    backend->destroy_character(character);
    CHECK_THROWS_AS(backend->get_character_state(character), std::invalid_argument);
    CHECK_THROWS_AS(backend->destroy_character(character), std::invalid_argument);
    CHECK_THROWS_AS(backend->set_character_velocity(character, {}), std::invalid_argument);

    SECTION("a height of exactly twice the radius is a sphere") {
        auto desc = character_at({0.0F, 0.0F, 0.0F});
        desc.height = 2.0F * desc.radius;
        CHECK(backend->create_character(desc).value != 0);
    }
}

TEST_CASE("A character stands on the floor, walks, stops and teleports", "[physics][character]") {
    auto backend = PhysicsBackend::create();
    backend->create_body(floor_desc());
    const auto character = backend->create_character(character_at({0.0F, 0.0F, 0.0F}));
    CHECK(backend->get_character_state(character).ground == GroundState::InAir); // no tick yet
    settle(*backend, character);

    auto state = backend->get_character_state(character);
    CHECK(state.ground == GroundState::OnGround);
    CHECK_THAT(state.position.y, WithinAbs(0.0F, contact_tolerance));
    CHECK_THAT(state.ground_normal.y, WithinAbs(1.0F, 0.001F));

    // One second at 5 m/s along +X covers 5 m on the ground; the reported velocity is the motion.
    drive_for(*backend, character, {5.0F, 0.0F, 0.0F}, 60);
    state = backend->get_character_state(character);
    CHECK_THAT(state.position.x, WithinAbs(5.0F, 0.01F));
    CHECK_THAT(state.position.z, WithinAbs(0.0F, 0.001F));
    CHECK_THAT(state.velocity.x, WithinAbs(5.0F, 0.01F));
    CHECK(state.ground == GroundState::OnGround);

    // Releasing stops it at once: no slide.
    const float stopped_at = state.position.x;
    drive_for(*backend, character, {0.0F, 0.0F, 0.0F}, 30);
    state = backend->get_character_state(character);
    CHECK_THAT(state.position.x, WithinAbs(stopped_at, 0.001F));
    CHECK_THAT(state.velocity.x, WithinAbs(0.0F, 0.001F));

    // A teleport reports the new place at once: in the air, then back on the floor.
    backend->set_character_position(character, {-3.0F, 2.0F, 1.0F});
    state = backend->get_character_state(character);
    CHECK(state.position == Vec3{-3.0F, 2.0F, 1.0F});
    CHECK(state.velocity == Vec3{0.0F, 0.0F, 0.0F});
    CHECK(state.ground == GroundState::InAir);
    CHECK(state.ground_normal == Vec3{0.0F, 0.0F, 0.0F});
    backend->set_character_position(character, {1.0F, 0.0F, 0.0F});
    state = backend->get_character_state(character);
    CHECK(state.ground == GroundState::OnGround);
    CHECK_THAT(state.ground_normal.y, WithinAbs(1.0F, 0.001F));
}

TEST_CASE("A character falls under gravity and lands", "[physics][character]") {
    auto backend = PhysicsBackend::create();
    backend->create_body(floor_desc());
    const auto character = backend->create_character(character_at({0.0F, 3.0F, 0.0F}));

    constexpr int fall_ticks = 30;
    drive_for(*backend, character, {0.0F, 0.0F, 0.0F}, fall_ticks);
    auto state = backend->get_character_state(character);
    CHECK(state.ground == GroundState::InAir);
    // Velocity grows by g*dt each tick before the tick moves: n(n+1)/2 * g * dt^2.
    const float expected_drop =
        gravity * tick * tick * static_cast<float>(fall_ticks * (fall_ticks + 1)) / 2.0F;
    CHECK_THAT(state.position.y, WithinAbs(3.0F - expected_drop, 0.001F));
    CHECK_THAT(state.velocity.y, WithinAbs(-gravity * tick * fall_ticks, 0.001F));

    drive_for(*backend, character, {0.0F, 0.0F, 0.0F}, 90);
    state = backend->get_character_state(character);
    CHECK(state.ground == GroundState::OnGround);
    CHECK_THAT(state.position.y, WithinAbs(0.0F, contact_tolerance));
    CHECK_THAT(state.velocity.y, WithinAbs(0.0F, 0.05F));
}

TEST_CASE("A jump from the ground reaches its height and lands", "[physics][character]") {
    auto backend = PhysicsBackend::create();
    backend->create_body(floor_desc());
    const auto character = backend->create_character(character_at({0.0F, 0.0F, 0.0F}));
    settle(*backend, character);
    const float start_y = backend->get_character_state(character).position.y;

    constexpr float jump_height = 1.0F;
    drive(*backend, character, {0.0F, 0.0F, 0.0F}, std::sqrt(2.0F * gravity * jump_height));
    CHECK(backend->get_character_state(character).ground == GroundState::InAir);
    float peak = start_y;
    for (int i = 0; i < 120; ++i) {
        drive(*backend, character, {0.0F, 0.0F, 0.0F});
        peak = std::max(peak, backend->get_character_state(character).position.y);
    }
    // The discrete arc loses about v*dt/2 of the continuous height.
    CHECK_THAT(peak - start_y, WithinAbs(jump_height, 0.06F));
    const auto state = backend->get_character_state(character);
    CHECK(state.ground == GroundState::OnGround);
    CHECK_THAT(state.position.y, WithinAbs(start_y, contact_tolerance));
}

TEST_CASE("Walls stop a character, which slides along them", "[physics][character]") {
    auto backend = PhysicsBackend::create();
    backend->create_body(floor_desc());
    // A wall whose face is the plane x = 1.5.
    backend->create_body(static_box({2.0F, 1.5F, 0.0F}, {0.5F, 1.5F, 10.0F}));
    const auto character = backend->create_character(character_at({0.0F, 0.0F, 0.0F}));
    settle(*backend, character);
    const float radius = CharacterDesc{}.radius;
    const float stop_x = 1.5F - radius;

    SECTION("head-on: stopped at the face") {
        drive_for(*backend, character, {5.0F, 0.0F, 0.0F}, 60);
        const auto state = backend->get_character_state(character);
        CHECK(state.position.x <= stop_x + 0.001F);
        CHECK(state.position.x >= stop_x - contact_tolerance);
        CHECK_THAT(state.velocity.x, WithinAbs(0.0F, 0.01F));
        CHECK(state.ground == GroundState::OnGround);
    }
    SECTION("at an angle: slides along the wall at the parallel speed") {
        drive_for(*backend, character, {5.0F, 0.0F, 5.0F}, 60);
        const float z_before = backend->get_character_state(character).position.z;
        drive_for(*backend, character, {5.0F, 0.0F, 5.0F}, 30);
        const auto state = backend->get_character_state(character);
        CHECK(state.position.x <= stop_x + 0.001F);
        CHECK_THAT(state.position.z - z_before, WithinAbs(2.5F, 0.05F));
    }
    SECTION("into a corner: stopped on both axes") {
        // A second wall whose face is the plane z = 1.5.
        backend->create_body(static_box({0.0F, 1.5F, 2.0F}, {10.0F, 1.5F, 0.5F}));
        drive_for(*backend, character, {5.0F, 0.0F, 5.0F}, 90);
        const auto state = backend->get_character_state(character);
        CHECK(state.position.x <= stop_x + 0.001F);
        CHECK(state.position.z <= stop_x + 0.001F);
        CHECK(glm::length(state.velocity) < 0.05F);
    }
    SECTION("at 20 m/s into a 10 cm wall: no tunnelling") {
        backend->create_body(static_box({-3.05F, 1.5F, 0.0F}, {0.05F, 1.5F, 10.0F}));
        drive_for(*backend, character, {-20.0F, 0.0F, 0.0F}, 60);
        CHECK(backend->get_character_state(character).position.x >= -3.0F + radius - 0.001F);
    }
}

TEST_CASE("Slopes up to the maximum angle are walkable, steeper ones are not",
          "[physics][character]") {
    auto backend = PhysicsBackend::create();
    backend->create_body(floor_desc());
    const auto character = backend->create_character(character_at({-1.0F, 0.0F, 0.0F}));
    settle(*backend, character);

    SECTION("30 degrees: climbs") {
        backend->create_body(ramp_desc(30.0F));
        drive_for(*backend, character, {3.0F, 0.0F, 0.0F}, 150);
        const auto state = backend->get_character_state(character);
        CHECK(state.position.y > 1.5F);
        CHECK(state.ground == GroundState::OnGround);
        CHECK_THAT(state.ground_normal.y,
                   WithinAbs(std::cos(std::numbers::pi_v<float> / 6.0F), 0.01F));
    }
    SECTION("60 degrees: held at its foot") {
        backend->create_body(ramp_desc(60.0F));
        drive_for(*backend, character, {3.0F, 0.0F, 0.0F}, 120);
        const auto state = backend->get_character_state(character);
        CHECK(state.position.y < CharacterDesc{}.step_height + contact_tolerance);
        CHECK(state.position.x < 1.5F);
    }
    SECTION("standing on 60 degrees: slides down, never gaining height") {
        backend->create_body(ramp_desc(60.0F));
        // On the ramp, 1.5 m up its surface, the capsule's bottom sphere 2 cm off the surface.
        const float angle = std::numbers::pi_v<float> / 3.0F;
        const float radius = CharacterDesc{}.radius;
        const Vec3 surface{1.0F + 1.5F * std::cos(angle), 1.5F * std::sin(angle), 0.0F};
        const Vec3 normal{-std::sin(angle), std::cos(angle), 0.0F};
        backend->set_character_position(character,
                                        surface + (radius + 0.02F) * normal - Vec3{0, radius, 0});
        drive(*backend, character, {0.0F, 0.0F, 0.0F});
        float height = backend->get_character_state(character).position.y;
        bool steep_seen = false;
        for (int i = 0; i < 120; ++i) {
            drive(*backend, character, {0.0F, 0.0F, 0.0F});
            const auto state = backend->get_character_state(character);
            steep_seen = steep_seen || state.ground == GroundState::OnSteepGround;
            CHECK(state.position.y <= height + 0.001F);
            height = state.position.y;
        }
        CHECK(steep_seen);
        CHECK(height < 0.5F);
    }
}

TEST_CASE("Steps up to the step height are climbed and stepped down without launching",
          "[physics][character]") {
    auto backend = PhysicsBackend::create();
    backend->create_body(floor_desc());
    const auto character = backend->create_character(character_at({0.0F, 0.0F, 0.0F}));
    settle(*backend, character);

    SECTION("a 0.2 m step: climbed, then walked down") {
        // Top at y = 0.2 between x = 1 and x = 3.
        backend->create_body(static_box({2.0F, 0.1F, 0.0F}, {1.0F, 0.1F, 5.0F}));
        // Climbing moves the feet up 0.2 m in one tick; that correction is not a vertical speed.
        float largest_vertical_speed = 0.0F;
        for (int i = 0; i < 60; ++i) { // to x = 2: on the step
            drive(*backend, character, {2.0F, 0.0F, 0.0F});
            largest_vertical_speed =
                std::max(largest_vertical_speed,
                         std::abs(backend->get_character_state(character).velocity.y));
        }
        auto state = backend->get_character_state(character);
        CHECK_THAT(state.position.y, WithinAbs(0.2F, contact_tolerance));
        CHECK(state.ground == GroundState::OnGround);

        int air_ticks = 0;
        float highest = state.position.y;
        for (int i = 0; i < 60; ++i) { // to x = 4, off the far edge
            drive(*backend, character, {2.0F, 0.0F, 0.0F});
            state = backend->get_character_state(character);
            air_ticks += state.ground == GroundState::InAir ? 1 : 0;
            highest = std::max(highest, state.position.y);
            largest_vertical_speed = std::max(largest_vertical_speed, std::abs(state.velocity.y));
        }
        // A few ticks of gravity at the edges, far below the 12 m/s a 0.2 m correction in one tick
        // would report.
        CHECK(largest_vertical_speed < 1.0F);
        CHECK(air_ticks == 0); // the floor is kept going down
        CHECK(highest <= 0.2F + contact_tolerance);
        CHECK_THAT(state.position.y, WithinAbs(0.0F, contact_tolerance));
    }
    SECTION("a 0.5 m step: blocked") {
        backend->create_body(static_box({2.0F, 0.25F, 0.0F}, {1.0F, 0.25F, 5.0F}));
        drive_for(*backend, character, {2.0F, 0.0F, 0.0F}, 90);
        const auto state = backend->get_character_state(character);
        CHECK(state.position.x <= 1.0F - CharacterDesc{}.radius + 0.001F);
        CHECK_THAT(state.position.y, WithinAbs(0.0F, contact_tolerance));
    }
    SECTION("a 1 m ledge: walking off it falls and lands") {
        backend->create_body(static_box({-2.0F, 0.5F, 0.0F}, {2.0F, 0.5F, 5.0F}));
        backend->set_character_position(character, {-2.0F, 1.0F, 0.0F});
        settle(*backend, character);
        bool fell = false;
        for (int i = 0; i < 150; ++i) { // past the edge at x = 0, then a second to land
            drive(*backend, character, {i < 90 ? 2.0F : 0.0F, 0.0F, 0.0F});
            fell = fell || backend->get_character_state(character).ground == GroundState::InAir;
        }
        CHECK(fell);
        const auto state = backend->get_character_state(character);
        CHECK(state.ground == GroundState::OnGround);
        CHECK_THAT(state.position.y, WithinAbs(0.0F, contact_tolerance));
    }
    SECTION("a zero step height climbs nothing") {
        auto desc = character_at({0.0F, 0.0F, 2.0F});
        desc.step_height = 0.0F;
        const auto flat = backend->create_character(desc);
        settle(*backend, flat);
        backend->create_body(static_box({2.0F, 0.1F, 2.0F}, {1.0F, 0.1F, 0.5F}));
        drive_for(*backend, flat, {2.0F, 0.0F, 0.0F}, 90);
        CHECK(backend->get_character_state(flat).position.x <= 1.0F);
    }
}

TEST_CASE("A character pushes dynamic bodies with a bounded strength; bodies do not move it",
          "[physics][character]") {
    auto backend = PhysicsBackend::create();
    backend->create_body(floor_desc());
    BodyDesc crate;
    crate.motion_type = MotionType::Dynamic;
    crate.mass = 10.0F;
    crate.position = {2.0F, 0.5F, 0.0F};
    crate.shape = BoxShape{.half_extents = Vec3{0.5F}};
    const auto box = backend->create_body(crate);

    SECTION("default strength: the crate moves away") {
        const auto character = backend->create_character(character_at({0.0F, 0.0F, 0.0F}));
        settle(*backend, character);
        drive_for(*backend, character, {2.0F, 0.0F, 0.0F}, 120);
        CHECK(backend->get_transform(box).position.x > 2.5F);
    }
    SECTION("zero strength: the crate stays and stops the character") {
        auto desc = character_at({0.0F, 0.0F, 0.0F});
        desc.push_strength = 0.0F;
        const auto character = backend->create_character(desc);
        settle(*backend, character);
        drive_for(*backend, character, {2.0F, 0.0F, 0.0F}, 120);
        CHECK_THAT(backend->get_transform(box).position.x, WithinAbs(2.0F, 0.01F));
        CHECK(backend->get_character_state(character).position.x <=
              1.5F - CharacterDesc{}.radius + 0.001F);
    }
    SECTION("a light dropped body rests on it and does not move it (no inner body, ADR-0028)") {
        const auto character = backend->create_character(character_at({-3.0F, 0.0F, 0.0F}));
        settle(*backend, character);
        BodyDesc ball;
        ball.motion_type = MotionType::Dynamic;
        ball.position = {-3.0F, 4.0F, 0.0F};
        ball.shape = SphereShape{.radius = 0.25F};
        const auto dropped = backend->create_body(ball);
        drive_for(*backend, character, {0.0F, 0.0F, 0.0F}, 120);
        // The character's own update pushes the overlapping ball out, so it rests on the capsule's
        // top (1.8 m) instead of reaching the floor; the ball never moves the character.
        CHECK_THAT(backend->get_transform(dropped).position.y,
                   WithinAbs(CharacterDesc{}.height + 0.25F, 2.0F * contact_tolerance));
        const auto state = backend->get_character_state(character);
        CHECK_THAT(state.position.x, WithinAbs(-3.0F, 0.001F));
        CHECK_THAT(state.position.y, WithinAbs(0.0F, contact_tolerance));
    }
    SECTION("a body heavier than the push strength holds sinks through it, moving it aside") {
        const auto character = backend->create_character(character_at({-3.0F, 0.0F, 0.0F}));
        settle(*backend, character);
        BodyDesc ball;
        ball.motion_type = MotionType::Dynamic;
        ball.mass = 50.0F; // 490 N of weight against the default 100 N
        ball.position = {-3.0F, 4.0F, 0.0F};
        ball.shape = SphereShape{.radius = 0.25F};
        const auto dropped = backend->create_body(ball);
        drive_for(*backend, character, {0.0F, 0.0F, 0.0F}, 180);
        CHECK_THAT(backend->get_transform(dropped).position.y, WithinAbs(0.25F, contact_tolerance));
        // The character resolves the overlap it cannot push away by stepping aside itself.
        const auto state = backend->get_character_state(character);
        CHECK(state.ground == GroundState::OnGround);
        CHECK(std::abs(state.position.x + 3.0F) < 0.6F);
    }
}

TEST_CASE("Character motion is deterministic and the same through step and step_one_tick",
          "[physics][character]") {
    // A recorded sequence: push a crate, walk back, walk with a jump and up a ramp, stop.
    const auto run = [](bool use_step) {
        auto backend = PhysicsBackend::create();
        aurore::test::BackendFrames backend_frames{*backend};
        backend->create_body(floor_desc());
        backend->create_body(ramp_desc(30.0F));
        BodyDesc crate;
        crate.motion_type = MotionType::Dynamic;
        crate.position = {-1.0F, 0.5F, 1.5F}; // on the first leg, which walks along +Z
        crate.shape = BoxShape{.half_extents = Vec3{0.5F}};
        const auto box = backend->create_body(crate);
        const auto character = backend->create_character(character_at({-1.0F, 0.0F, 0.0F}));
        std::vector<Vec3> trace;
        for (int i = 0; i < 240; ++i) {
            const auto state = backend->get_character_state(character);
            // +Z into the crate, then back, then +X with a jump and up the ramp, then stop.
            Vec3 horizontal{i >= 120 && i < 200 ? 3.0F : 0.0F, 0.0F,
                            i < 60 ? 2.0F : (i < 120 ? -2.0F : 0.0F)};
            float vertical = state.ground == GroundState::OnGround ? 0.0F : state.velocity.y;
            vertical = i == 130 ? 4.0F : vertical - gravity * tick;
            backend->set_character_velocity(character, {horizontal.x, vertical, horizontal.z});
            if (use_step) {
                backend_frames.step(tick);
            } else {
                backend->step_one_tick();
            }
            trace.push_back(backend->get_character_state(character).position);
        }
        trace.push_back(backend->get_transform(box).position);
        return trace;
    };
    const auto first = run(false);
    CHECK(first.back().z > 1.6F); // the crate was pushed: the push path is in the sequence
    CHECK(first == run(false));
    CHECK(first == run(true));
}
