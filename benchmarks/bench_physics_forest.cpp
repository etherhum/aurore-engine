// Physics cost of a forest (ADR-0045 Decision 3, 0046:T003): what Play start adds for the bodies,
// and one 60 Hz tick with a character walking among the trunks, at 1k, 10k and 50k trees.
#include <aurore/ecs/registry.hpp>
#include <aurore/physics/physics_backend.hpp>
#include <aurore/simulation/physics_sync.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/vegetation.hpp>
#include <aurore/world/vegetation_data.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <utility>
#include <vector>

namespace {

namespace physics = aurore::physics;
namespace world = aurore::world;
using Clock = std::chrono::steady_clock;

constexpr std::uint32_t kColumns = 250;
constexpr float kSpacing = 4.0F;
constexpr int kTicks = 1200;

double milliseconds_since(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

void add_forest(aurore::ecs::Registry& registry, std::uint32_t trees) {
    const auto floor = registry.create();
    registry.emplace<world::Transform>(floor,
                                       world::Transform{.position = {500.0F, -0.5F, 500.0F}});
    registry.emplace<world::RigidBody>(
        floor, world::RigidBody{.motion_type = physics::MotionType::Static});
    registry.emplace<world::Collider>(
        floor, world::Collider{.shape = physics::BoxShape{.half_extents = {600.0F, 0.5F, 600.0F}}});

    world::PlantType tree;
    tree.name = "tree";
    tree.tree = true;
    tree.trunk = world::Collider{.center = {0.0F, 1.0F, 0.0F},
                                 .shape = physics::BoxShape{.half_extents = {0.25F, 1.0F, 0.25F}}};
    world::Vegetation vegetation;
    vegetation.plant_types = {tree};
    vegetation.instances.reserve(trees);
    for (std::uint32_t i = 0; i < trees; ++i) {
        const std::uint32_t column = i % kColumns;
        const std::uint32_t row = i / kColumns;
        vegetation.instances.push_back(
            world::PlantInstance{.plant_type = 0,
                                 .position = {static_cast<float>(column) * kSpacing, 0.0F,
                                              static_cast<float>(row) * kSpacing},
                                 .yaw = static_cast<float>(i % 7U),
                                 .scale = 1.0F + (static_cast<float>(i % 5U) * 0.1F)});
    }
    const auto holder = registry.create();
    registry.emplace<world::Transform>(holder, world::Transform{});
    registry.emplace<world::Vegetation>(holder, std::move(vegetation));
}

void measure(std::uint32_t trees) {
    aurore::ecs::Registry registry;
    add_forest(registry, trees);

    const auto start = Clock::now();
    const std::size_t bodies = world::tree_trunk_tiles(registry).size() + 1;
    const auto backend = physics::PhysicsBackend::create(physics::settings_for_scene(bodies, 0));
    aurore::simulation::PhysicsSync sync(registry, *backend);
    sync.reconcile();
    if (sync.create_tree_trunks() != trees) {
        std::fputs("Missing trunks\n", stderr);
        std::exit(EXIT_FAILURE);
    }
    const double start_ms = milliseconds_since(start);

    // Diagonally from between the trunks, so it keeps touching and sliding along them.
    const auto character =
        backend->create_character(physics::CharacterDesc{.position = {2.0F, 0.0F, 2.0F}});
    std::vector<double> ticks;
    ticks.reserve(kTicks);
    for (int i = 0; i < kTicks; ++i) {
        backend->set_character_velocity(character, {3.0F, -1.0F, 0.5F});
        const auto tick = Clock::now();
        sync.tick();
        ticks.push_back(milliseconds_since(tick));
    }
    const float walked = backend->get_character_state(character).position.x - 2.0F;
    std::ranges::sort(ticks);
    std::printf("%6u trees  %4zu bodies  start %8.3f ms  tick median %.4f ms  p99 %.4f ms  "
                "walked %.1f m\n",
                trees, bodies, start_ms, ticks[ticks.size() / 2], ticks[ticks.size() * 99 / 100],
                static_cast<double>(walked));
}

} // namespace

int main() {
    // Warm up the process-wide pool and Jolt's registration before measuring.
    static_cast<void>(physics::PhysicsBackend::create());
    for (const std::uint32_t trees : {1'000U, 10'000U, 50'000U}) {
        measure(trees);
    }
    return 0;
}
