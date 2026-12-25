#include "log_panel.hpp"

#include <aurore/core/logging.hpp>

#include <format>

#include "kit/widgets.hpp"

namespace aurore::editor {

namespace {

constexpr std::array<const char*, 3> kSeverities = {"All", "Warnings", "Errors"};
constexpr std::array<LogSeverity, 3> kLeast = {LogSeverity::Detail, LogSeverity::Warning,
                                               LogSeverity::Error};
constexpr float kSearchWidth = 260.0F;
constexpr std::array<kit::Column, 3> kColumns = {
    {{.name = "Level", .width = 70.0F}, {.name = "Source", .width = 110.0F}, {.name = "Message"}}};

kit::Color severity_color(LogSeverity severity) {
    const kit::Style& look = kit::style();
    switch (severity) {
    case LogSeverity::Detail:
        return look.text_muted;
    case LogSeverity::Info:
        break;
    case LogSeverity::Warning:
        return look.warning;
    case LogSeverity::Error:
        return look.bad;
    }
    return look.text;
}

void draw_line(const core::LogLine& line) {
    const kit::Color color = severity_color(log_severity(line.level));
    kit::text(line.level, color);
    kit::next_cell();
    kit::text_muted(line.category);
    kit::next_cell();
    kit::text_within(kit::available().x, line.message, color);
}

} // namespace

void LogPanel::draw(bool& open) {
    if (!open) {
        return;
    }
    const kit::Scope window =
        kit::window("Log", {.open = &open, .size = {.x = 900.0F, .y = 300.0F}});
    if (!window) {
        return;
    }
    if (core::Log::last_sequence() != view_.cursor()) {
        view_.add(core::Log::lines_after(view_.cursor()));
    }

    kit::choice("severity", kSeverities, severity_);
    kit::same_line();
    kit::next_width(kSearchWidth);
    kit::text_field("##log_search", search_, "Search");
    view_.set_filter(kLeast.at(severity_), search_.data());
    kit::same_line();
    if (kit::button("Clear")) {
        view_.clear();
    }
    kit::same_line();
    kit::text_muted(std::format("{} of {} lines", view_.shown(), view_.total()));

    if (const kit::Scope table = kit::table("##log", kColumns)) {
        kit::table_rows(view_.shown(), kit::line_height(),
                        [&](std::size_t row) { draw_line(view_.line(row)); });
        kit::follow_end();
    }
}

} // namespace aurore::editor
