#pragma once

#include <functional>
#include <string>

namespace aurore::test {

// What a real file dialog showed.
struct DialogObservation {
    bool seen = false;
    bool sheet = false; // attached to its parent
    std::string message;
    std::string directory;
    std::string name;
    int filter_menu_items = 0;
};

// Cancels the file dialog the test is about to open, from inside its modal loop, after filling
// `observation` and calling `while_open`. AppKit runs its panels in another process and lets no
// program accept one: choosing a file is left to a user.
void cancel_next_dialog(DialogObservation& observation, std::function<void()> while_open = {});

// Presses the button titled `button` of the alert the test is about to open. Returns through
// `message` the question it showed; empty when the button was not found.
void answer_next_alert(std::string button, std::string& message);

} // namespace aurore::test
