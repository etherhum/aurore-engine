#include <aurore/materials/material_instance.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstring>
#include <vector>

using namespace aurore::materials;
using namespace aurore::rhi;

namespace {

// GPU-independent fake Device (spec 0006 T006, consistent with
// docs/known-issues.md KI-0001 — no real Vulkan device available in
// CI). Only the material_* methods are exercised by these tests; every
// other Device method is a harmless no-op/default return, since
// MaterialInstance never calls them.
class FakeDevice final : public Device {
public:
    void wait_idle() override {}
    void resize_swapchain(int, int) override {}

    BufferHandle create_buffer(const BufferDesc&) override {
        return {};
    }
    void destroy_buffer(BufferHandle) override {}

    ImageHandle create_image(const ImageDesc&) override {
        return {};
    }
    void destroy_image(ImageHandle) override {}

    std::optional<std::array<std::uint32_t, 2>>
    read_image_pixel_uint2_sync(ImageHandle, std::uint32_t, std::uint32_t) override {
        return std::nullopt;
    }

    std::optional<std::vector<std::uint8_t>> read_image_rgba8_sync(ImageHandle, std::uint32_t,
                                                                   std::uint32_t, std::uint32_t,
                                                                   std::uint32_t) override {
        return std::nullopt;
    }

    PipelineHandle create_graphics_pipeline(const GraphicsPipelineDesc&) override {
        return {};
    }
    PipelineHandle create_compute_pipeline(const ComputePipelineDesc&) override {
        return {};
    }
    void destroy_pipeline(PipelineHandle) override {}

    void upload_buffer_data(BufferHandle, std::size_t, const void*, std::size_t) override {}

    Texture create_texture_from_file(const std::filesystem::path&) override {
        return {};
    }
    [[nodiscard]] Texture create_texture(const TextureDesc&, std::span<const std::byte>) override {
        return {};
    }
    void destroy_texture(Texture) override {}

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
    [[nodiscard]] std::uint32_t free_texture_slots() const noexcept override {
        return 1024;
    }
    [[nodiscard]] std::uint32_t free_material_slots() const noexcept override {
        return 256;
    }

    void update_lights(const void*, std::uint32_t) override {}

    void bind_shadow_map_array(ImageHandle) override {}

    [[nodiscard]] ImageHandle shadow_map_image() const override {
        return ImageHandle{};
    }

    void update_shadow_cascades(const void*, std::uint32_t) override {}

    [[nodiscard]] ImageHandle create_sampled_image(const SampledImageDesc&,
                                                   std::span<const std::byte>) override {
        return {};
    }
    void bind_environment(ImageHandle, ImageHandle) override {}
    void update_environment(const void*, std::size_t) override {}
    void bind_environment_diffuse(BufferHandle, std::size_t) override {}
    void bind_atmosphere(const AtmosphereImages&) override {}
    void update_atmosphere(const void*, std::size_t) override {}
    void bind_fog(ImageHandle) override {}
    void update_fog(const void*, std::size_t) override {}
    void update_terrain(const void*, std::size_t) override {}
    void update_vegetation(const void*, std::size_t) override {}
    bool run_compute_job(const ComputeJobDesc&, const std::function<void(CommandList&)>&) override {
        return false;
    }

    bool render_frame(const std::function<void(CommandList&)>&) override {
        return false;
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
