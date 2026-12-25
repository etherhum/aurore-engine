#pragma once

#include <array>
#include <cstddef>

#include "log_view.hpp"

namespace aurore::editor {

// The dockable "Log" window (0051:T004): the lines of this session's log, by severity and by text.
class LogPanel {
public:
    // Draws the window while `open`; the close button clears it.
    void draw(bool& open);

private:
    LogView view_;
    std::size_t severity_ = 0; // of the choice: all, warnings, errors
    std::array<char, 256> search_{};
};

} // namespace aurore::editor
