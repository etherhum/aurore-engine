#include <aurore/ecs/entity.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <type_traits>

using namespace aurore::ecs;

TEST_CASE("Entity default construction", "[ecs]") {
    Entity e{};
    CHECK(e.index == 0);
    CHECK(e.generation == 0);
}

TEST_CASE("Entity kNullEntity sentinel", "[ecs]") {
    CHECK(kNullEntity.index == 0xFFFFFFFFu);
    CHECK(kNullEntity.generation == 0);

    // A freshly-default-constructed Entity (index 0) is not the null
    // sentinel - only the specific sentinel index/generation pair is.
    Entity default_entity{};
    CHECK_FALSE(default_entity == kNullEntity);
}

TEST_CASE("Entity equality/inequality", "[ecs]") {
    Entity a{.index = 3, .generation = 1};
    Entity b{.index = 3, .generation = 1};
    Entity c{.index = 3, .generation = 2};
    Entity d{.index = 4, .generation = 1};

    CHECK(a == b);
    CHECK_FALSE(a == c);
    CHECK_FALSE(a == d);
    CHECK_FALSE(c == d);
}

TEST_CASE("Entity size/layout sanity", "[ecs]") {
    // Packed index + generation, both std::uint32_t - no hidden padding
    // beyond the two 4-byte fields, trivially copyable (mirrors
    // aurore::rhi::Handle<Tag>'s conventions).
    STATIC_CHECK(sizeof(Entity) == sizeof(std::uint32_t) * 2);
    STATIC_CHECK(std::is_trivially_copyable_v<Entity>);
    STATIC_CHECK(std::is_standard_layout_v<Entity>);
}
