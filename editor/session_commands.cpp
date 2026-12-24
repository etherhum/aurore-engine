#include "session_commands.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>
#include <aurore/rhi/device.hpp>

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

void register_session_commands(CommandRegistry& commands, const rhi::Device& device,
                               const render_graph::TransientPool& transients) {
    commands.add(Command{
        .spec = {.name = "editor.frame",
                 .label = "Frame",
                 .description =
                     "Read the frame number, device capabilities, device-local memory budget and "
                     "the transient memory of the last frame.",
                 .arguments = {}},
        .disabled_reason = {},
        .execute =
            [&device, &transients](const json&) {
                const auto& caps = device.capabilities();
                const auto budget = device.memory_budget();
                const auto transient = transients.last_frame_memory();
                return CommandResult::success(
                    {},
                    {{"frames_in_flight", device.frames_in_flight()},
                     {"capabilities",
                      {{"backend", caps.backend},
                       {"shader_format", rhi::shader_format_name(caps.shader_format)},
                       {"max_push_constant_size", caps.max_push_constant_size},
                       {"uniform_buffer_offset_alignment", caps.uniform_buffer_offset_alignment},
                       {"storage_buffer_offset_alignment", caps.storage_buffer_offset_alignment},
                       {"max_bindless_textures", caps.max_bindless_textures},
                       {"max_bindless_storage_buffers", caps.max_bindless_storage_buffers},
                       {"multi_draw_indirect", caps.multi_draw_indirect},
                       {"indirect_count", caps.indirect_count},
                       {"timestamps", caps.timestamps},
                       {"async_compute", caps.async_compute},
                       {"unified_memory", caps.unified_memory},
                       {"memory_budget", caps.memory_budget},
                       {"hardware_ray_tracing", caps.hardware_ray_tracing}}},
                     {"memory_budget",
                      {{"usage_bytes", budget.usage_bytes}, {"budget_bytes", budget.budget_bytes}}},
                     {"transient_memory",
                      {{"mode", render_graph::transient_mode_name(transients.mode())},
                       {"requested_bytes", transient.requested_bytes},
                       {"allocated_bytes", transient.allocated_bytes}}}});
            },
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

void register_quality_command(CommandRegistry& commands, std::function<QualityState()> state) {
    commands.add(Command{
        .spec = {.name = "view.quality",
                 .label = "Quality",
                 .description = "Read the quality level and, for every level, the device memory of "
                                "the shadow map and of the fog at the viewport's size.",
                 .arguments = {}},
        .disabled_reason = {},
        .execute =
            [state = std::move(state)](const json&) {
                const QualityState now = state();
                auto levels = json::object();
                for (const scene_renderer::QualityLevel level : scene_renderer::kQualityLevels) {
                    const auto profile = scene_renderer::quality_profile(level);
                    levels[scene_renderer::quality_level_name(level)] = {
                        {"shadow_map_bytes", scene_renderer::shadow_map_bytes(profile.shadows)},
                        {"fog_bytes",
                         scene_renderer::fog_volume_bytes(
                             profile.fog, static_cast<std::uint32_t>(now.render_size.width),
                             static_cast<std::uint32_t>(now.render_size.height))}};
                }
                return CommandResult::success(
                    {}, {{"level", scene_renderer::quality_level_name(now.level)},
                         {"width", now.render_size.width},
                         {"height", now.render_size.height},
                         {"levels", std::move(levels)}});
            },
    });
}

namespace {

void add_capture(CommandRegistry& commands, std::string name, std::string label,
                 std::string description, std::string unavailable, CaptureView capture) {
    commands.add(Command{
        .spec = {.name = std::move(name),
                 .label = std::move(label),
                 .description = std::move(description),
                 .arguments = {{.name = "path",
                                .type = ArgumentType::Path,
                                .required = true,
                                .description = "New PNG file in an existing directory."}}},
        .disabled_reason = {},
        .execute =
            [capture = std::move(capture), unavailable = std::move(unavailable)](const json& args) {
                const auto& text = args.at("path").get_ref<const std::string&>();
                const auto path = core::path_from_utf8(text);
                if (!valid_view_png_path(path)) {
                    return CommandResult::invalid_arguments("Expected a .png output path");
                }
                const auto view = capture();
                if (!view) {
                    return CommandResult::failed(unavailable);
                }
                const auto [width, height] = view->size;
                write_view_png(path, width, height, view->rgba);
                return CommandResult::success(
                    {}, {{"path", text}, {"width", width}, {"height", height}});
            },
    });
}

} // namespace

void register_capture_command(CommandRegistry& commands, CaptureView capture) {
    add_capture(commands, "capture_view", "Capture viewport",
                "Capture the rendered viewport at target resolution as a PNG.",
                "No submitted viewport image available for readback", std::move(capture));
}

void register_window_capture_command(CommandRegistry& commands, CaptureView capture) {
    add_capture(commands, "editor.capture", "Capture window",
                "Capture the whole editor window, with every panel, in display pixels as a PNG.",
                "The window's image is not available: nothing was drawn, or it exceeds 64 MiB",
                std::move(capture));
}

} // namespace aurore::editor
