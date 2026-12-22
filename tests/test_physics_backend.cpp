#include <aurore/core/jobs/job_system.hpp>
#include <aurore/physics/physics_backend.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <latch>
#include <limits>
#include <stdexcept>
#include <vector>

#include "physics_frames.hpp"

using namespace aurore::physics;
using aurore::core::Vec3;
using Catch::Matchers::WithinAbs;

namespace {
constexpr float tick = 1.0F / 60.0F;
constexpr float nan_value = std::numeric_limits<float>::quiet_NaN();
constexpr float infinity = std::numeric_limits<float>::infinity();
// Simple isolated contacts allow 5 cm of solver slop, not exact contact bits.
constexpr float resting_tolerance = 0.05F;
// Equal completed ticks in a stationary scene should agree much more closely.
constexpr float pose_tolerance = 0.0001F;

BodyDesc box_desc(Vec3 position, MotionType motion = MotionType::Dynamic) {
    BodyDesc desc;
    desc.motion_type = motion;
    desc.position = position;
    desc.shape = BoxShape{.half_extents = Vec3{0.5F}};
    return desc;
}

BodyDesc floor_desc(MotionType motion = MotionType::Static) {
    auto desc = box_desc({0.0F, -0.5F, 0.0F}, motion);
    desc.shape = BoxShape{.half_extents = Vec3{5.0F, 0.5F, 5.0F}};
    return desc;
}

// Runs `count` quarter-second frames of fixed ticks (15 ticks each).
void advance_quarters(PhysicsBackend& backend, int count = 12) {
    aurore::test::BackendFrames frames{backend};
    for (int i = 0; i < count; ++i) {
        frames.step(0.25F);
    }
}

void check_pose(const BodyTransform& actual, const BodyTransform& expected) {
    CHECK(glm::length(actual.position - expected.position) <= pose_tolerance);
    // q and -q encode the same rotation.
    CHECK(std::min(glm::length(actual.rotation - expected.rotation),
                   glm::length(actual.rotation + expected.rotation)) <= pose_tolerance);
}
} // namespace

TEST_CASE("Jolt produces identical transforms with one and four engine workers",
          "[physics][jobs]") {
    const auto simulate = [](std::uint32_t workers) {
        aurore::core::jobs::Pool pool({.workers = workers});
        auto backend = PhysicsBackend::create(pool);
        backend->create_body(floor_desc());
        std::vector<BodyHandle> bodies;
        bodies.reserve(64);
        for (int layer = 0; layer < 4; ++layer) {
            const float y = 2.0F + static_cast<float>(layer) * 1.1F;
            for (float z : {-1.5F, -0.5F, 0.5F, 1.5F}) {
                for (float x : {-1.5F, -0.5F, 0.5F, 1.5F}) {
                    bodies.push_back(backend->create_body(box_desc({x, y, z})));
                }
            }
        }
        // Include free fall, impact and stacked contacts. Sample all components
        // individually, so padding cannot influence the comparison.
        std::vector<std::uint32_t> bits;
        bits.reserve(bodies.size() * 120 * 7);
        for (int i = 0; i < 120; ++i) {
            backend->step_one_tick();
            for (auto body : bodies) {
                const auto [p, q] = backend->get_transform(body);
                for (float value : {p.x, p.y, p.z, q.w, q.x, q.y, q.z}) {
                    bits.push_back(std::bit_cast<std::uint32_t>(value));
                }
            }
        }
        return bits;
    };
    const auto single = simulate(1);
    const auto multiple = simulate(4);
    REQUIRE(std::ranges::equal(single, multiple));
}

TEST_CASE("Repeated Jolt worlds run inside a pool job without restarting workers",
          "[physics][jobs]") {
    static std::atomic<int> starts{};
    starts = 0;
    {
        aurore::core::jobs::Pool pool(
            {.workers = 1, .on_worker_start = [](std::uint32_t) noexcept { ++starts; }});
        for (int i = 0; i < 10; ++i) {
            auto backend = PhysicsBackend::create(pool);
            const auto body = backend->create_body(box_desc({0.0F, 2.0F, 0.0F}));
            std::latch started(1);
            auto tick_job = pool.submit([&] {
                started.count_down();
                backend->step_one_tick();
            });
            // Do not let the caller steal the outer task before the worker starts.
            started.wait();
            pool.wait(tick_job);
            REQUIRE(backend->get_transform(body).position.y < 2.0F);
        }
    }
    REQUIRE(starts.load() == 1);
}

TEST_CASE("Repeated worlds on the engine pool match a pool of one worker", "[physics][jobs]") {
    const auto simulate = [](aurore::core::jobs::Pool& pool) {
        auto backend = PhysicsBackend::create(pool);
        backend->create_body(floor_desc());
        std::vector<BodyHandle> bodies;
        bodies.reserve(48);
        for (int i = 0; i < 48; ++i) {
            const int layer = i / 4;
            bodies.push_back(backend->create_body(box_desc(
                {static_cast<float>(i % 4) - 1.5F, 1.0F + (static_cast<float>(layer) * 1.1F),
                 static_cast<float>(i % 3) - 1.0F})));
        }
        std::vector<std::uint32_t> bits;
        bits.reserve(bodies.size() * 7);
        for (int i = 0; i < 90; ++i) {
            backend->step_one_tick();
        }
        for (auto body : bodies) {
            const auto [p, q] = backend->get_transform(body);
            for (float value : {p.x, p.y, p.z, q.w, q.x, q.y, q.z}) {
                bits.push_back(std::bit_cast<std::uint32_t>(value));
            }
        }
        return bits;
    };
    aurore::core::jobs::Pool one({.workers = 1});
    const auto expected = simulate(one);
    auto& engine = aurore::core::jobs::engine_pool();
    for (int i = 0; i < 10; ++i) {
        REQUIRE(std::ranges::equal(simulate(engine), expected));
    }
}

