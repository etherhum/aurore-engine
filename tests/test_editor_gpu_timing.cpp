#include <aurore/rhi/command_list.hpp>

#include <catch2/catch_test_macros.hpp>
#include <string>

#include "../editor/gpu_timing.hpp"
#include "counting_device.hpp"

TEST_CASE("Renderer reports missing GPU times separately from measured zero",
          "[editor][gpu_timing]") {
    using namespace aurore;
    test::CountingDevice device;
    device.enable_frames(true);
    REQUIRE(device.render_frame(
        [](rhi::CommandList& cmd) { const rhi::ScopedLabel preview(cmd, "Preview post"); }));
    REQUIRE(device.gpu_timings().size() == 1);
    CHECK_FALSE(editor::show_gpu_pass(device.gpu_timings().front()));

    REQUIRE(device.render_frame([](rhi::CommandList& cmd) {
        std::string name = "Scene HDR";
        const rhi::ScopedLabel scene(cmd, name);
        name.clear();
    }));
    const auto timings = device.gpu_timings();
    REQUIRE(timings.size() == 1);
    CHECK(device.last_frame().labels_ended == 1);
    CHECK(timings.front().name == "Scene HDR");
    CHECK(editor::show_gpu_pass(timings.front()));
    CHECK(editor::gpu_duration(timings.front()) == "n/a");
    CHECK(editor::gpu_duration({"Post", 0.0}) == "0.000");
    CHECK(editor::gpu_duration({"Post", 0.0126}) == "0.013");
}
