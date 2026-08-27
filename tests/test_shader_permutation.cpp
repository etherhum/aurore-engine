#include <aurore/shader_system/permutation.hpp>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>

using namespace aurore::shader_system;

TEST_CASE("enumerate_permutations with zero keys yields one empty combination",
          "[shader_system][permutation]") {
    const std::vector<PermutationKey> keys;
    const auto combos = enumerate_permutations(keys);

    REQUIRE(combos.size() == 1);
    CHECK(combos[0].defines.empty());
    CHECK(combos[0].suffix().empty());
}

TEST_CASE("enumerate_permutations with one key yields one combination per value, in order",
          "[shader_system][permutation]") {
    const std::vector<PermutationKey> keys{
        {.name = "USE_ALPHA_TEST", .values = {"0", "1"}},
    };
    const auto combos = enumerate_permutations(keys);

    REQUIRE(combos.size() == 2);

    REQUIRE(combos[0].defines.size() == 1);
    CHECK(combos[0].defines[0].first == "USE_ALPHA_TEST");
    CHECK(combos[0].defines[0].second == "0");
    CHECK(combos[0].suffix() == "USE_ALPHA_TEST=0");

    REQUIRE(combos[1].defines.size() == 1);
    CHECK(combos[1].defines[0].first == "USE_ALPHA_TEST");
    CHECK(combos[1].defines[0].second == "1");
    CHECK(combos[1].suffix() == "USE_ALPHA_TEST=1");
}

TEST_CASE("enumerate_permutations with multiple keys yields the full cartesian product",
          "[shader_system][permutation]") {
    const std::vector<PermutationKey> keys{
        {.name = "USE_ALPHA_TEST", .values = {"0", "1"}},
        {.name = "LIGHT_COUNT", .values = {"1", "2", "4"}},
    };
    const auto combos = enumerate_permutations(keys);

    // 2 * 3 = 6 combinations, deterministic order: outer loop over the
    // first key's values, inner loop over the second key's values.
    REQUIRE(combos.size() == 6);

    std::vector<std::string> suffixes;
    suffixes.reserve(combos.size());
    for (const auto& combo : combos) {
        suffixes.push_back(combo.suffix());
    }

    const std::vector<std::string> expected{
        "USE_ALPHA_TEST=0,LIGHT_COUNT=1", "USE_ALPHA_TEST=0,LIGHT_COUNT=2",
        "USE_ALPHA_TEST=0,LIGHT_COUNT=4", "USE_ALPHA_TEST=1,LIGHT_COUNT=1",
        "USE_ALPHA_TEST=1,LIGHT_COUNT=2", "USE_ALPHA_TEST=1,LIGHT_COUNT=4",
    };
    CHECK(suffixes == expected);

    // All combinations must be unique.
    std::vector<std::string> sorted_suffixes = suffixes;
    std::ranges::sort(sorted_suffixes);
    CHECK(std::ranges::adjacent_find(sorted_suffixes) == sorted_suffixes.end());
}

TEST_CASE("enumerate_permutations rejects a key with no declared values",
          "[shader_system][permutation]") {
    const std::vector<PermutationKey> keys{
        {.name = "EMPTY_KEY", .values = {}},
    };
    CHECK_THROWS_AS(enumerate_permutations(keys), std::invalid_argument);
}