TEST_CASE("PhysicsBackend box and sphere fall and settle on a real floor", "[physics]") {
    auto backend = PhysicsBackend::create();
    aurore::test::BackendFrames backend_frames{*backend};
    backend->create_body(floor_desc());
    auto desc = box_desc({0.0F, 4.0F, 0.0F});
    SECTION("box") {}
    SECTION("sphere") {
        desc.shape = SphereShape{.radius = 0.5F};
    }
    const auto body = backend->create_body(desc);
    backend_frames.step(0.25F);
    CHECK(backend->get_transform(body).position.y < 3.9F);
    advance_quarters(*backend);
    const auto settled = backend->get_transform(body);
    CHECK_THAT(settled.position.y, WithinAbs(0.5F, resting_tolerance));
    advance_quarters(*backend, 2);
    CHECK_THAT(backend->get_transform(body).position.y, WithinAbs(settled.position.y, 0.01F));
}

TEST_CASE("PhysicsBackend half ticks do not expose unfinished simulation", "[physics]") {
    auto backend = PhysicsBackend::create();
    aurore::test::BackendFrames backend_frames{*backend};
    auto reference = PhysicsBackend::create();
    aurore::test::BackendFrames reference_frames{*reference};
    const auto body = backend->create_body(box_desc({0.0F, 10.0F, 0.0F}));
    const auto reference_body = reference->create_body(box_desc({0.0F, 10.0F, 0.0F}));
    const auto initial = backend->get_transform(body);
    backend_frames.step(tick / 2.0F);
    check_pose(backend->get_transform(body), initial);
    backend_frames.step(0.0F);
    check_pose(backend->get_transform(body), initial);
    backend_frames.step(tick / 2.0F);
    reference_frames.step(tick);
    CHECK(backend->get_transform(body).position.y < initial.position.y - 0.001F);
    check_pose(backend->get_transform(body), reference->get_transform(reference_body));
}

TEST_CASE("PhysicsBackend elapsed partitions retain fractional time across frames", "[physics]") {
    auto backend = PhysicsBackend::create();
    aurore::test::BackendFrames backend_frames{*backend};
    auto reference = PhysicsBackend::create();
    aurore::test::BackendFrames reference_frames{*reference};
    backend->create_body(floor_desc());
    reference->create_body(floor_desc());
    const auto body = backend->create_body(box_desc({0.0F, 4.0F, 0.0F}));
    const auto reference_body = reference->create_body(box_desc({0.0F, 4.0F, 0.0F}));
    // Binary-exact frame deltas total 0.375 s: 22 ticks plus half a tick.
    for (int i = 0; i < 8; ++i) {
        backend_frames.step(0.03125F);
        backend_frames.step(0.015625F);
    }
    reference_frames.step(0.25F);
    reference_frames.step(0.125F);
    check_pose(backend->get_transform(body), reference->get_transform(reference_body));
    const auto before = backend->get_transform(body);
    backend_frames.step(0.0078125F);
    reference_frames.step(0.0078125F);
    check_pose(backend->get_transform(body), before);
    backend_frames.step(0.0009765625F);
    reference_frames.step(0.0009765625F);
    CHECK(backend->get_transform(body).position.y < before.position.y - 0.01F);
    check_pose(backend->get_transform(body), reference->get_transform(reference_body));
    // Continue through contact with different accepted-time partitions.
    for (int i = 0; i < 12; ++i) {
        backend_frames.step(0.125F);
        backend_frames.step(0.125F);
        reference_frames.step(0.25F);
    }
    check_pose(backend->get_transform(body), reference->get_transform(reference_body));
    CHECK_THAT(backend->get_transform(body).position.y, WithinAbs(0.5F, resting_tolerance));
}

TEST_CASE("PhysicsBackend clamps long frames to fifteen ticks without catchup debt", "[physics]") {
    auto backend = PhysicsBackend::create();
    aurore::test::BackendFrames backend_frames{*backend};
    auto reference = PhysicsBackend::create();
    aurore::test::BackendFrames reference_frames{*reference};
    const auto body = backend->create_body(box_desc({0.0F, 10.0F, 0.0F}));
    const auto reference_body = reference->create_body(box_desc({0.0F, 10.0F, 0.0F}));
    SECTION("without prior remainder") {
        backend_frames.step(1.0F);
        reference_frames.step(0.25F);
    }
    SECTION("prior fractional time is retained without a sixteenth tick") {
        backend_frames.step(0.015625F);
        reference_frames.step(0.015625F);
        backend_frames.step(1.0F);
        for (int i = 0; i < 15; ++i) {
            reference_frames.step(tick);
        }
    }
    check_pose(backend->get_transform(body), reference->get_transform(reference_body));
    const auto capped = backend->get_transform(body);
    backend_frames.step(0.0F);
    check_pose(backend->get_transform(body), capped);
    backend_frames.step(0.001953125F);
    reference_frames.step(0.001953125F);
    check_pose(backend->get_transform(body), reference->get_transform(reference_body));
}

