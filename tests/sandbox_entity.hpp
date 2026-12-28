#pragma once

#include <aurore/ecs/registry.hpp>

#include <cstdint>

namespace aurore::test {

// Each append-only Sandbox generator has a stable prefix and a one-based creation
// ordinal. Sky and fog extend Starter, and vegetation extends Terrain, so their
// shared entities keep their identities. Preserve creation order when extending them.
enum class SandboxFamily : std::uint64_t {
    Course = 0x434f555200000000ULL,
    Starter = 0x5354415200000000ULL,
    Terrain = 0x5445525200000000ULL,
    Spotlight = 0x53504f5400000000ULL,
};

[[nodiscard]] inline ecs::Entity add_sandbox_entity(ecs::Registry& registry, SandboxFamily family) {
    const auto ordinal = registry.pool_for<ecs::EntityGuid>().size() + 1;
    return registry.create(ecs::EntityGuid{.value = static_cast<std::uint64_t>(family) + ordinal});
}

} // namespace aurore::test
