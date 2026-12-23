// A real window of the Metal backend, on screen for a few seconds. Hidden: it needs a user session
// and a GPU with Metal 4. Run it with `aurore_tests "[gui]"`.

#include <aurore/core/logging.hpp>
#include <aurore/platform/window.hpp>
#include <aurore/rhi/device.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <memory>
#include <thread>

#include "log_capture.hpp"
#include "mac_window_driver.hpp"

using namespace aurore;

TEST_CASE("a window clears to a color through resize, minimize, a new scale and close",
          "[.][gui][rhi]") {
    const test::LogCapture validation(rhi::kValidationLogCategory);
    platform::InputSystem input;
    const auto window = platform::Window::create(
        {.width = 640, .height = 400, .title = "Aurore - Metal clear"}, input);
    void* const native = window->native_window().window;
    CHECK(test::metal_views(native) == 0);
    {
        const auto device = rhi::Device::create({.window = window->native_window(),
                                                 .width = window->pixel_size().width,
                                                 .height = window->pixel_size().height,
                                                 .enable_validation = true});
        CHECK(test::metal_views(native) == 1);
        platform::Extent size = window->pixel_size();
        std::array<float, 4> color{};
        std::array<int, 2> drawn_at{size.width, size.height};
        // Runs the application loop until `done`, or 5 s. Returns the number of frames shown.
        const auto run = [&](const auto& done) {
            const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            int shown = 0;
            while (!done(shown)) {
                if (std::chrono::steady_clock::now() > end) {
                    FAIL_CHECK("the window did not reach the expected state in 5 s");
                    break;
                }
                window->pump_events();
                if (window->pixel_size() != size) {
                    size = window->pixel_size();
                    if (!size.empty()) {
                        drawn_at = {size.width, size.height};
                    }
                    device->resize_swapchain(size.width, size.height);
                }
                const bool drawn = device->render_frame([&](rhi::CommandList& cmd) {
                    cmd.begin_rendering(color.data());
                    cmd.end_rendering();
                });
                shown += drawn ? 1 : 0;
                if (!drawn) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(8));
                }
            }
            return shown;
        };
        // Shows one colour for half a second, then compares the screen with its sRGB value.
        const auto shows = [&](const std::array<float, 4>& linear,
                               const std::array<int, 3>& expected) {
            color = linear;
            CHECK(run([](int shown) { return shown >= 60; }) == 60);
            const auto actual = test::shown_color(native);
            REQUIRE(actual.has_value());
            for (std::size_t c = 0; c < expected.size(); ++c) {
                INFO("channel " << c << ": " << int{actual->at(c)} << ", not " << expected.at(c));
                CHECK(std::abs(int{actual->at(c)} - expected.at(c)) <= 3);
            }
            CHECK(test::drawable_size(native) == drawn_at);
        };
        const auto frames = [](int count) { return [count](int shown) { return shown >= count; }; };

        shows({1.0F, 0.25F, 0.0F, 1.0F}, {255, 137, 0}); // orange

        const platform::Extent before = size;
        test::set_window_size(native, 900, 500);
        run([&](int) { return size.width != before.width; });
        CHECK(size.width == before.width * 900 / 640);
        shows({0.0F, 0.5F, 0.0F, 1.0F}, {0, 188, 0}); // green

        // Every frame another size, as when a user drags an edge.
        for (int width = 900; width >= 500; width -= 20) {
            test::set_window_size(native, width, width / 2);
            run(frames(1));
        }
        CHECK(size.width == before.width * 500 / 640);

        test::minimize_window(native);
        run([&](int) { return size.empty(); });
        CHECK_FALSE(device->render_frame([](rhi::CommandList&) {}));
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        test::restore_window(native);
        run([&](int) { return !size.empty(); });
        shows({0.0F, 0.25F, 1.0F, 1.0F}, {0, 137, 255}); // blue

        // What a display of another scale changes: the pixels, not the window.
        const platform::Extent scaled{.width = size.width / 2, .height = size.height / 2};
        drawn_at = {scaled.width, scaled.height};
        device->resize_swapchain(scaled.width, scaled.height);
        shows({0.5F, 0.0F, 0.5F, 1.0F}, {188, 0, 188}); // violet
        device->resize_swapchain(size.width, size.height);
        CHECK(run(frames(30)) == 30);
    }
    // The device took its view back, and the window lives on.
    CHECK(test::metal_views(native) == 0);
    window->pump_events();
    CHECK_FALSE(window->should_close());
    CHECK(validation.count("[error]") == 0);
    CHECK(validation.count("[warning]") == 0);
}