TEST_CASE("PhysicsBackend invalid deltas preserve both pose and accumulated time", "[physics]") {
    float invalid = 0.0F;
    SECTION("negative") {
        invalid = -0.01F;
    }
    SECTION("NaN") {
        invalid = nan_value;
    }
    SECTION("positive infinity") {
        invalid = infinity;
    }
    SECTION("negative infinity") {
        invalid = -infinity;
    }
    auto backend = PhysicsBackend::create();
    aurore::test::BackendFrames backend_frames{*backend};
    auto reference = PhysicsBackend::create();
    aurore::test::BackendFrames reference_frames{*reference};
    const auto body = backend->create_body(box_desc({0.0F, 10.0F, 0.0F}));
    const auto reference_body = reference->create_body(box_desc({0.0F, 10.0F, 0.0F}));
    backend_frames.step(0.015625F);
    reference_frames.step(0.015625F);
    const auto before = backend->get_transform(body);
    REQUIRE_THROWS_AS(backend_frames.step(invalid), std::invalid_argument);
    check_pose(backend->get_transform(body), before);
    backend_frames.step(0.001953125F);
    reference_frames.step(0.001953125F);
    CHECK(backend->get_transform(body).position.y < before.position.y - 0.001F);
    check_pose(backend->get_transform(body), reference->get_transform(reference_body));
    backend_frames.step(0.125F);
    reference_frames.step(0.125F);
    check_pose(backend->get_transform(body), reference->get_transform(reference_body));
}

TEST_CASE("PhysicsBackend invalid descriptors cannot mutate an existing world", "[physics]") {
    auto backend = PhysicsBackend::create();
    aurore::test::BackendFrames backend_frames{*backend};
    auto reference = PhysicsBackend::create();
    aurore::test::BackendFrames reference_frames{*reference};
    backend->create_body(floor_desc());
    reference->create_body(floor_desc());
    const auto body = backend->create_body(box_desc({0.0F, 3.0F, 0.0F}));
    const auto reference_body = reference->create_body(box_desc({0.0F, 3.0F, 0.0F}));
    const auto before = backend->get_transform(body);
    auto candidate = box_desc({0.0F, 3.0F, 0.0F}, MotionType::Static);
    // A leaked candidate would overlap the probe and change its trajectory.
    candidate.shape = BoxShape{.half_extents = Vec3{2.0F}};
    const auto reject = [&](const BodyDesc& desc) {
        REQUIRE_THROWS_AS(backend->create_body(desc), std::invalid_argument);
        check_pose(backend->get_transform(body), before);
    };
    SECTION("finite shape offset") {
        for (const float value : {nan_value, infinity, -infinity}) {
            CAPTURE(value);
            for (int axis = 0; axis < 3; ++axis) {
                CAPTURE(axis);
                auto invalid = candidate;
                invalid.shape_offset[axis] = value;
                reject(invalid);
            }
        }
    }
    SECTION("finite positive box axes and sphere radius") {
        for (const float value : {0.0F, -1.0F, nan_value, infinity, -infinity}) {
            CAPTURE(value);
            for (int axis = 0; axis < 3; ++axis) {
                CAPTURE(axis);
                auto invalid = candidate;
                std::get<BoxShape>(invalid.shape).half_extents[axis] = value;
                reject(invalid);
            }
            auto invalid = candidate;
            invalid.shape = SphereShape{.radius = value};
            reject(invalid);
        }
    }
    SECTION("finite position and finite nonzero quaternion") {
        for (const float value : {nan_value, infinity, -infinity}) {
            CAPTURE(value);
            for (int axis = 0; axis < 3; ++axis) {
                auto invalid = candidate;
                invalid.position[axis] = value;
                reject(invalid);
            }
            for (auto component : {&glm::quat::x, &glm::quat::y, &glm::quat::z, &glm::quat::w}) {
                auto invalid = candidate;
                invalid.rotation.*component = value;
                reject(invalid);
            }
        }
        auto invalid = candidate;
        invalid.rotation = glm::quat{0.0F, 0.0F, 0.0F, 0.0F};
        reject(invalid);
    }
    SECTION("finite positive dynamic mass") {
        for (const float value : {0.0F, -1.0F, nan_value, infinity, -infinity}) {
            auto invalid = candidate;
            invalid.motion_type = MotionType::Dynamic;
            invalid.mass = value;
            CAPTURE(value);
            reject(invalid);
        }
    }
    SECTION("finite nonnegative friction and restitution within zero to one") {
        for (const float value : {-1.0F, nan_value, infinity, -infinity}) {
            auto invalid = candidate;
            invalid.friction = value;
            CAPTURE(value);
            reject(invalid);
        }
        for (const float value : {-0.1F, 1.1F, nan_value, infinity, -infinity}) {
            auto invalid = candidate;
            invalid.restitution = value;
            CAPTURE(value);
            reject(invalid);
        }
    }
    backend_frames.step(0.25F);
    reference_frames.step(0.25F);
    check_pose(backend->get_transform(body), reference->get_transform(reference_body));
    advance_quarters(*backend);
    advance_quarters(*reference);
    check_pose(backend->get_transform(body), reference->get_transform(reference_body));
    CHECK_THAT(backend->get_transform(body).position.y, WithinAbs(0.5F, resting_tolerance));
}

