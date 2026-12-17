#include <aurore/materials/material_instance.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstring>
#include <vector>

#include "fake_rhi.hpp"

using namespace aurore::materials;
using namespace aurore::rhi;

namespace {

// Observes the material_* calls MaterialInstance makes; every other Device call is the shared
// no-op (KI-0001: no Vulkan device in CI).
class FakeDevice final : public aurore::test::FakeDeviceBase {
public:
    std::uint32_t create_material(const void* data, std::size_t size) override {
        const std::uint32_t slot = next_slot_++;
        write(slot, data, size);
        create_calls.push_back(slot);
        return slot;
    }

    void update_material(std::uint32_t material_index, const void* data,
                         std::size_t size) override {
        write(material_index, data, size);
        update_calls.push_back(material_index);
    }

    void destroy_material(std::uint32_t material_index) override {
        destroy_calls.push_back(material_index);
    }

    // Test observation hooks.
    std::vector<std::uint32_t> create_calls;
    std::vector<std::uint32_t> update_calls;
    std::vector<std::uint32_t> destroy_calls;
    std::vector<std::vector<std::byte>> written_data;

private:
    void write(std::uint32_t slot, const void* data, std::size_t size) {
        if (written_data.size() <= slot) {
            written_data.resize(slot + 1);
        }
        written_data[slot].assign(static_cast<const std::byte*>(data),
                                  static_cast<const std::byte*>(data) + size);
    }

    std::uint32_t next_slot_ = 0;
};

} // namespace

TEST_CASE("MaterialInstance allocates a slot on construction and frees it on destruction",
          "[materials]") {
    FakeDevice device;
    {
        MaterialInstance material(device, PipelineHandle{.id = 1}, MaterialParams{});
        CHECK(material.material_index() == 0);
        CHECK(device.create_calls == std::vector<std::uint32_t>{0});
        CHECK(device.destroy_calls.empty());
    }
    CHECK(device.destroy_calls == std::vector<std::uint32_t>{0});
}

TEST_CASE("MaterialInstance::set_params overwrites the same slot without reallocating",
          "[materials]") {
    FakeDevice device;
    MaterialParams params{};
    params.roughness = 0.25F;
    MaterialInstance material(device, PipelineHandle{.id = 1}, params);

    MaterialParams updated = params;
    updated.roughness = 0.75F;
    material.set_params(updated);

    CHECK(material.params().roughness == 0.75F);
    CHECK(material.material_index() == 0);
    CHECK(device.create_calls.size() == 1);
    CHECK(device.update_calls == std::vector<std::uint32_t>{0});

    MaterialParams round_tripped{};
    std::memcpy(&round_tripped, device.written_data[0].data(), sizeof(round_tripped));
    CHECK(round_tripped.roughness == 0.75F);
}

TEST_CASE("MaterialInstance move transfers ownership without double-destroying", "[materials]") {
    FakeDevice device;
    {
        MaterialInstance first(device, PipelineHandle{.id = 1}, MaterialParams{});
        MaterialInstance second(std::move(first));
        CHECK(second.material_index() == 0);
    }
    // Only one destroy_material call, from `second` — the moved-from
    // `first` must not also schedule a destroy.
    CHECK(device.destroy_calls == std::vector<std::uint32_t>{0});
}

TEST_CASE("Distinct MaterialInstances get distinct material_index values", "[materials]") {
    FakeDevice device;
    MaterialInstance a(device, PipelineHandle{.id = 1}, MaterialParams{});
    MaterialInstance b(device, PipelineHandle{.id = 1}, MaterialParams{});
    CHECK(a.material_index() != b.material_index());
}
