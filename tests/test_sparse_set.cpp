#include <aurore/ecs/sparse_set.hpp>

#include <catch2/catch_test_macros.hpp>
#include <string>

using namespace aurore::ecs;

TEST_CASE("SparseSet basic emplace/contains/get", "[ecs]") {
    SparseSet<int> set;
    CHECK(set.empty());

    set.emplace(5, 42);
    CHECK(set.size() == 1);
    CHECK(set.contains(5));
    CHECK(set.get(5) == 42);
    CHECK_FALSE(set.contains(6));

    set.emplace(2, 7);
    CHECK(set.size() == 2);
    CHECK(set.get(2) == 7);
    CHECK(set.get(5) == 42);

    // Re-emplace overwrites in place, does not duplicate.
    set.emplace(5, 100);
    CHECK(set.size() == 2);
    CHECK(set.get(5) == 100);
}

TEST_CASE("SparseSet erase removes and reports correctly", "[ecs]") {
    SparseSet<int> set;
    set.emplace(1, 10);
    set.emplace(2, 20);
    set.emplace(3, 30);

    set.erase(2);
    CHECK_FALSE(set.contains(2));
    CHECK(set.contains(1));
    CHECK(set.contains(3));
    CHECK(set.size() == 2);

    // Erasing a non-present entity is a safe no-op.
    set.erase(2);
    CHECK(set.size() == 2);
}

TEST_CASE("SparseSet erase (swap-and-pop) doesn't disturb other entities' dense positions",
          "[ecs]") {
    SparseSet<std::string> set;
    set.emplace(10, "a");
    set.emplace(20, "b");
    set.emplace(30, "c");
    set.emplace(40, "d");

    // Erase a middle entry - the swap-and-pop moves the *last* dense
    // element (entity 40) into entity 20's slot. Verify every surviving
    // entity's value is untouched and still reachable via get(), i.e. the
    // sparse->dense remap for the moved element was updated correctly.
    set.erase(20);

    CHECK(set.size() == 3);
    CHECK_FALSE(set.contains(20));
    CHECK(set.contains(10));
    CHECK(set.contains(30));
    CHECK(set.contains(40));
    CHECK(set.get(10) == "a");
    CHECK(set.get(30) == "c");
    CHECK(set.get(40) == "d");

    // Dense arrays stay tightly packed (no holes) after the erase.
    CHECK(set.entities().size() == 3);
    CHECK(set.components().size() == 3);
}

TEST_CASE("SparseSet paging edge case: large entity index does not force unreasonable allocation",
          "[ecs]") {
    SparseSet<int> set;

    // An entity index far larger than any previously seen index must
    // only allocate the one page it falls into, not a huge contiguous
    // range up to it. We can't directly assert on internal memory here,
    // but we can assert this completes correctly and quickly, and that
    // small indices in a *different* page still work independently.
    constexpr std::uint32_t kLargeIndex = 10'000'000;
    set.emplace(kLargeIndex, 99);
    CHECK(set.contains(kLargeIndex));
    CHECK(set.get(kLargeIndex) == 99);
    CHECK_FALSE(set.contains(0));

    set.emplace(0, 1);
    CHECK(set.contains(0));
    CHECK(set.get(0) == 1);
    CHECK(set.get(kLargeIndex) == 99);
    CHECK(set.size() == 2);
}