TEST_CASE("PhysicsBackend normalizes finite quaternion norms without changing shape orientation",
          "[physics]") {
    float scale = 2.0F;
    SECTION("ordinary nonunit norm") {}
    SECTION("large finite norm whose float square overflows") {
        scale = 1.0e30F;
    }
    SECTION("small nonzero norm whose float square underflows") {
        scale = 1.0e-30F;
    }
    auto backend = PhysicsBackend::create();
    backend->create_body(floor_desc());
    auto desc = box_desc({0.0F, 4.0F, 0.0F});
    desc.shape = BoxShape{.half_extents = Vec3{1.0F, 0.5F, 0.5F}};
    desc.rotation = glm::quat{scale, 0.0F, 0.0F, scale};
    const auto body = backend->create_body(desc);
    const auto expected_rotation = glm::angleAxis(glm::radians(90.0F), Vec3{0.0F, 0.0F, 1.0F});
    const auto initial = backend->get_transform(body);
    CHECK_THAT(glm::length(initial.rotation), WithinAbs(1.0F, pose_tolerance));
    check_pose(initial, BodyTransform{desc.position, expected_rotation});
    advance_quarters(*backend);
    // The rotated long box axis is vertical, so the resting height is 1 m.
    CHECK_THAT(backend->get_transform(body).position.y, WithinAbs(1.0F, resting_tolerance));
}

TEST_CASE("PhysicsBackend ignores unused static and kinematic mass during real contact",
          "[physics]") {
    MotionType motion = MotionType::Static;
    SECTION("static") {}
    SECTION("kinematic") {
        motion = MotionType::Kinematic;
    }
    auto backend = PhysicsBackend::create();
    constexpr std::array masses{0.0F, -1.0F, nan_value, infinity, -infinity};
    std::array<BodyHandle, masses.size()> probes{};
    for (std::size_t i = 0; i < masses.size(); ++i) {
        const float x = static_cast<float>(i) * 12.0F;
        auto platform = floor_desc(motion);
        platform.position.x = x;
        platform.mass = masses[i];
        const auto floor = backend->create_body(platform);
        backend->set_driven_transform(floor, {{x, 0.5F, 0.0F}, platform.rotation});
        probes[i] = backend->create_body(box_desc({x, 4.0F, 0.0F}));
    }
    advance_quarters(*backend);
    for (std::size_t i = 0; i < probes.size(); ++i) {
        CAPTURE(masses[i]);
        CHECK_THAT(backend->get_transform(probes[i]).position.y,
                   WithinAbs(1.5F, resting_tolerance));
    }
}

TEST_CASE("PhysicsBackend static edits immediately relocate the floor contact", "[physics]") {
    auto backend = PhysicsBackend::create();
    aurore::test::BackendFrames backend_frames{*backend};
    auto floor = floor_desc();
    floor.shape = BoxShape{.half_extents = Vec3{2.0F, 0.5F, 2.0F}};
    const auto platform = backend->create_body(floor);
    SECTION("moving the floor relocates collision before any tick") {
        const auto old_probe = backend->create_body(box_desc({0.0F, 3.0F, 0.0F}));
        const auto new_probe = backend->create_body(box_desc({8.0F, 3.0F, 0.0F}));
        const BodyTransform target{{8.0F, 0.5F, 0.0F}, {1.0e30F, 0.0F, 0.0F, 0.0F}};
        backend->set_driven_transform(platform, target);
        const BodyTransform normalized_target{target.position, floor.rotation};
        check_pose(backend->get_transform(platform), normalized_target);
        backend_frames.step(tick / 2.0F);
        check_pose(backend->get_transform(platform), normalized_target);
        CHECK_THAT(backend->get_transform(new_probe).position.y, WithinAbs(3.0F, pose_tolerance));
        advance_quarters(*backend);
        CHECK(backend->get_transform(old_probe).position.y < -10.0F);
        CHECK_THAT(backend->get_transform(new_probe).position.y,
                   WithinAbs(1.5F, resting_tolerance));
    }
    SECTION("lowering settled support does not leave a body floating") {
        const auto body = backend->create_body(box_desc({0.0F, 3.0F, 0.0F}));
        advance_quarters(*backend, 20);
        REQUIRE_THAT(backend->get_transform(body).position.y, WithinAbs(0.5F, resting_tolerance));
        const BodyTransform target{{0.0F, -1.5F, 0.0F}, floor.rotation};
        backend->set_driven_transform(platform, target);
        check_pose(backend->get_transform(platform), target);
        advance_quarters(*backend);
        CHECK_THAT(backend->get_transform(body).position.y, WithinAbs(-0.5F, resting_tolerance));
    }
}

TEST_CASE("PhysicsBackend keeps the latest kinematic target and moves it velocity-aware",
          "[physics]") {
    auto backend = PhysicsBackend::create();
    aurore::test::BackendFrames backend_frames{*backend};
    const auto platform = backend->create_body(floor_desc(MotionType::Kinematic));
    const auto body = backend->create_body(box_desc({0.0F, 3.0F, 0.0F}));
    advance_quarters(*backend);
    REQUIRE_THAT(backend->get_transform(body).position.y, WithinAbs(0.5F, resting_tolerance));
    const auto initial_platform = backend->get_transform(platform);
    backend->set_driven_transform(platform, {{0.0F, -0.1F, 0.0F}, initial_platform.rotation});
    backend_frames.step(tick / 4.0F);
    check_pose(backend->get_transform(platform), initial_platform);
    const BodyTransform latest{{0.0F, -0.3F, 0.0F}, {1.0e30F, 0.0F, 0.0F, 0.0F}};
    backend->set_driven_transform(platform, latest);
    backend_frames.step(tick / 4.0F);
    check_pose(backend->get_transform(platform), initial_platform);
    backend_frames.step(tick / 2.0F);
    const BodyTransform normalized_latest{latest.position, initial_platform.rotation};
    check_pose(backend->get_transform(platform), normalized_latest);
    backend_frames.step(0.125F);
    check_pose(backend->get_transform(platform), normalized_latest);
    // A 20 cm rise over h gives upward contact velocity, unlike a teleport.
    // Only require a clear launch above the new 70 cm resting height.
    CHECK(backend->get_transform(body).position.y > 1.0F);
    advance_quarters(*backend, 16);
    check_pose(backend->get_transform(platform), normalized_latest);
    CHECK_THAT(backend->get_transform(body).position.y, WithinAbs(0.7F, resting_tolerance));
}

