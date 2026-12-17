#include <aurore/ecs/registry.hpp>
#include <aurore/ecs/view.hpp>

#include <catch2/catch_test_macros.hpp>
#include <stdexcept>
#include <string>
#include <type_traits>

using namespace aurore::ecs;

TEST_CASE("Registry indexes immutable GUIDs independently of reused handles", "[ecs][guid]") {
    Registry registry;
    const Entity first = registry.create();
    const EntityGuid saved = registry.get<EntityGuid>(first);
    CHECK(saved.value != 0);
    CHECK(registry.find(saved) == first);
    CHECK_THROWS_AS(registry.create(saved), std::invalid_argument);
    CHECK_THROWS_AS(registry.create(EntityGuid{}), std::invalid_argument);
    registry.destroy(first);
    CHECK(registry.find(saved) == kNullEntity);
    const Entity next = registry.create();
    CHECK(next.index == first.index);
    CHECK(registry.get<EntityGuid>(next) != saved);
    const Entity restored = registry.create(saved);
    registry.destroy(first);
    CHECK(registry.find(saved) == restored);
    registry.destroy(next);
    REQUIRE(registry.pool_for<EntityGuid>().size() == 1);
    for (auto [entity, guid] : View<EntityGuid>(registry)) {
        static_assert(std::is_same_v<decltype(guid), const EntityGuid&>);
        CHECK(entity == restored);
        CHECK(guid == saved);
    }
}

TEST_CASE("Registry entity lifecycle: create, destroy, recycle with generation bump", "[ecs]") {
    Registry registry;

    Entity e0 = registry.create();
    Entity e1 = registry.create();
    Entity e2 = registry.create();

    CHECK(e0.index == 0);
    CHECK(e1.index == 1);
    CHECK(e2.index == 2);
    CHECK(e0.generation == 0);

    CHECK(registry.valid(e0));
    CHECK(registry.valid(e1));
    CHECK(registry.valid(e2));

    registry.destroy(e1);
    CHECK_FALSE(registry.valid(e1));
    CHECK(registry.valid(e0));
    CHECK(registry.valid(e2));

    // Recycling: the next create() reuses index 1, with generation bumped.
    Entity recycled = registry.create();
    CHECK(recycled.index == 1);
    CHECK(recycled.generation == 1);
    CHECK(registry.valid(recycled));

    // The stale handle (old e1, generation 0) must not be considered
    // valid even though its index was reused.
    CHECK_FALSE(registry.valid(e1));
}

TEST_CASE("Registry stale-handle detection after index recycling into a new entity", "[ecs]") {
    Registry registry;

    Entity a = registry.create();
    registry.emplace<int>(a, 7);

    registry.destroy(a);

    Entity b = registry.create();
    REQUIRE(b.index == a.index);
    REQUIRE(b.generation != a.generation);

    // Old handle 'a' is stale: not valid, and must not alias 'b's data.
    CHECK_FALSE(registry.valid(a));
    CHECK(registry.valid(b));
    CHECK_FALSE(registry.has<int>(b)); // destroy() cleared the component too.
}

TEST_CASE("Registry component attach/detach touches only its own pool", "[ecs]") {
    Registry registry;

    Entity e1 = registry.create();
    Entity e2 = registry.create();
    Entity e3 = registry.create();
    Entity e4 = registry.create();

    // Component A -> {1, 2, 3}; component B -> {2, 3, 4}, interleaved.
    registry.emplace<int>(e1, 100);
    registry.emplace<std::string>(e2, "b2");
    registry.emplace<int>(e2, 200);
    registry.emplace<std::string>(e3, "b3");
    registry.emplace<int>(e3, 300);
    registry.emplace<std::string>(e4, "b4");

    auto& pool_a = registry.pool_for<int>();
    auto& pool_b = registry.pool_for<std::string>();
    CHECK(pool_a.size() == 3);
    CHECK(pool_b.size() == 3);

    // Detach e2's A component; verify B's pool is untouched (size and
    // contents), inspecting directly rather than only via has<T>().
    registry.remove<int>(e2);

    CHECK(pool_a.size() == 2);
    CHECK_FALSE(registry.has<int>(e2));
    CHECK(registry.has<int>(e1));
    CHECK(registry.has<int>(e3));

    CHECK(pool_b.size() == 3);
    CHECK(registry.has<std::string>(e2));
    CHECK(registry.get<std::string>(e2) == "b2");
    CHECK(registry.get<std::string>(e3) == "b3");
    CHECK(registry.get<std::string>(e4) == "b4");
}

TEST_CASE("Registry has/get/emplace basic correctness", "[ecs]") {
    Registry registry;
    Entity e = registry.create();

    CHECK_FALSE(registry.has<double>(e));

    registry.emplace<double>(e, 3.5);
    CHECK(registry.has<double>(e));
    CHECK(registry.get<double>(e) == 3.5);

    registry.emplace<double>(e, 9.0); // overwrite
    CHECK(registry.get<double>(e) == 9.0);

    registry.remove<double>(e);
    CHECK_FALSE(registry.has<double>(e));
}
