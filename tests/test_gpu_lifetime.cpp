// Resources destroyed early, on a real GPU and without a pipeline. Hidden (gpu_bench.hpp); run it
// with `aurore_gpu_tests "[gpu]"`.

#include <aurore/rhi/device.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>

#include "gpu_bench.hpp"

using namespace aurore;
using test::Bytes;

// Uploads between and inside frames, and resources destroyed while their upload is pending or
// executing.
TEST_CASE("resources destroyed with a pending upload outlive it", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        const test::GpuBench bench;
        rhi::Device& device = bench.device();
        // 4 MiB each: a round of ten is more than a backend stages at once.
        const rhi::TextureDesc desc{.width = 1024, .height = 1024, .generate_mips = true};
        const Bytes pixels(std::size_t{1024} * 1024 * 4, std::byte{0x40});
        const Bytes data(65536, std::byte{1});
        const std::uint32_t free_slots = device.free_texture_slots();
        const auto churn = [&](int count) {
            for (int i = 0; i < count; ++i) {
                const rhi::Texture texture = device.create_texture(desc, pixels);
                REQUIRE(texture.valid());
                const rhi::BufferHandle buffer = device.create_buffer(
                    {.size = data.size(),
                     .usage = rhi::BufferUsage::VertexBuffer | rhi::BufferUsage::TransferDst});
                device.upload_buffer_data(buffer, 0, data.data(), data.size());
                device.upload_buffer_data(buffer, 0, data.data(), data.size());
                device.destroy_buffer(buffer);
                device.destroy_texture(texture);
            }
        };
        churn(10);
        for (int frame = 0; frame < 8; ++frame) {
            REQUIRE(device.render_frame([&](rhi::CommandList&) { churn(frame % 3); }));
            churn(frame % 2);
        }
        churn(1);
        device.wait_idle(); // runs the pending uploads before the destructions
        CHECK(device.free_texture_slots() == free_slots);
        // The frames end with nothing pending: every slot is freed without an idle wait.
        churn(2);
        for (int frame = 0; frame < 6; ++frame) {
            REQUIRE(device.render_frame([](rhi::CommandList&) {}));
        }
        CHECK(device.free_texture_slots() == free_slots);
        churn(1); // the destructor runs these
    }
    log.check_clean();
}