TEST_CASE("PhysicsBackend invalid driven poses preserve the current or pending floor target",
          "[physics]") {
    MotionType motion = MotionType::Static;
    SECTION("static pose is already applied") {}
    SECTION("kinematic target is still pending") {
        motion = MotionType::Kinematic;
    }
    auto backend = PhysicsBackend::create();
    aurore::test::BackendFrames backend_frames{*backend};
    const auto platform = backend->create_body(floor_desc(motion));
    const auto body = backend->create_body(box_desc({0.0F, 3.0F, 0.0F}));
    const BodyTransform target{{0.0F, 0.5F, 0.0F}, {1.0F, 0.0F, 0.0F, 0.0F}};
    backend->set_driven_transform(platform, target);
    backend_frames.step(0.015625F);
    const auto before = backend->get_transform(platform);
    const auto reject = [&](const BodyTransform& invalid) {
        REQUIRE_THROWS_AS(backend->set_driven_transform(platform, invalid), std::invalid_argument);
        check_pose(backend->get_transform(platform), before);
    };
    for (const float value : {nan_value, infinity, -infinity}) {
        for (int axis = 0; axis < 3; ++axis) {
            auto invalid = target;
            invalid.position[axis] = value;
            reject(invalid);
        }
        for (auto component : {&glm::quat::x, &glm::quat::y, &glm::quat::z, &glm::quat::w}) {
            auto invalid = target;
            invalid.rotation.*component = value;
            reject(invalid);
        }
    }
    reject({target.position, {0.0F, 0.0F, 0.0F, 0.0F}});
    backend_frames.step(0.001953125F);
    check_pose(backend->get_transform(platform), target);
    advance_quarters(*backend);
    CHECK_THAT(backend->get_transform(body).position.y, WithinAbs(1.5F, resting_tolerance));
}

TEST_CASE("PhysicsBackend dynamic driving rejects without changing simulated motion", "[physics]") {
    auto backend = PhysicsBackend::create();
    aurore::test::BackendFrames backend_frames{*backend};
    auto reference = PhysicsBackend::create();
    aurore::test::BackendFrames reference_frames{*reference};
    backend->create_body(floor_desc());
    reference->create_body(floor_desc());
    const auto body = backend->create_body(box_desc({0.0F, 3.0F, 0.0F}));
    const auto reference_body = reference->create_body(box_desc({0.0F, 3.0F, 0.0F}));
    backend_frames.step(0.125F);
    reference_frames.step(0.125F);
    const BodyTransform target{{20.0F, 8.0F, 0.0F}, {1.0F, 0.0F, 0.0F, 0.0F}};
    REQUIRE_THROWS_AS(backend->set_driven_transform(body, target), std::invalid_argument);
    check_pose(backend->get_transform(body), reference->get_transform(reference_body));
    backend_frames.step(0.25F);
    reference_frames.step(0.25F);
    check_pose(backend->get_transform(body), reference->get_transform(reference_body));
    advance_quarters(*backend);
    advance_quarters(*reference);
    check_pose(backend->get_transform(body), reference->get_transform(reference_body));
    CHECK_THAT(backend->get_transform(body).position.y, WithinAbs(0.5F, resting_tolerance));
}

TEST_CASE("PhysicsBackend destroying a floor leaves no ghost collision", "[physics]") {
    auto backend = PhysicsBackend::create();
    aurore::test::BackendFrames backend_frames{*backend};
    auto reference = PhysicsBackend::create();
    aurore::test::BackendFrames reference_frames{*reference};
    const auto floor = backend->create_body(floor_desc());
    const auto body = backend->create_body(box_desc({0.0F, 3.0F, 0.0F}));
    const auto reference_body = reference->create_body(box_desc({0.0F, 3.0F, 0.0F}));
    backend_frames.step(0.25F);
    reference_frames.step(0.25F);
    backend->destroy_body(floor);
    advance_quarters(*backend, 6);
    advance_quarters(*reference, 6);
    CHECK(backend->get_transform(body).position.y < -5.0F);
    check_pose(backend->get_transform(body), reference->get_transform(reference_body));
}

