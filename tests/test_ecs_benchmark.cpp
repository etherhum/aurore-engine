#include <aurore/ecs/view.hpp>

#include <catch2/benchmark/catch_benchmark.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <string>
#include <vector>

using namespace aurore::ecs;

namespace {
struct Position {
    std::uint32_t x;
};
struct Velocity {
    std::uint32_t x;
};
struct Mass {
    std::uint32_t value;
};
} // namespace

TEST_CASE("ECS component scans", "[ecs][!benchmark]") {
    for (const std::uint32_t count : {10'000U, 100'000U}) {
        Registry registry;
        std::vector<Entity> entities;
        entities.reserve(count);
        for (std::uint32_t i = 0; i < count; ++i) {
            const Entity entity = registry.create(EntityGuid{i + 1U});
            entities.push_back(entity);
            registry.emplace<Position>(entity, i);
            if (i % 2 == 0) {
                registry.emplace<Velocity>(entity, i);
            }
            if (i % 3 == 0) {
                registry.emplace<Mass>(entity, i);
            }
        }

        BENCHMARK("has " + std::to_string(count)) {
            std::size_t hits = 0;
            for (const Entity entity : entities) {
                hits += registry.has<Velocity>(entity);
            }
            return hits;
        };
        BENCHMARK("get " + std::to_string(count)) {
            std::uint64_t sum = 0;
            for (const Entity entity : entities) {
                sum += registry.get<Position>(entity).x;
            }
            return sum;
        };
        BENCHMARK("view " + std::to_string(count)) {
            std::uint64_t sum = 0;
            for (auto [entity, position, velocity, mass] :
                 View<Position, Velocity, Mass>(registry)) {
                sum += entity.index + position.x + velocity.x + mass.value;
            }
            return sum;
        };
    }
}
