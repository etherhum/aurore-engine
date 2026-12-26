#include <aurore/rhi/command_list.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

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

TEST_CASE("the list of GPU times is steady while its passes come and go", "[editor][gpu_timing]") {
    using namespace aurore;
    using Passes = std::vector<rhi::GpuPassTiming>;
    constexpr std::uint32_t kFrames = editor::GpuTimingRows::kFrames;
    // The sky's light is built by other passes in each frame.
    const std::array<Passes, 2> frames = {Passes{{"GPU frame", 4.0},
                                                 {"Sky cube", 0.5},
                                                 {"Sky cube mip 1", 0.5},
                                                 {"Sky view", 0.25},
                                                 {"Scene HDR", 1.0},
                                                 {"Preview post", 9.0}},
                                          Passes{{"GPU frame", 6.0},
                                                 {"Sky specular 1 faces 2", 2.0},
                                                 {"Sky view", 0.25},
                                                 {"Cloud map", 0.5},
                                                 {"Scene HDR", 3.0}}};
    editor::GpuTimingRows rows;
    CHECK(rows.rows().empty());
    const auto run = [&](std::uint32_t count) {
        for (std::uint32_t i = 0; i < count; ++i) {
            rows.add_frame(frames[i % 2]);
        }
    };
    const auto shown = [&] {
        std::vector<std::pair<std::string, std::string>> texts;
        for (const rhi::GpuPassTiming& row : rows.rows()) {
            texts.emplace_back(row.name, editor::gpu_duration(row));
        }
        return texts;
    };
    using Texts = decltype(shown());

    run(1);
    const Texts first{{"GPU frame", "4.000"},
                      {"Sky light", "1.000"},
                      {"Sky view", "0.250"},
                      {"Scene HDR", "1.000"}};
    CHECK(shown() == first);
    for (std::uint32_t i = 1; i < kFrames - 1; ++i) {
        rows.add_frame(frames[i % 2]);
        CHECK(shown() == first);
    }
    rows.add_frame(frames[1]);
    const Texts mean{{"GPU frame", "5.000"},
                     {"Sky light", "1.500"},
                     {"Sky view", "0.250"},
                     {"Cloud map", "0.250"},
                     {"Scene HDR", "2.000"}};
    CHECK(shown() == mean);
    run(kFrames - 1);
    CHECK(shown() == mean);
    // A frame without the viewport does not count.
    rows.add_frame(Passes{{"Preview post", 1.0}});
    CHECK(shown() == mean);

    // A pass that stopped leaves the list, and one without a time says so.
    rows.add_frame(frames[1]);
    for (std::uint32_t i = 0; i < kFrames; ++i) {
        rows.add_frame(Passes{{"GPU frame", 1.0}, {"Post", std::nullopt}});
    }
    CHECK(shown() == Texts{{"GPU frame", "1.000"}, {"Post", "n/a"}});
}
