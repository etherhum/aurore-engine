#pragma once

// The colour of the Play mode indication (ADR-0026 section 5): the menu bar label and the views'
// border share it.

#include "kit/style.hpp"
#include "menu_bar.hpp"

namespace aurore::editor {

// Playing: green; paused: amber. Meaningless in edit mode (nothing is drawn then).
[[nodiscard]] kit::Color play_mode_color(EditorMode mode);

} // namespace aurore::editor
