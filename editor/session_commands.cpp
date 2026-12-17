#include "session_commands.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>

#include <cstdint>
#include <utility>

#include "command_registry.hpp"
#include "menu_bar.hpp"
#include "view_png.hpp"

namespace aurore::editor {
namespace {

using nlohmann::json;

CommandResult logs(const json& arguments) {
    constexpr std::size_t kMaxLines = 256;
    const auto newest = core::Log::last_sequence();
    const auto start = newest > kMaxLines ? newest - kMaxLines : 0;
    if ((arguments.contains("after") && arguments.at("after") < 0) ||
        (arguments.contains("limit") &&
         (arguments.at("limit") < 1 || arguments.at("limit") > kMaxLines))) {
        return CommandResult::invalid_arguments("Expected after >= 0 and limit in [1,256]");
    }
    const auto limit = arguments.value("limit", kMaxLines);
    const auto after = arguments.value("after", start);
    auto lines = json::array();
    auto cursor = after;
    for (const auto& line : core::Log::lines_after(after, limit)) {
        lines.push_back({{"sequence", line.sequence},
                         {"level", line.level},
                         {"category", line.category},
                         {"message", line.message}});
        cursor = line.sequence;
    }
    return CommandResult::success({}, {{"lines", std::move(lines)}, {"cursor", cursor}});
}

} // namespace

void register_session_commands(CommandRegistry& commands) {
    commands.add(Command{
        .spec = {.name = "editor.frame",
                 .label = "Frame",
                 .description =
                     "Read the frame number in the automation reply without editing the scene.",
                 .arguments = {}},
        .disabled_reason = {},
        .execute = [](const json&) { return CommandResult::success(); },
    });
    commands.add(Command{
        .spec = {.name = "editor.logs",
                 .label = "Log lines",
                 .description = "Read recent log lines in sequence order.",
                 .arguments = {{.name = "after",
                                .type = ArgumentType::Integer,
                                .required = false,
                                .description =
                                    "Exclusive sequence cursor. Defaults to the last 256 lines."},
                               {.name = "limit",
                                .type = ArgumentType::Integer,
                                .required = false,
                                .description = "Maximum lines to return, from 1 to 256."}}},
        .disabled_reason = {},
        .execute = logs,
    });
}

void register_capture_command(CommandRegistry& commands, CaptureView capture) {
    commands.add(Command{
        .spec = {.name = "capture_view",
                 .label = "Capture viewport",
                 .description = "Capture the rendered viewport at target resolution as a PNG.",
                 .arguments = {{.name = "path",
                                .type = ArgumentType::Path,
                                .required = true,
                                .description = "New PNG file in an existing directory."}}},
        .disabled_reason = {},
        .execute =
            [capture = std::move(capture)](const json& args) {
                const auto& text = args.at("path").get_ref<const std::string&>();
                const auto path = core::path_from_utf8(text);
                if (!valid_view_png_path(path)) {
                    return CommandResult::invalid_arguments("Expected a .png output path");
                }
                const auto view = capture();
                if (!view) {
                    return CommandResult::failed(
                        "No submitted viewport image available for readback");
                }
                const auto [width, height] = view->size;
                write_view_png(path, width, height, view->rgba);
                return CommandResult::success(
                    {}, {{"path", text}, {"width", width}, {"height", height}});
            },
    });
}

} // namespace aurore::editor
