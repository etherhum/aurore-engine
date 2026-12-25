#pragma once

#include <cstddef>
#include <string_view>

namespace aurore::editor {

// What the line at the bottom of the window shows (0051:T004).
struct StatusLine {
    std::string_view scene;      // the scene file, short
    std::string_view scene_path; // the whole path
    // Mesh references that are not loaded (ADR-0019 section 6); their entities are not drawn.
    std::size_t unresolved_meshes = 0;
    // Edited materials that are not written yet (ADR-0021 section 9).
    std::size_t unsaved_materials = 0;
    // Both from light_feed.hpp; the warning is empty when every light is used.
    std::string_view lights;
    std::string_view light_warning;
    // The outcome of the last command.
    std::string_view message;
    bool failed = false;
};

// Call after the menu bar and before kit::dock_space().
void draw_status_line(const StatusLine& status);

} // namespace aurore::editor
