#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>

#include <catch2/catch_test_macros.hpp>

#include "../editor/command_registry.hpp"
#include "../editor/menu_bar.hpp"
#include "../editor/session_commands.hpp"
#include "fake_rhi.hpp"
#include "project_test_support.hpp"

TEST_CASE("capture_view only publishes a successfully written submitted image",
          "[editor][commands][capture]") {
    using namespace aurore::editor;
    aurore::test::TempDir dir{"aurore_capture_"};
    const auto path = dir.root / "view.png";
    const nlohmann::json args = {{"path", aurore::core::to_utf8(path)}};
    CommandRegistry commands;
    int reads = 0;
    std::optional<CapturedView> frame;
    register_capture_command(commands, [&] {
        ++reads;
        return frame;
    });
    CHECK(commands.run("capture_view").status == CommandStatus::InvalidArguments);
    CHECK_FALSE(commands.run("capture_view", {{"path", 1}}).ok());
    CHECK_FALSE(commands.run("capture_view", {{"path", ""}}).ok());
    CHECK_FALSE(commands.run("capture_view", {{"path", "file.txt"}}).ok());
    CHECK_FALSE(commands.run("capture_view", {{"path", std::string("x\0.png", 6)}}).ok());
    CHECK(reads == 0);
    CHECK(commands.run("capture_view", args).status == CommandStatus::Failed);
    CHECK_FALSE(std::filesystem::exists(path));
    frame = CapturedView{{2, 1}, {255, 0, 0, 255, 0, 0, 255, 255}};
    const auto result = commands.run("capture_view", args);
    REQUIRE(result.ok());
    CHECK(result.data.at("path") == args.at("path"));
    CHECK(result.data.at("width") == 2);
    CHECK(result.data.at("height") == 1);
    CHECK(std::filesystem::file_size(path) > 0);
    CHECK(commands.run("capture_view", args).status == CommandStatus::Failed);
}

TEST_CASE("Session commands probe a frame and page through the editor log", "[editor][commands]") {
    aurore::editor::CommandRegistry commands;
    aurore::test::NullDevice device;
    device.frame_count = 3;
    device.budget = {.usage_bytes = 12, .budget_bytes = 100};
    const aurore::render_graph::TransientPool transients(device);
    aurore::editor::register_session_commands(commands, device, transients);
    const auto before = aurore::core::Log::last_sequence();
    const auto probe = commands.run("editor.frame");
    REQUIRE(probe.ok());
    CHECK(probe.data.at("frames_in_flight") == 3);
    CHECK(probe.data.at("capabilities").at("backend") == "fake");
    CHECK(probe.data.at("capabilities").at("storage_buffer_offset_alignment") == 256);
    CHECK(probe.data.at("memory_budget").at("budget_bytes") == 100);
    CHECK(probe.data.at("transient_memory") ==
          nlohmann::json{{"mode", "aliased"}, {"requested_bytes", 0}, {"allocated_bytes", 0}});
    device.budget.usage_bytes = 31;
    CHECK(commands.run("editor.frame").data.at("memory_budget").at("usage_bytes") == 31);
    CHECK(aurore::core::Log::last_sequence() == before);
    AURORE_LOG_INFO("SessionTest", "first");
    AURORE_LOG_INFO("SessionTest", "second");
    const auto first = commands.run("editor.logs", {{"after", before}, {"limit", 1}});
    REQUIRE(first.ok());
    REQUIRE(first.data.at("lines").size() == 1);
    CHECK(first.data.at("lines").at(0).at("message") == "first");
    const auto next = commands.run("editor.logs", {{"after", first.data.at("cursor")}});
    REQUIRE(next.ok());
    REQUIRE(next.data.at("lines").size() == 1);
    CHECK(next.data.at("lines").at(0).at("message") == "second");
    CHECK(commands.run("editor.logs").data.at("cursor") == aurore::core::Log::last_sequence());
    CHECK_FALSE(commands.run("editor.logs", {{"limit", 0}}).ok());
    CHECK_FALSE(commands.run("editor.logs", {{"limit", 257}}).ok());
    CHECK_FALSE(commands.run("editor.logs", {{"after", -1}}).ok());
}
