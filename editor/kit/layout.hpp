#pragma once

// Windows and the placement of what is in them. Functions that open something return a Scope: it
// converts to whether the content shows, and closes it at the end of the block. Positions and sizes
// are in the units of the interface, which hold several pixels on a dense display.

#include <string_view>

namespace aurore::editor::kit {

struct Vec2 {
    float x = 0.0F;
    float y = 0.0F;
};

struct Rect {
    float min_x = 0.0F;
    float min_y = 0.0F;
    float max_x = 0.0F;
    float max_y = 0.0F;
};

class [[nodiscard]] Scope {
public:
    Scope(bool open, void (*end)()) noexcept : open_(open), end_(end) {}
    ~Scope() {
        if (end_ != nullptr) {
            end_();
        }
    }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
    Scope(Scope&&) = delete;
    Scope& operator=(Scope&&) = delete;

    explicit operator bool() const noexcept {
        return open_;
    }

private:
    bool open_;
    void (*end_)();
};

struct WindowOptions {
    bool* open = nullptr; // set to false by the window's close button; without it there is none
    Vec2 size;            // when no saved layout places the window; 0 fits the content
};

// A window or tab by its title. Several calls with one title in a frame add to the same window.
// False while it is collapsed or its tab is behind another: skip the content.
Scope window(const char* title, const WindowOptions& options = {});
// The window, or a part of it, has the keyboard: it was clicked last.
[[nodiscard]] bool window_focused(const char* title);
// Gives the window the keyboard and puts its tab in front.
void focus_window(const char* title);
// The next widget takes the keyboard, as if clicked; a text field selects its text.
void focus_next();
// A part of the window that scrolls on its own. A size of 0 fills the rest of the window, a
// negative one leaves that much.
Scope child(const char* id, Vec2 size, bool border = false);

// Tells apart widgets with the same label.
Scope ids(int id);
Scope ids(const char* id);
// Shows the widgets dimmed and without effect while `off`.
Scope disabled(bool off);

void same_line();
void separator();
// The width of the next field; a negative one leaves that much at the right.
void next_width(float width);
// Leaves `width` at the right of the fields for their labels.
Scope label_room(float width);
void space(Vec2 size);
// Keeps the end of a list that grows in view, unless the user scrolled away from it. Call it after
// the last row.
void follow_end();

// What is left of the window from the next widget on.
Vec2 available();
// The screen position of the next widget.
Vec2 cursor();
void set_cursor(Vec2 position);

float line_height();
// From one line of text to the next.
float line_pitch();
Vec2 text_size(std::string_view text);
// Pixels per unit of the display.
float density();

} // namespace aurore::editor::kit
