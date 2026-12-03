#include "menu_bar.hpp"

#include <string>

namespace aurore::editor {

bool command_enabled(MenuCommand command, const MenuState& state) noexcept {
    if (command == MenuCommand::Quit) {
        return true;
    }
    if (state.gizmo_active) {
        return false;
    }
    switch (command) {
    case MenuCommand::Undo:
        return state.can_undo;
    case MenuCommand::Redo:
        return state.can_redo;
    case MenuCommand::Duplicate:
    case MenuCommand::FrameSelected:
        return state.has_selection;
    case MenuCommand::CreateEmptyEntity:
    case MenuCommand::CreateDirectionalLight:
    case MenuCommand::CreatePointLight:
    case MenuCommand::ToggleAssetsPanel:
    case MenuCommand::ToggleShowAllColliders:
        return true;
    case MenuCommand::ImportMesh:
    case MenuCommand::ImportEnvironment:
    case MenuCommand::LoadScene:
    case MenuCommand::SaveScene:
    case MenuCommand::SaveSceneAs:
    case MenuCommand::Quit:
        return true;
    }
    return false;
}

const char* menu_label(MenuCommand command) noexcept {
    switch (command) {
    case MenuCommand::ImportMesh:
        return "Import Mesh...";
    case MenuCommand::ImportEnvironment:
        return "Import Environment...";
    case MenuCommand::LoadScene:
        return "Load Scene...";
    case MenuCommand::SaveScene:
        return "Save Scene";
    case MenuCommand::SaveSceneAs:
        return "Save Scene As...";
    case MenuCommand::Quit:
        return "Quit";
    case MenuCommand::Undo:
        return "Undo";
    case MenuCommand::Redo:
        return "Redo";
    case MenuCommand::Duplicate:
        return "Duplicate";
    case MenuCommand::FrameSelected:
        return "Frame Selected";
    case MenuCommand::CreateEmptyEntity:
        return "Empty Entity";
    case MenuCommand::CreateDirectionalLight:
        return "Directional Light";
    case MenuCommand::CreatePointLight:
        return "Point Light";
    case MenuCommand::ToggleAssetsPanel:
        return "Assets";
    case MenuCommand::ToggleShowAllColliders:
        return "Show All Colliders";
    }
    return "";
}

const char* menu_shortcut(MenuCommand command) noexcept {
    switch (command) {
    case MenuCommand::Quit:
        return "Esc";
    case MenuCommand::Undo:
        return "Ctrl+Z";
    case MenuCommand::Redo:
        return "Ctrl+Y";
    case MenuCommand::Duplicate:
        return "Ctrl+D";
    case MenuCommand::FrameSelected:
        return "F";
    case MenuCommand::ImportMesh:
    case MenuCommand::ImportEnvironment:
    case MenuCommand::LoadScene:
    case MenuCommand::SaveScene:
    case MenuCommand::SaveSceneAs:
    case MenuCommand::CreateEmptyEntity:
    case MenuCommand::CreateDirectionalLight:
    case MenuCommand::CreatePointLight:
    case MenuCommand::ToggleAssetsPanel:
    case MenuCommand::ToggleShowAllColliders:
        return "";
    }
    return "";
}

bool execute_menu_command(MenuCommand command, const MenuState& state, const MenuOperations& ops) {
    if (!command_enabled(command, state)) {
        return false;
    }
    switch (command) {
    case MenuCommand::ImportMesh: {
        const std::optional<std::filesystem::path> chosen = ops.choose_mesh_to_import();
        if (!chosen.has_value()) {
            return false;
        }
        ops.import_mesh(*chosen);
        return true;
    }
    case MenuCommand::ImportEnvironment: {
        const std::optional<std::filesystem::path> chosen = ops.choose_environment_to_import();
        if (!chosen.has_value()) {
            return false;
        }
        ops.import_environment(*chosen);
        return true;
    }
    case MenuCommand::LoadScene: {
        const std::optional<std::filesystem::path> chosen = ops.choose_scene_to_open();
        if (!chosen.has_value()) {
            return false;
        }
        ops.load_scene(*chosen);
        return true;
    }
    case MenuCommand::SaveScene:
        ops.save_scene(ops.current_scene_path());
        return true;
    case MenuCommand::SaveSceneAs: {
        const std::optional<std::filesystem::path> chosen = ops.choose_scene_to_save();
        if (!chosen.has_value()) {
            return false;
        }
        ops.save_scene(*chosen);
        return true;
    }
    case MenuCommand::Quit:
        ops.quit();
        return true;
    case MenuCommand::Undo:
        ops.undo();
        return true;
    case MenuCommand::Redo:
        ops.redo();
        return true;
    case MenuCommand::Duplicate:
        ops.duplicate();
        return true;
    case MenuCommand::FrameSelected:
        ops.frame_selected();
        return true;
    case MenuCommand::CreateEmptyEntity:
        ops.create_empty_entity();
        return true;
    case MenuCommand::CreateDirectionalLight:
        ops.create_directional_light();
        return true;
    case MenuCommand::CreatePointLight:
        ops.create_point_light();
        return true;
    case MenuCommand::ToggleAssetsPanel:
        ops.toggle_assets_panel();
        return true;
    case MenuCommand::ToggleShowAllColliders:
        ops.toggle_show_all_colliders();
        return true;
    }
    return false;
}

std::filesystem::path scene_path_from_text(std::string_view utf8) {
    return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
}

std::string scene_path_to_text(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return std::string(text.begin(), text.end());
}

} // namespace aurore::editor
