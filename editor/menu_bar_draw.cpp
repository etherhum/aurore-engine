#include <array>
#include <imgui.h>
#include <optional>

#include "kit/icons.hpp"
#include "kit/widgets.hpp"
#include "menu_bar.hpp"
#include "play_mode_style.hpp"

namespace aurore::editor {

namespace {

// Returns true on the frame the item is activated. The label/shortcut/enabled state all come from
// the command layer so the menu cannot disagree with it.
bool command_item(MenuCommand command, const MenuState& state, bool checked = false) {
    return ImGui::MenuItem(menu_label(command), menu_shortcut(command), checked,
                           command_enabled(command, state));
}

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

ImVec4 play_mode_color(EditorMode mode) {
    // Playing: a clear green; paused: amber. Edit mode has no indication.
    return mode == EditorMode::Paused ? ImVec4(1.0F, 0.72F, 0.15F, 1.0F)
                                      : ImVec4(0.25F, 0.85F, 0.35F, 1.0F);
}

std::optional<MenuCommand> draw_main_menu_bar(const MenuState& state) {
    std::optional<MenuCommand> activated;
    if (!ImGui::BeginMainMenuBar()) {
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

    if (ImGui::BeginMenu("File")) {
        kit::popup_background();
        for (const MenuCommand command : kFileCommands) {
            if (command == MenuCommand::NewScene || command == MenuCommand::Quit) {
                ImGui::Separator();
            }
            if (command_item(command, state)) {
                activated = command;
            }
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit")) {
        kit::popup_background();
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
        kit::popup_background();
        for (const MenuCommand command : kCreateCommands) {
            if (command_item(command, state)) {
                activated = command;
            }
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View")) {
        kit::popup_background();
        if (command_item(MenuCommand::ToggleAssetsPanel, state, state.assets_panel_open)) {
            activated = MenuCommand::ToggleAssetsPanel;
        }
        if (command_item(MenuCommand::ToggleShowAllColliders, state, state.show_all_colliders)) {
            activated = MenuCommand::ToggleShowAllColliders;
        }
        if (command_item(MenuCommand::ToggleHalfResolution, state, state.half_resolution)) {
            activated = MenuCommand::ToggleHalfResolution;
        }
        if (ImGui::BeginMenu("Quality")) {
            kit::popup_background();
            for (const MenuCommand command :
                 {MenuCommand::QualityLow, MenuCommand::QualityMedium, MenuCommand::QualityHigh,
                  MenuCommand::QualityUltra}) {
                if (command_item(command, state, menu_quality_level(command) == state.quality)) {
                    activated = command;
                }
            }
            ImGui::EndMenu();
        }
        ImGui::EndMenu();
    }
    constexpr std::array<MenuCommand, 4> kPlayCommands = {MenuCommand::Play, MenuCommand::Pause,
                                                          MenuCommand::Step, MenuCommand::Stop};
    if (ImGui::BeginMenu("Play")) {
        kit::popup_background();
        for (const MenuCommand command : kPlayCommands) {
            if (command_item(command, state)) {
                activated = command;
            }
        }
        ImGui::EndMenu();
    }

    // The Play controls on the bar itself (ADR-0026 section 5), then the mode label.
    ImGui::Separator();
    // A distinct ID scope: the same labels already name the Play menu and its items.
    ImGui::PushID("PlayControls");
    for (const MenuCommand command : kPlayCommands) {
        const bool running = editor_mode(state) == EditorMode::Playing;
        const bool paused = editor_mode(state) == EditorMode::Paused;
        if (kit::button(menu_label(command), {.icon = play_icon(command),
                                              .enabled = command_enabled(command, state),
                                              .active = (command == MenuCommand::Play && running) ||
                                                        (command == MenuCommand::Pause && paused),
                                              .flat = true})) {
            activated = command;
        }
    }
    ImGui::PopID();
    if (const char* label = editor_mode_label(editor_mode(state))) {
        ImGui::Separator();
        ImGui::TextColored(play_mode_color(editor_mode(state)), "%s", label);
    }

    ImGui::EndMainMenuBar();
    return activated;
}

} // namespace aurore::editor
