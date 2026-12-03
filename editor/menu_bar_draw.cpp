#include <array>
#include <imgui.h>
#include <optional>

#include "menu_bar.hpp"

namespace aurore::editor {

namespace {

// Returns true on the frame the item is activated. The label/shortcut/enabled state all come from
// the command layer so the menu cannot disagree with it.
bool command_item(MenuCommand command, const MenuState& state, bool checked = false) {
    return ImGui::MenuItem(menu_label(command), menu_shortcut(command), checked,
                           command_enabled(command, state));
}

} // namespace

std::optional<MenuCommand> draw_main_menu_bar(const MenuState& state) {
    std::optional<MenuCommand> activated;
    if (!ImGui::BeginMainMenuBar()) {
        return activated;
    }

    constexpr std::array<MenuCommand, 6> kFileCommands = {
        MenuCommand::ImportMesh, MenuCommand::ImportEnvironment, MenuCommand::LoadScene,
        MenuCommand::SaveScene,  MenuCommand::SaveSceneAs,       MenuCommand::Quit};
    constexpr std::array<MenuCommand, 4> kEditCommands = {
        MenuCommand::Undo, MenuCommand::Redo, MenuCommand::Duplicate, MenuCommand::FrameSelected};
    constexpr std::array<MenuCommand, 3> kCreateCommands = {MenuCommand::CreateEmptyEntity,
                                                            MenuCommand::CreateDirectionalLight,
                                                            MenuCommand::CreatePointLight};

    if (ImGui::BeginMenu("File")) {
        for (const MenuCommand command : kFileCommands) {
            if (command == MenuCommand::LoadScene || command == MenuCommand::Quit) {
                ImGui::Separator();
            }
            if (command_item(command, state)) {
                activated = command;
            }
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit")) {
        for (const MenuCommand command : kEditCommands) {
            if (command == MenuCommand::Duplicate) {
                ImGui::Separator();
            }
            if (command_item(command, state)) {
                activated = command;
            }
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Create")) {
        for (const MenuCommand command : kCreateCommands) {
            if (command_item(command, state)) {
                activated = command;
            }
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View")) {
        if (command_item(MenuCommand::ToggleAssetsPanel, state, state.assets_panel_open)) {
            activated = MenuCommand::ToggleAssetsPanel;
        }
        if (command_item(MenuCommand::ToggleShowAllColliders, state, state.show_all_colliders)) {
            activated = MenuCommand::ToggleShowAllColliders;
        }
        ImGui::EndMenu();
    }

    ImGui::EndMainMenuBar();
    return activated;
}

} // namespace aurore::editor
