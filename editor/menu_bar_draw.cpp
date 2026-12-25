#include <array>
#include <optional>

#include "kit/menus.hpp"
#include "kit/widgets.hpp"
#include "menu_bar.hpp"

namespace aurore::editor {

namespace {

// Returns true on the frame the item is activated. The label/shortcut/enabled state all come from
// the command layer so the menu cannot disagree with it.
bool command_item(MenuCommand command, const MenuState& state, bool checked = false) {
    return kit::menu_item(menu_label(command), {.shortcut = menu_shortcut(command),
                                                .checked = checked,
                                                .enabled = command_enabled(command, state)});
}

} // namespace

std::optional<MenuCommand> draw_main_menu_bar(const MenuState& state) {
    std::optional<MenuCommand> activated;
    const kit::Scope bar = kit::menu_bar();
    if (!bar) {
        return activated;
    }

    constexpr std::array<MenuCommand, 7> kFileCommands = {
        MenuCommand::ImportMesh, MenuCommand::ImportEnvironment, MenuCommand::NewScene,
        MenuCommand::LoadScene,  MenuCommand::SaveScene,         MenuCommand::SaveSceneAs,
        MenuCommand::Quit};
    constexpr std::array<MenuCommand, 4> kEditCommands = {
        MenuCommand::Undo, MenuCommand::Redo, MenuCommand::Duplicate, MenuCommand::FrameSelected};
    constexpr std::array<MenuCommand, 5> kCreateCommands = {
        MenuCommand::CreateEmptyEntity, MenuCommand::CreateDirectionalLight,
        MenuCommand::CreatePointLight, MenuCommand::CreateTerrain, MenuCommand::CreateVegetation};

    if (const kit::Scope menu = kit::menu("File")) {
        for (const MenuCommand command : kFileCommands) {
            if (command == MenuCommand::NewScene || command == MenuCommand::Quit) {
                kit::separator();
            }
            if (command_item(command, state)) {
                activated = command;
            }
        }
    }
    if (const kit::Scope menu = kit::menu("Edit")) {
        for (const MenuCommand command : kEditCommands) {
            if (command == MenuCommand::Duplicate) {
                kit::separator();
            }
            if (command_item(command, state)) {
                activated = command;
            }
        }
    }
    if (const kit::Scope menu = kit::menu("Create")) {
        for (const MenuCommand command : kCreateCommands) {
            if (command_item(command, state)) {
                activated = command;
            }
        }
    }
    if (const kit::Scope menu = kit::menu("View")) {
        if (command_item(MenuCommand::ToggleAssetsPanel, state, state.assets_panel_open)) {
            activated = MenuCommand::ToggleAssetsPanel;
        }
        if (command_item(MenuCommand::ToggleLogPanel, state, state.log_panel_open)) {
            activated = MenuCommand::ToggleLogPanel;
        }
        kit::separator();
        if (command_item(MenuCommand::ViewLit, state, state.lit)) {
            activated = MenuCommand::ViewLit;
        }
        if (command_item(MenuCommand::ViewUnlit, state, !state.lit)) {
            activated = MenuCommand::ViewUnlit;
        }
        kit::separator();
        if (command_item(MenuCommand::ToggleShowAllColliders, state, state.show_all_colliders)) {
            activated = MenuCommand::ToggleShowAllColliders;
        }
        if (command_item(MenuCommand::ToggleHalfResolution, state, state.half_resolution)) {
            activated = MenuCommand::ToggleHalfResolution;
        }
        if (const kit::Scope quality = kit::menu("Quality")) {
            for (const MenuCommand command :
                 {MenuCommand::QualityLow, MenuCommand::QualityMedium, MenuCommand::QualityHigh,
                  MenuCommand::QualityUltra}) {
                if (command_item(command, state, menu_quality_level(command) == state.quality)) {
                    activated = command;
                }
            }
        }
        kit::separator();
        if (command_item(MenuCommand::ResetLayout, state)) {
            activated = MenuCommand::ResetLayout;
        }
    }
    constexpr std::array<MenuCommand, 4> kPlayCommands = {MenuCommand::Play, MenuCommand::Pause,
                                                          MenuCommand::Step, MenuCommand::Stop};
    if (const kit::Scope menu = kit::menu("Play")) {
        for (const MenuCommand command : kPlayCommands) {
            if (command_item(command, state)) {
                activated = command;
            }
        }
    }

    return activated;
}

} // namespace aurore::editor