TEST_CASE("PhysicsBackend body identities and simultaneous backend lifetimes remain isolated",
          "[physics]") {
    auto first = PhysicsBackend::create();
    aurore::test::BackendFrames first_frames{*first};
    auto second = PhysicsBackend::create();
    aurore::test::BackendFrames second_frames{*second};
    first->create_body(floor_desc());
    second->create_body(floor_desc());
    auto first_body = first->create_body(box_desc({0.0F, 3.0F, 0.0F}));
    const auto second_body = second->create_body(box_desc({0.0F, 3.0F, 0.0F}));
    SECTION("invalid stale and foreign handles cannot affect replacement bodies") {
        const auto stale = first_body;
        first->destroy_body(stale);
        first_body = first->create_body(box_desc({0.0F, 3.0F, 0.0F}));
        const auto before = first->get_transform(first_body);
        for (const auto invalid : {BodyHandle{}, stale, second_body}) {
            CAPTURE(invalid.value);
            REQUIRE_THROWS_AS(first->get_transform(invalid), std::invalid_argument);
            REQUIRE_THROWS_AS(first->destroy_body(invalid), std::invalid_argument);
            REQUIRE_THROWS_AS(first->set_driven_transform(invalid, before), std::invalid_argument);
            check_pose(first->get_transform(first_body), before);
            check_pose(second->get_transform(second_body), before);
        }
        REQUIRE_THROWS_AS(second->destroy_body(first_body), std::invalid_argument);
        advance_quarters(*first);
        advance_quarters(*second);
        check_pose(first->get_transform(first_body), second->get_transform(second_body));
        CHECK_THAT(first->get_transform(first_body).position.y, WithinAbs(0.5F, resting_tolerance));
    }
    SECTION("tearing down either backend leaves the other operational") {
        const auto untouched = second->get_transform(second_body);
        first_frames.step(0.125F);
        check_pose(second->get_transform(second_body), untouched);
        second_frames.step(0.125F);
        check_pose(first->get_transform(first_body), second->get_transform(second_body));
        PhysicsBackend* survivor = nullptr;
        BodyHandle survivor_body;
        SECTION("first-created backend dies first") {
            first.reset();
            survivor = second.get();
            survivor_body = second_body;
        }
        SECTION("last-created backend dies first") {
            second.reset();
            survivor = first.get();
            survivor_body = first_body;
        }
        // Acquire/release another world while the surviving old shapes still exist.
        {
            auto temporary = PhysicsBackend::create();
            aurore::test::BackendFrames temporary_frames{*temporary};
            auto sphere = box_desc({3.0F, 3.0F, 0.0F});
            sphere.shape = SphereShape{.radius = 0.5F};
            const auto probe = survivor->create_body(sphere);
            const auto temporary_body = temporary->create_body(box_desc({0.0F, 3.0F, 0.0F}));
            temporary_frames.step(tick);
            CHECK(temporary->get_transform(temporary_body).position.y < 2.999F);
            advance_quarters(*survivor);
            CHECK_THAT(survivor->get_transform(probe).position.y,
                       WithinAbs(0.5F, resting_tolerance));
        }
        advance_quarters(*survivor, 2);
        CHECK_THAT(survivor->get_transform(survivor_body).position.y,
                   WithinAbs(0.5F, resting_tolerance));
        first.reset();
        second.reset();
        auto restarted = PhysicsBackend::create();
        aurore::test::BackendFrames restarted_frames{*restarted};
        const auto body = restarted->create_body(box_desc({0.0F, 3.0F, 0.0F}));
        REQUIRE_THROWS_AS(restarted->get_transform(first_body), std::invalid_argument);
        REQUIRE_THROWS_AS(restarted->get_transform(second_body), std::invalid_argument);
        restarted_frames.step(tick);
        CHECK(restarted->get_transform(body).position.y < 2.999F);
    }
}

TEST_CASE("PhysicsBackend a dynamic body with a shape offset rests with the shape on the floor",
          "[physics]") {
    auto backend = PhysicsBackend::create();
    backend->create_body(floor_desc());
    auto desc = box_desc({0.0F, 4.0F, 0.0F});
    desc.shape_offset = Vec3{0.0F, 0.5F, 0.0F};
    float expected_origin_y = 0.0F; // the shape centre rests 0.5 m above the floor
    SECTION("box") {}
    SECTION("sphere") {
        desc.shape = SphereShape{.radius = 0.5F};
    }
    SECTION("a shape lower than its origin") {
        desc.shape_offset = Vec3{0.0F, -0.25F, 0.0F};
        expected_origin_y = 0.75F;
    }
    const auto body = backend->create_body(desc);
    // The pose is the origin's: the offset is never added to what the body reports.
    check_pose(backend->get_transform(body), {desc.position, desc.rotation});
    advance_quarters(*backend);
    const auto settled = backend->get_transform(body);
    CHECK_THAT(settled.position.y, WithinAbs(expected_origin_y, resting_tolerance));
    CHECK_THAT(settled.position.x, WithinAbs(0.0F, resting_tolerance));
    CHECK_THAT(settled.position.z, WithinAbs(0.0F, resting_tolerance));
}

TEST_CASE("PhysicsBackend a static shape offset follows the body's frame and driven poses",
          "[physics]") {
    auto backend = PhysicsBackend::create();
    // A floor slab whose top face is at the body origin's height, offset below its origin.
    auto slab = floor_desc();
    slab.position = {0.0F, 0.0F, 0.0F};
    slab.shape_offset = Vec3{0.0F, -0.5F, 0.0F};
    const auto body = backend->create_body(slab);
    const auto probe_at = [&](float x) { return backend->create_body(box_desc({x, 3.0F, 0.0F})); };
    SECTION("the offset applies at creation") {
        const auto probe = probe_at(0.0F);
        advance_quarters(*backend);
        CHECK_THAT(backend->get_transform(probe).position.y, WithinAbs(0.5F, resting_tolerance));
    }
    SECTION("a driven pose moves the offset shape with the origin") {
        backend->set_driven_transform(body, {{20.0F, 0.0F, 0.0F}, slab.rotation});
        const auto vacated = probe_at(0.0F);
        const auto arrived = probe_at(20.0F);
        advance_quarters(*backend);
        CHECK(backend->get_transform(vacated).position.y < -10.0F);
        CHECK_THAT(backend->get_transform(arrived).position.y, WithinAbs(0.5F, resting_tolerance));
        check_pose(backend->get_transform(body), {{20.0F, 0.0F, 0.0F}, slab.rotation});
    }
    SECTION("the offset is expressed in the body's rotated frame") {
        // 90 degrees about Z turns the local -Y offset into world +X, so a unit cube
        // centred one metre along +X has its top face at y = 0.5.
        auto rotated = box_desc({0.0F, 0.0F, 0.0F}, MotionType::Static);
        rotated.rotation = glm::angleAxis(glm::radians(90.0F), Vec3{0.0F, 0.0F, 1.0F});
        rotated.shape_offset = Vec3{0.0F, -1.0F, 0.0F};
        backend->destroy_body(body);
        backend->create_body(rotated);
        const auto on_cube = probe_at(1.0F);
        const auto beside = probe_at(-1.0F);
        advance_quarters(*backend);
        CHECK_THAT(backend->get_transform(on_cube).position.y, WithinAbs(1.0F, resting_tolerance));
        CHECK(backend->get_transform(beside).position.y < -10.0F);
    }
}

