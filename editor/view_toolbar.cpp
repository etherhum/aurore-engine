#include "view_toolbar.hpp"

#include <array>
#include <cstddef>
#include <string>

#include "keymap.hpp"
#include "kit/icons.hpp"
#include "kit/widgets.hpp"

namespace aurore::editor {

namespace {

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

} // namespace

std::optional<MenuCommand> draw_view_toolbar(const MenuState& state) {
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
    kit::same_line();
    kit::space({.x = kit::line_height(), .y = 0.0F});
    const EditorMode mode = editor_mode(state);
    for (const MenuCommand command :
         {MenuCommand::Play, MenuCommand::Pause, MenuCommand::Step, MenuCommand::Stop}) {
        kit::same_line();
        const bool enabled = command_enabled(command, state);
        const bool active = (command == MenuCommand::Play && mode == EditorMode::Playing) ||
                            (command == MenuCommand::Pause && mode == EditorMode::Paused);
        // The mode that is on stays readable, although its button does nothing.
        const std::string keys = menu_shortcut(command);
        if (kit::button(menu_label(command), {.icon = play_icon(command),
                                              .tooltip = keys.empty() ? nullptr : keys.c_str(),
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
