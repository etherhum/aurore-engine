#include <aurore/ecs/registry.hpp>
#include <aurore/ecs/view.hpp>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <set>
#include <string>
#include <type_traits>
#include <vector>

using namespace aurore::ecs;

namespace {
struct A {
    int value = 0;
};
struct B {
    int value = 0;
};
struct C {
    int value = 0;
};
} // namespace

TEST_CASE("View<A,B> yields exactly the entities that have both", "[ecs]") {
    Registry registry;

    Entity has_a_only = registry.create();
    registry.emplace<A>(has_a_only, 1);

    Entity has_ab = registry.create();
    registry.emplace<A>(has_ab, 2);
    registry.emplace<B>(has_ab, 20);

    Entity has_bc = registry.create();
    registry.emplace<B>(has_bc, 30);
    registry.emplace<C>(has_bc, 300);

    Entity has_abc = registry.create();
    registry.emplace<A>(has_abc, 4);
    registry.emplace<B>(has_abc, 40);
    registry.emplace<C>(has_abc, 400);

    std::set<std::uint32_t> seen;
    for (auto [entity, a, b] : View<A, B>(registry)) {
        seen.insert(entity.index);
        // Sanity: the yielded references are the right component data.
        CHECK(a.value >= 0);
        CHECK(b.value >= 0);
    }

    CHECK(seen == std::set<std::uint32_t>{has_ab.index, has_abc.index});
}

TEST_CASE("View<A,B,C> 3-component query yields exact intersection", "[ecs]") {
    Registry registry;

    Entity e_a = registry.create();
    registry.emplace<A>(e_a, 1);

    Entity e_ab = registry.create();
    registry.emplace<A>(e_ab, 2);
    registry.emplace<B>(e_ab, 20);

    Entity e_bc = registry.create();
    registry.emplace<B>(e_bc, 30);
    registry.emplace<C>(e_bc, 300);

    Entity e_abc_1 = registry.create();
    registry.emplace<A>(e_abc_1, 4);
    registry.emplace<B>(e_abc_1, 40);
    registry.emplace<C>(e_abc_1, 400);

    Entity e_abc_2 = registry.create();
    registry.emplace<A>(e_abc_2, 5);
    registry.emplace<B>(e_abc_2, 50);
    registry.emplace<C>(e_abc_2, 500);

    std::set<std::uint32_t> seen;
    for (auto [entity, a, b, c] : View<A, B, C>(registry)) {
        seen.insert(entity.index);
    }

    CHECK(seen == std::set<std::uint32_t>{e_abc_1.index, e_abc_2.index});
}

TEST_CASE("View over non-overlapping component sets yields nothing", "[ecs]") {
    Registry registry;

    Entity e1 = registry.create();
    registry.emplace<A>(e1, 1);

    Entity e2 = registry.create();
    registry.emplace<B>(e2, 2);

    std::size_t count = 0;
    for (auto [entity, a, b] : View<A, B>(registry)) {
        (void)entity;
        (void)a;
        (void)b;
        ++count;
    }
    CHECK(count == 0);
}

TEST_CASE("View can mutate component data through yielded references", "[ecs]") {
    Registry registry;

    Entity e = registry.create();
    registry.emplace<A>(e, 1);
    registry.emplace<B>(e, 2);

    for (auto [entity, a, b] : View<A, B>(registry)) {
        (void)entity;
        a.value = 100;
        b.value = 200;
    }

    CHECK(registry.get<A>(e).value == 100);
    CHECK(registry.get<B>(e).value == 200);
}

TEST_CASE("Const queries tolerate gaps between component pools in different registries", "[ecs]") {
    Registry other;
    other.emplace<B>(other.create(), 42);

    Registry registry;
    const Entity entity = registry.create();
    registry.emplace<A>(entity, 7);
    registry.emplace<C>(entity, 9);
    const Registry& read = registry;

    CHECK_FALSE(read.has<B>(entity));
    const ConstView<A, B, C> missing(read);
    CHECK(missing.begin() == missing.end());
    const View<B> writable(registry);
    CHECK(writable.begin() == writable.end());
    CHECK(read.has<A>(entity));
    static_assert(std::is_same_v<decltype(read.get<A>(entity)), const A&>);

    const ConstView<A, C> view(read);
    REQUIRE(view.begin() != view.end());
    auto [found, a, c] = *view.begin();
    static_assert(std::is_same_v<decltype(a), const A&>);
    static_assert(std::is_same_v<decltype(c), const C&>);
    CHECK(found == entity);
    CHECK(&a == &read.get<A>(entity));
    CHECK(c.value == 9);
    registry.destroy(entity);
    CHECK_FALSE(read.has<A>(entity));
}

TEST_CASE("View follows the smallest pool through gaps and reconstructed generations", "[ecs]") {
    Registry registry;
    const Entity stale = registry.create();
    registry.destroy(stale);
    const Entity first = registry.create();
    const Entity second = registry.create();
    const Entity skip = registry.create();
    for (const Entity entity : {first, second, registry.create(), registry.create()}) {
        registry.emplace<A>(entity);
    }
    for (const Entity entity : {second, skip, first}) {
        registry.emplace<B>(entity);
    }
    const View<A, B> view(registry);
    // Adding unrelated component types must leave the cached pool addresses valid.
    registry.emplace<C>(first);
    std::vector<Entity> seen;
    for (auto [entity, a, b] : view) {
        seen.push_back(entity);
        CHECK(&a == &registry.get<A>(entity));
        CHECK(&b == &registry.get<B>(entity));
    }
    CHECK(seen == std::vector<Entity>{second, first});
}