TEST_CASE("PhysicsBackend a kinematic body with a shape offset keeps the origin pose",
          "[physics]") {
    auto backend = PhysicsBackend::create();
    auto slab = floor_desc(MotionType::Kinematic);
    slab.position = {0.0F, 0.0F, 0.0F};
    slab.shape_offset = Vec3{0.0F, -0.5F, 0.0F};
    const auto body = backend->create_body(slab);
    const BodyTransform target{{8.0F, 0.0F, 0.0F}, slab.rotation};
    backend->set_driven_transform(body, target);
    advance_quarters(*backend, 4);
    check_pose(backend->get_transform(body), target);
    const auto probe = backend->create_body(box_desc({8.0F, 3.0F, 0.0F}));
    advance_quarters(*backend);
    CHECK_THAT(backend->get_transform(probe).position.y, WithinAbs(0.5F, resting_tolerance));
}

// 0029:T004: a full world (the 1024-body capacity) with every dynamic body resting on one floor at
// the same time steps without overflowing the pair or contact buffers and every body settles.
TEST_CASE("PhysicsBackend a full world of bodies resting on one floor steps and settles",
          "[physics]") {
    auto backend = PhysicsBackend::create();
    auto floor = floor_desc();
    floor.shape = BoxShape{.half_extents = Vec3{10.0F, 0.5F, 10.0F}};
    backend->create_body(floor);
    constexpr int grid = 32;
    constexpr int dynamic_count = 1023; // plus the floor: the backend's capacity of 1024
    constexpr float half_extent = 0.2F;
    std::vector<BodyHandle> boxes;
    boxes.reserve(dynamic_count);
    for (int i = 0; i < dynamic_count; ++i) {
        const int column = i % grid;
        const int row = i / grid;
        BodyDesc desc;
        desc.motion_type = MotionType::Dynamic;
        desc.position = Vec3{(static_cast<float>(column) * 0.6F) - 9.3F, 1.0F,
                             (static_cast<float>(row) * 0.6F) - 9.3F};
        desc.shape = BoxShape{.half_extents = Vec3{half_extent}};
        boxes.push_back(backend->create_body(desc));
    }
    advance_quarters(*backend);
    for (const BodyHandle box : boxes) {
        CHECK_THAT(backend->get_transform(box).position.y,
                   WithinAbs(half_extent, resting_tolerance));
    }
}

// 0030:T001a (ADR-0027 section 5): a clock's frames are the same ticks as explicit ones.
TEST_CASE("PhysicsBackend clock frames match explicit ticks through contact, bit for bit",
          "[physics][tick_clock]") {
    auto backend = PhysicsBackend::create();
    auto reference = PhysicsBackend::create();
    aurore::test::BackendFrames reference_frames{*reference};
    backend->create_body(floor_desc());
    reference->create_body(floor_desc());
    const auto body = backend->create_body(box_desc({0.0F, 4.0F, 0.0F}));
    const auto reference_body = reference->create_body(box_desc({0.0F, 4.0F, 0.0F}));
    const auto kinematic =
        backend->create_body(box_desc({3.0F, 1.0F, 0.0F}, MotionType::Kinematic));
    const auto reference_kinematic =
        reference->create_body(box_desc({3.0F, 1.0F, 0.0F}, MotionType::Kinematic));
    backend->set_driven_transform(kinematic, {{3.0F, 2.0F, 0.0F}, {1.0F, 0.0F, 0.0F, 0.0F}});
    reference->set_driven_transform(reference_kinematic,
                                    {{3.0F, 2.0F, 0.0F}, {1.0F, 0.0F, 0.0F, 0.0F}});

    // 12 quarters (180 ticks) bring the box down onto the floor and to rest.
    for (int frame = 0; frame < 12; ++frame) {
        reference_frames.step(0.25F);
        for (int tick_index = 0; tick_index < 15; ++tick_index) {
            backend->step_one_tick();
        }
        const auto actual = backend->get_transform(body);
        const auto expected = reference->get_transform(reference_body);
        CHECK(actual.position == expected.position);
        CHECK(actual.rotation == expected.rotation);
        CHECK(backend->get_transform(kinematic).position ==
              reference->get_transform(reference_kinematic).position);
    }
    CHECK_THAT(backend->get_transform(body).position.y, WithinAbs(0.5F, resting_tolerance));
}

