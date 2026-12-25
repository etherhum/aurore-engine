#include "view_toolbar.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <utility>

#include "keymap.hpp"
#include "kit/icons.hpp"
#include "kit/menus.hpp"
#include "kit/widgets.hpp"

namespace aurore::editor {

namespace {

constexpr float kStepWidth = 90.0F;
// What the four Play buttons take with their names.
constexpr float kPlayWidth = 270.0F;

const char* play_icon(MenuCommand command) {
    switch (command) {
    case MenuCommand::Play:
        return kit::icon::kPlay;
    case MenuCommand::Pause:
        return kit::icon::kPause;
    case MenuCommand::Step:
        return kit::icon::kStep;
    default:
        return kit::icon::kStop;
    }
}

void gap() {
    kit::same_line();
    kit::space({.x = kit::line_height(), .y = 0.0F});
    kit::same_line();
}

// Its icon alone, with its name and keys as a tooltip.
bool icon_button(const char* id, const char* icon, MenuCommand command, const MenuState& state,
                 bool active) {
    const std::string tooltip = with_shortcut(menu_label(command), command);
    return kit::button(id, {.icon = icon,
                            .tooltip = tooltip.c_str(),
                            .enabled = command_enabled(command, state),
                            .active = active,
                            .flat = true});
}

std::optional<MenuCommand> draw_tools(const MenuState& state, SnapSteps& steps) {
    std::optional<MenuCommand> activated;
    struct Tool {
        const char* id;
        const char* icon;
        MenuCommand command;
        kit::GizmoTool tool;
    };
    constexpr std::array kTools = {
        Tool{"##select", kit::icon::kSelect, MenuCommand::ToolSelect, kit::GizmoTool::None},
        Tool{"##move", kit::icon::kMove, MenuCommand::ToolMove, kit::GizmoTool::Move},
        Tool{"##rotate", kit::icon::kRotate, MenuCommand::ToolRotate, kit::GizmoTool::Rotate},
        Tool{"##scale", kit::icon::kScale, MenuCommand::ToolScale, kit::GizmoTool::Scale}};
    for (const Tool& tool : kTools) {
        if (icon_button(tool.id, tool.icon, tool.command, state, state.tool == tool.tool)) {
            activated = tool.command;
        }
        kit::same_line();
    }
    const std::string axes =
        with_shortcut(state.local_axes ? "The axes of the entity" : "The axes of the world",
                      MenuCommand::ToggleLocalAxes);
    if (kit::button(state.local_axes ? "Local##axes" : "World##axes",
                    {.icon = state.local_axes ? kit::icon::kLocal : kit::icon::kWorld,
                     .tooltip = axes.c_str(),
                     .enabled = command_enabled(MenuCommand::ToggleLocalAxes, state),
                     .flat = true})) {
        activated = MenuCommand::ToggleLocalAxes;
    }
    kit::same_line();
    const std::string snap = "Snap (hold " + modifier_text() + ")";
    if (kit::button("##snap", {.icon = kit::icon::kSnap,
                               .tooltip = snap.c_str(),
                               .enabled = command_enabled(MenuCommand::ToggleSnap, state),
                               .active = state.snap,
                               .flat = true})) {
        activated = MenuCommand::ToggleSnap;
    }
    kit::same_line();
    if (kit::button("##snap_steps",
                    {.icon = kit::icon::kCollapse, .tooltip = "The steps of Snap", .flat = true})) {
        kit::open_popup("snap_steps");
    }
    if (const kit::Scope popup = kit::popup("snap_steps")) {
        const auto step = [](const char* label, float& value, SnapLimits limits, float speed,
                             int decimals, const char* unit) {
            kit::next_width(kStepWidth);
            kit::drag(label, value,
                      {.speed = speed,
                       .limits = kit::Limits{.min = limits.min, .max = limits.max},
                       .decimals = decimals,
                       .unit = unit});
        };
        step("Move", steps.move, kMoveStepLimits, 0.01F, 3, "m");
        step("Rotate", steps.angle, kAngleStepLimits, 0.1F, 1, "deg");
        step("Scale", steps.scale, kScaleStepLimits, 0.001F, 3, "");
    }
    return activated;
}

} // namespace

std::optional<MenuCommand> draw_view_toolbar(const MenuState& state, SnapSteps& steps) {
    std::optional<MenuCommand> activated;
    const kit::Scope window = kit::window(kViewWindow, {.size = kViewWindowSize});
    if (!window) {
        return activated;
    }
    {
        const kit::Scope off = kit::disabled(
            !command_enabled(state.lit ? MenuCommand::ViewUnlit : MenuCommand::ViewLit, state));
        constexpr std::array<const char*, 2> kModes = {"Lit", "Unlit"};
        std::size_t mode = state.lit ? 0 : 1;
        if (kit::choice("view_mode", kModes, mode)) {
            activated = mode == 0 ? MenuCommand::ViewLit : MenuCommand::ViewUnlit;
        }
    }
    gap();
    if (const auto clicked = draw_tools(state, steps)) {
        activated = clicked;
    }
    gap();
    const bool named = kit::available().x >= kPlayWidth;
    const EditorMode mode = editor_mode(state);
    bool first = true;
    for (const MenuCommand command :
         {MenuCommand::Play, MenuCommand::Pause, MenuCommand::Step, MenuCommand::Stop}) {
        if (!std::exchange(first, false)) {
            kit::same_line();
        }
        const bool enabled = command_enabled(command, state);
        const bool active = (command == MenuCommand::Play && mode == EditorMode::Playing) ||
                            (command == MenuCommand::Pause && mode == EditorMode::Paused);
        const std::string label = (named ? "" : "##") + std::string(menu_label(command));
        const std::string tooltip = with_shortcut(menu_label(command), command);
        // The mode that is on stays readable, although its button does nothing.
        if (kit::button(label.c_str(), {.icon = play_icon(command),
                                        .tooltip = tooltip.c_str(),
                                        .enabled = enabled || active,
                                        .active = active,
                                        .flat = true}) &&
            enabled) {
            activated = command;
        }
    }
    return activated;
}

} // namespace aurore::editor
