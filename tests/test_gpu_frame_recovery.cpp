// Hidden: it needs a real Vulkan GPU and the validation layers, which CI does not have (KI-0001).
// Run it with `aurore_tests "[gpu]"`.

#include <aurore/platform/window.hpp>
#include <aurore/rhi/device.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <vector>

#include "log_capture.hpp"

using namespace aurore;

namespace {

constexpr std::array<float, 4> kRed{1.0F, 0.0F, 0.0F, 1.0F};
constexpr std::array<float, 4> kGreen{0.0F, 1.0F, 0.0F, 1.0F};

// Clears `image` (resting in ShaderReadOnly, or new) and returns it to ShaderReadOnly.
void clear_image(rhi::CommandList& cmd, rhi::ImageHandle image, rhi::ResourceState before,
                 const std::array<float, 4>& color) {
    cmd.transition_image(image, before, rhi::ResourceState::ColorAttachmentWrite);
    cmd.begin_offscreen_rendering({.color_image = image, .clear_color = color});
    cmd.end_rendering();
    cmd.transition_image(image, rhi::ResourceState::ColorAttachmentWrite,
                         rhi::ResourceState::ShaderReadOnly);
}

} // namespace

TEST_CASE("a frame whose recording throws is dropped and the next frames complete",
          "[.][gpu][rhi]") {
    const test::LogCapture validation("VulkanValidation");
    const test::LogCapture rhi_log("RHI");
    platform::InputSystem input;
    const std::unique_ptr<platform::Window> window =
        platform::Window::create({.width = 320, .height = 180, .hidden = true}, input);
    {
        const std::unique_ptr<rhi::Device> device =
            rhi::Device::create({.window = window->native_window(),
                                 .width = window->pixel_size().width,
                                 .height = window->pixel_size().height,
                                 .enable_validation = true});
        const rhi::ImageHandle image = device->create_image(
            {.width = 4,
             .height = 4,
             .format = rhi::Format::R8G8B8A8_SRGB,
             .usage = rhi::ImageUsage::ColorAttachment | rhi::ImageUsage::Sampled |
                      rhi::ImageUsage::TransferSrc});
        const auto pixel = [&]() -> std::vector<std::uint8_t> {
            return device->read_image_rgba8_sync(image, 0, 0, 1, 1).value_or({});
        };
        const std::vector<std::uint8_t> red{255, 0, 0, 255};
        const std::vector<std::uint8_t> green{0, 255, 0, 255};
        const rhi::BufferHandle buffer = device->create_buffer(
            {.size = sizeof(int),
             .usage = rhi::BufferUsage::StorageBuffer | rhi::BufferUsage::TransferDst,
             .memory = rhi::MemoryUsage::GpuOnly});

        REQUIRE(device->render_frame([&](rhi::CommandList& cmd) {
            clear_image(cmd, image, rhi::ResourceState::Undefined, kGreen);
        }));
        REQUIRE(pixel() == green);

        const std::array<std::function<void(rhi::CommandList&)>, 3> failures{
            [](rhi::CommandList&) { throw std::runtime_error("injected"); },
            // Inside an open rendering pass and two open labels.
            [](rhi::CommandList& cmd) {
                const rhi::ScopedLabel outer(cmd, "Outer");
                const std::array<float, 4> black{};
                cmd.begin_rendering(black.data());
                const rhi::ScopedLabel inner(cmd, "Inner");
                throw std::runtime_error("injected");
            },
            // After complete work that must not run either.
            [&](rhi::CommandList& cmd) {
                clear_image(cmd, image, rhi::ResourceState::ShaderReadOnly, kRed);
                throw std::runtime_error("injected");
            },
        };
        // Every failure twice in a row, so both frame slots fail, then every slot renders again.
        for (const auto& failure : failures) {
            for (int repeat = 0; repeat < 2; ++repeat) {
                // An upload that the minimal frame is ordered after.
                device->upload_buffer_data(buffer, 0, &repeat, sizeof(repeat));
                CHECK_THROWS_MATCHES(device->render_frame(failure), std::runtime_error,
                                     Catch::Matchers::Message("injected"));
            }
            CHECK(pixel() == green);
            for (std::uint32_t i = 0; i < 2 * device->frames_in_flight(); ++i) {
                CHECK(device->render_frame([&](rhi::CommandList& cmd) {
                    const rhi::ScopedLabel label(cmd, "Clear");
                    clear_image(cmd, image, rhi::ResourceState::ShaderReadOnly,
                                i % 2 == 0 ? kRed : kGreen);
                }));
                CHECK(pixel() == (i % 2 == 0 ? red : green));
            }
        }

        rhi::GraphicsPipelineDesc graphics{};
        graphics.push_constant_size = device->capabilities().max_push_constant_size + 4;
        CHECK_THROWS_AS(device->create_graphics_pipeline(graphics), std::invalid_argument);
        rhi::ComputePipelineDesc compute{};
        compute.push_constant_size = graphics.push_constant_size;
        CHECK_THROWS_AS(device->create_compute_pipeline(compute), std::invalid_argument);
        device->destroy_buffer(buffer);
        device->destroy_image(image);
        device->wait_idle();
    }
    CHECK(rhi_log.count("validation=true") == 1);
    CHECK(validation.count("[error]") == 0);
    CHECK(validation.count("[warning]") == 0);
}
