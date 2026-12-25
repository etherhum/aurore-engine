#pragma once

#include "kit/frame.hpp"

namespace aurore::editor {

// The arrangement of a first start and of View > Reset Layout (0051:T004): the Hierarchy on the
// left, the view in the centre, the Inspector on the right, and Assets, Log and Input as tabs below
// the view. It replaces the arrangement in `space`, so a layout the user made only at their
// request, or once when kDockLayoutVersion grows. Call right after kit::dock_space() returned
// `space`. False, and nothing changes, while the window has no usable size.
bool apply_default_layout(kit::DockNode space);

} // namespace aurore::editor
