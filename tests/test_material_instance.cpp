#include <aurore/materials/material_instance.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <stdexcept>
#include <utility>

#include "material_slots.hpp"

using namespace aurore::materials;

TEST_CASE("MaterialInstance allocates a slot on construction and frees it on destruction",
          "[materials]") {
    MaterialTable table;
    {
        const MaterialInstance material(table, MaterialParams{});
        CHECK(material.material_index() == 0);
        CHECK(table.size() == 1);
    }
    CHECK(table.size() == 0);
}

TEST_CASE("MaterialInstance::set_params overwrites the same slot without reallocating",
          "[materials]") {
    MaterialTable table;
    MaterialParams params{};
    params.roughness = 0.25F;
    MaterialInstance material(table, params);

    params.roughness = 0.75F;
    material.set_params(params);

    CHECK(material.params().roughness == 0.75F);
    CHECK(material.material_index() == 0);
    REQUIRE(table.records().size() == 1);
    CHECK(table.records()[0].roughness == 0.75F);
}

TEST_CASE("MaterialInstance move transfers ownership without freeing the slot twice",
          "[materials]") {
    MaterialTable table;
    {
        MaterialInstance first(table, MaterialParams{});
        MaterialInstance second(std::move(first));
        CHECK(second.material_index() == 0);
        CHECK(table.size() == 1);

        // A moved-to material gives its own slot back.
        second = MaterialInstance(table, MaterialParams{});
        CHECK(second.material_index() == 1);
        CHECK(table.size() == 1);
    }
    CHECK(table.size() == 0);
    CHECK(table.free_count() == MaterialTable::kCapacity);
}

TEST_CASE("MaterialTable gives each material its own slot and reuses the last one freed",
          "[materials]") {
    const auto rough = [](float roughness) {
        MaterialParams params{};
        params.roughness = roughness;
        return params;
    };
    MaterialTable table;
    const std::uint32_t a = table.add(rough(0.1F));
    const std::uint32_t b = table.add(rough(0.2F));
    const std::uint32_t c = table.add(rough(0.3F));
    CHECK(a == 0);
    CHECK(b == 1);
    CHECK(c == 2);

    table.remove(a);
    table.remove(b);
    CHECK(table.size() == 1);
    CHECK(table.add(rough(0.4F)) == b);
    CHECK(table.add(rough(0.5F)) == a);
    CHECK(table.add(rough(0.6F)) == 3);
    REQUIRE(table.records().size() == 4);
    CHECK(table.records()[a].roughness == 0.5F);
    CHECK(table.records()[b].roughness == 0.4F);
    CHECK(table.records()[c].roughness == 0.3F);
}

TEST_CASE("a full MaterialTable refuses a material and keeps the ones it holds", "[materials]") {
    CHECK(MaterialTable::kCapacity == 1024);
    MaterialTable table;
    auto held = aurore::test::leave_free_slots(table, 0);
    CHECK(held.size() == MaterialTable::kCapacity);
    CHECK_THROWS_AS(MaterialInstance(table, MaterialParams{}), std::runtime_error);
    CHECK(table.size() == MaterialTable::kCapacity);

    held.pop_back();
    CHECK(table.free_count() == 1);
    CHECK_NOTHROW(held.emplace_back(table, MaterialParams{}));
    CHECK(table.free_count() == 0);
}
