#pragma once

#include <imgui.h>

namespace aurore::editor {

// Builds the first-launch arrangement inside the editor's central dockspace: a
// left column (Hierarchy over Inspector over Scene), the Assets window as a bottom
// strip and the Viewport and Renderer tabs (Viewport active) filling the
// rest. Call exactly once, right after DockSpaceOverViewport() returned
// `dockspace_id`, and only when dock_settings_are_fresh() was true at startup,
// so a saved or customized layout is never replaced. Returns false (and changes
// nothing) while the host work area is not yet usable, e.g. a minimized window.
bool apply_fresh_dock_layout(ImGuiID dockspace_id);

} // namespace aurore::editor
