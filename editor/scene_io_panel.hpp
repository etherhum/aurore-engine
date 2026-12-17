#pragma once

#include <cstddef>
#include <string_view>

namespace aurore::editor {

// Which button (if any) was clicked this frame - the caller decides
// what "load" means for its own Scene ownership (spec.md's "Open
// questions": Scene::load merges into the existing Registry rather
// than replacing it, so replacing the whole Scene object on load -
// as the retired scene_demo sample's Key::K did - is the caller's
// responsibility, not this panel's).
struct SceneIoAction {
    bool save_clicked = false;
    bool load_clicked = false;
};

// Draws the docked "Scene" ImGui panel (spec 0012-editor-shell T005,
// R4/R8): a text input for the file path (`path_buffer`, caller-owned
// so it persists across frames and the caller controls its initial
// default value - spec.md's "Open questions" recommendation of a
// simple fixed-working-file default) plus "Save"/"Load" buttons. Call
// once per frame, between ImGui::NewFrame() and ImGui::Render(). Does
// not itself call Scene::save/load - only reports which button was
// clicked, so the caller (which owns the live Scene) performs the
// actual I/O and handles errors (AURORE_LOG_FATAL, this project's
// existing file-loading-error pattern).
//
// `unresolved_mesh_count` (ADR-0019 section 6) is shown as a status line: how many distinct
// mesh references of the current scene are not loaded (they keep their entities and references
// but are not drawn). The caller computes it; the panel only displays it.
//
// `dirty_material_count` (ADR-0021 section 9) is the number of edited materials not yet written:
// a status line in amber when it is not zero (the editor has no other unsaved-state surface; the
// exit report is a log line).
//
// `light_status` is the light count line ("No lights in the scene" or the counts) and
// `light_warning` the lights the renderer ignores or skips (empty when none; ADR-0020 section 5):
// both come from light_feed.hpp and are only displayed, the warning in amber.
//
// `import_status` is the one-line result of the last File > Import Mesh... / Import Environment...
// or asset drop (empty before the first one; ADR-0019 section 5): shown as a status line, in red
// when `import_failed`.
[[nodiscard]] SceneIoAction draw_scene_io_panel(char* path_buffer, std::size_t path_buffer_size,
                                                std::size_t unresolved_mesh_count,
                                                std::size_t dirty_material_count,
                                                std::string_view light_status,
                                                std::string_view light_warning,
                                                std::string_view import_status, bool import_failed);

} // namespace aurore::editor