TEST_CASE("Scene settings leave headroom and stop at the limits", "[physics][settings]") {
    using aurore::physics::kMaxBodies;
    using aurore::physics::settings_for_scene;
    const aurore::physics::PhysicsSettings defaults;
    const auto small = settings_for_scene(10, 4);
    CHECK(small.max_bodies == 1034);
    CHECK(small.max_body_pairs == defaults.max_body_pairs);
    CHECK(small.max_contact_constraints == defaults.max_contact_constraints);
    CHECK(small.temp_allocator_bytes == defaults.temp_allocator_bytes);

    const auto moving = settings_for_scene(4000, 4000);
    CHECK(moving.max_bodies == 6000);
    CHECK(moving.max_contact_constraints == 60000);
    // Static bodies need no contacts.
    CHECK(settings_for_scene(4000, 0).max_contact_constraints == defaults.max_contact_constraints);

    const auto largest = settings_for_scene(kMaxBodies * 2, kMaxBodies * 2);
    CHECK(largest.max_bodies == kMaxBodies);
    CHECK(largest.max_contact_constraints == 163840);
}

TEST_CASE("Invalid physics settings are rejected", "[physics][settings]") {
    using aurore::physics::PhysicsSettings;
    CHECK_THROWS_AS(PhysicsBackend::create(PhysicsSettings{.max_bodies = 0}),
                    std::invalid_argument);
    CHECK_THROWS_AS(PhysicsBackend::create(PhysicsSettings{
                        .max_bodies = static_cast<std::uint32_t>(aurore::physics::kMaxBodies + 1)}),
                    std::invalid_argument);
    CHECK_THROWS_AS(PhysicsBackend::create(PhysicsSettings{.max_body_pairs = 0}),
                    std::invalid_argument);
    CHECK_THROWS_AS(PhysicsBackend::create(PhysicsSettings{.max_contact_constraints = 0}),
                    std::invalid_argument);
    CHECK_THROWS_AS(PhysicsBackend::create(PhysicsSettings{.temp_allocator_bytes = 0}),
                    std::invalid_argument);
}

TEST_CASE("Static compounds report the part a cast touches and are created all or none",
          "[physics][static_compound]") {
    using aurore::physics::CompoundPart;
    using aurore::physics::StaticCompoundDesc;
    auto backend = PhysicsBackend::create(aurore::physics::PhysicsSettings{.max_bodies = 3});
    // Part 1 is turned a quarter about +Y, so its offset along x lands on -z and its long side
    // lies along z.
    const std::vector<CompoundPart> pair{
        CompoundPart{.position = {0.0F, 0.0F, 0.0F}},
        CompoundPart{.position = {10.0F, 0.0F, 0.0F},
                     .rotation = glm::angleAxis(glm::radians(90.0F), Vec3{0.0F, 1.0F, 0.0F}),
                     .shape = BoxShape{.half_extents = {2.0F, 0.5F, 0.5F}},
                     .shape_offset = {3.0F, 0.0F, 0.0F}}};
    const std::vector<CompoundPart> single{CompoundPart{.shape = SphereShape{.radius = 1.0F}}};
    const std::vector<StaticCompoundDesc> descs{
        StaticCompoundDesc{.origin = {100.0F, 0.0F, 0.0F}, .parts = pair},
        StaticCompoundDesc{.origin = {200.0F, 0.0F, 0.0F}, .parts = single}};
    const auto bodies = backend->create_static_compounds(descs);
    REQUIRE(bodies.size() == 2);
    CHECK(backend->get_transform(bodies[0]).position == Vec3{100.0F, 0.0F, 0.0F});

    const auto cast_down = [&](Vec3 origin) {
        return backend->cast_sphere(aurore::physics::SphereCast{.origin = origin,
                                                                .direction = {0.0F, -1.0F, 0.0F},
                                                                .max_distance = 10.0F,
                                                                .radius = 0.1F});
    };
    const auto first = cast_down({100.0F, 5.0F, 0.0F});
    REQUIRE(first.has_value());
    CHECK(first->body.value == bodies[0].value);
    CHECK(first->part == 0);
    for (const float z : {-1.5F, -4.5F}) {
        const auto second = cast_down({110.0F, 5.0F, z});
        REQUIRE(second.has_value());
        CHECK(second->body.value == bodies[0].value);
        CHECK(second->part == 1);
    }
    CHECK_FALSE(cast_down({110.0F, 5.0F, 0.0F}).has_value());
    const auto alone = cast_down({200.0F, 5.0F, 0.0F});
    REQUIRE(alone.has_value());
    CHECK(alone->body.value == bodies[1].value);
    CHECK(alone->part == 0);

    // Only one slot is left: neither of two more fits, and the slot stays free.
    CHECK_THROWS_AS(backend->create_static_compounds(descs), std::runtime_error);
    const std::vector<CompoundPart> flat{
        CompoundPart{.shape = BoxShape{.half_extents = {1.0F, 0.0F, 1.0F}}}};
    const std::vector<StaticCompoundDesc> invalid{StaticCompoundDesc{.parts = single},
                                                  StaticCompoundDesc{.parts = flat}};
    CHECK_THROWS_AS(backend->create_static_compounds(invalid), std::invalid_argument);
    const std::vector<StaticCompoundDesc> empty{StaticCompoundDesc{}};
    CHECK_THROWS_AS(backend->create_static_compounds(empty), std::invalid_argument);
    CHECK(backend->create_static_compounds({}).empty());
    const auto last = backend->create_body(BodyDesc{.position = {0.0F, 50.0F, 0.0F}});
    backend->destroy_body(last);

    backend->destroy_body(bodies[0]);
    CHECK_FALSE(cast_down({100.0F, 5.0F, 0.0F}).has_value());
    CHECK(cast_down({200.0F, 5.0F, 0.0F}).has_value());
}
