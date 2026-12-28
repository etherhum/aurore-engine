// The Mac platform sample (0047:T009): a real window, its events and the cursor capture, echoed
// to the log. It links no graphics backend, so the window stays empty.
//
//   mac_platform_demo [--hidden] [--frames <n>]
//
// Click in the window to capture the mouse and Escape to release it; Escape again, the close
// button or Cmd+Q quits. G opens a file and H saves one, in a temporary folder with a few files:
// the sample only logs the choice and never writes to it. --frames stops after n frames, for a
// check without a user.
//
// The log also gives the window's place on the desktop and the scale of its display, at the start
// and each time they settle on new values: move the window, drag it to another display or change
// the resolution in System Settings.

#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>
#include <aurore/platform/application.hpp>
#include <aurore/platform/file_dialog.hpp>
#include <aurore/platform/sdl_display_info.hpp>

#include <charconv>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

using namespace aurore::platform;

namespace {

constexpr std::pair<Key, const char*> kKeys[] = {
    {Key::W, "W"},
    {Key::A, "A"},
    {Key::S, "S"},
    {Key::D, "D"},
    {Key::G, "G"},
    {Key::H, "H"},
    {Key::J, "J"},
    {Key::K, "K"},
    {Key::P, "P"},
    {Key::Space, "Space"},
    {Key::Up, "Up"},
    {Key::Down, "Down"},
    {Key::Left, "Left"},
    {Key::Right, "Right"},
    {Key::Escape, "Escape"},
    {Key::Control, "Control"},
    {Key::Command, "Command"},
    {Key::Shift, "Shift"},
};
constexpr std::pair<MouseButton, const char*> kButtons[] = {
    {MouseButton::Left, "left"}, {MouseButton::Right, "right"}, {MouseButton::Middle, "middle"}};

// About a quarter of a second without a change: the window has stopped.
constexpr long kStillFrames = 30;

// Opens one of the two dialogs on example files and logs the answer.
void show_dialog(const Window& window, bool save) {
    namespace core = aurore::core;
    const FileFilter filters[] = {{.name = "Scenes", .pattern = "*.scene.json"},
                                  {.name = "All files", .pattern = "*.*"}};
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / "aurore_mac_platform_demo";
    std::filesystem::create_directories(folder);
    for (const char* name : {"level.scene.json", "\u00E9t\u00E9.scene.json", "notes.txt"}) {
        std::ofstream(folder / core::path_from_utf8(name), std::ios::app);
    }

    const auto chosen = save ? save_file_dialog(window, "Save a scene (nothing is written)",
                                                filters, folder, "level.scene.json")
                             : open_file_dialog(window, "Open a scene", filters, folder);
    if (chosen) {
        AURORE_LOG_INFO("Sample", "Dialog: {} ({})", core::to_utf8(*chosen),
                        std::filesystem::exists(*chosen) ? "exists" : "new");
    } else {
        AURORE_LOG_INFO("Sample", "Dialog cancelled");
    }
}

} // namespace

int main(int argc, char** argv) {
    WindowDesc desc{.width = 960, .height = 600, .title = "Aurore - Mac platform demo"};
    long frames = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];
        if (argument == "--hidden") {
            desc.hidden = true;
            continue;
        }
        if (argument == "--frames" && i + 1 < argc) {
            const std::string_view value = argv[++i];
            const auto [end, error] =
                std::from_chars(value.data(), value.data() + value.size(), frames);
            if (error == std::errc{} && end == value.data() + value.size() && frames > 0) {
                continue;
            }
        }
        std::fputs("usage: mac_platform_demo [--hidden] [--frames <n>]\n", stderr);
        return 2;
    }

    aurore::core::Log::init();
    Application app(desc);
    Window& window = app.window();
    const auto log_geometry = [&window] {
        const WindowGeometry size = window.geometry();
        AURORE_LOG_INFO("Sample", "Size: {} x {} logical, {} x {} pixels, scale {}",
                        size.logical.width, size.logical.height, size.pixels.width,
                        size.pixels.height, size.pixel_scale());
    };
    const auto log_display = [](const sdl::DisplayInfo& info) {
        AURORE_LOG_INFO("Sample",
                        "Display: \"{}\", {} x {} at {}, {}; window at {}, {}; {} pixels per unit, "
                        "content scale {}",
                        info.display, info.display_size.width, info.display_size.height,
                        info.display_x, info.display_y, info.window_x, info.window_y,
                        info.pixel_density, info.content_scale);
    };
    log_geometry();
    sdl::DisplayInfo shown_display = sdl::display_info(window);
    sdl::DisplayInfo last_display = shown_display;
    long still_frames = 0;
    log_display(shown_display);
    if (window.native_window().kind != NativeWindowKind::Cocoa || window.pixel_size().empty()) {
        AURORE_LOG_ERROR("Sample", "The window has no native window or no size.");
        return 1;
    }

    WindowGeometry geometry = window.geometry();
    bool focused = window.has_focus();
    bool captured = false;
    bool buttons[std::size(kButtons)] = {};
    float motion_x = 0.0F;
    float motion_y = 0.0F;
    bool stick_moved = false;
    long frame = 0;

    app.run([&](float) {
        const InputState& input = app.input().state();

        if (window.geometry() != geometry) {
            geometry = window.geometry();
            log_geometry();
        }
        // A drag changes the position over many frames: only the place where it stops is logged.
        const sdl::DisplayInfo display = sdl::display_info(window);
        still_frames = display == last_display ? still_frames + 1 : 0;
        last_display = display;
        if (still_frames == kStillFrames && display != shown_display) {
            shown_display = display;
            log_display(display);
        }
        if (window.has_focus() != focused) {
            focused = !focused;
            AURORE_LOG_INFO("Sample", "Focus {}", focused ? "gained" : "lost");
        }
        // The window released it itself (focus, move, resize, minimize): Escape is below.
        if (captured && !window.cursor_captured()) {
            captured = false;
            AURORE_LOG_INFO("Sample", "Capture released by the window");
        }

        for (const auto& [key, name] : kKeys) {
            if (input.was_pressed(key)) {
                AURORE_LOG_INFO("Sample", "Key {} pressed", name);
            }
            if (input.was_released(key)) {
                AURORE_LOG_INFO("Sample", "Key {} released", name);
            }
        }
        if (!input.text().empty()) {
            // On a Mac a wchar_t is one Unicode scalar value.
            const std::wstring text(input.text().begin(), input.text().end());
            AURORE_LOG_INFO("Sample", "Text: {}", aurore::core::wide_to_utf8(text));
        }

        for (std::size_t i = 0; i < std::size(kButtons); ++i) {
            const bool down = input.is_mouse_down(kButtons[i].first);
            if (down != buttons[i]) {
                buttons[i] = down;
                AURORE_LOG_INFO("Sample",
                                "Mouse {} {} at {:.0f}, {:.0f} pixels ({:.0f}, {:.0f} logical)",
                                kButtons[i].second, down ? "pressed" : "released", input.mouse_x(),
                                input.mouse_y(), input.mouse_x() / geometry.pixel_scale(),
                                input.mouse_y() / geometry.pixel_scale());
                if (down && i == 0 && !captured) {
                    // A view inside the window, as the editor captures one.
                    const Extent size = window.pixel_size();
                    window.capture_cursor(size.width / 4, size.height / 4, size.width / 2,
                                          size.height / 2);
                    captured = window.cursor_captured();
                    motion_x = motion_y = 0.0F;
                    AURORE_LOG_INFO("Sample", "Capture {}", captured ? "started" : "refused");
                }
            }
        }
        if (input.mouse_scroll_delta() != 0.0F) {
            AURORE_LOG_INFO("Sample", "Wheel {:+.2f}", input.mouse_scroll_delta());
        }
        if (captured) {
            motion_x += input.mouse_delta_x();
            motion_y += input.mouse_delta_y();
        }

        if (input.was_gamepad_pressed(GamepadButton::South)) {
            AURORE_LOG_INFO("Sample", "Gamepad south pressed");
        }
        if (input.was_gamepad_released(GamepadButton::South)) {
            AURORE_LOG_INFO("Sample", "Gamepad south released");
        }
        const float axes[] = {
            input.gamepad_axis(GamepadAxis::LeftX), input.gamepad_axis(GamepadAxis::LeftY),
            input.gamepad_axis(GamepadAxis::RightX), input.gamepad_axis(GamepadAxis::RightY)};
        bool moved = false;
        for (const float axis : axes) {
            moved = moved || axis > 0.5F || axis < -0.5F;
        }
        if (moved != stick_moved) {
            stick_moved = moved;
            AURORE_LOG_INFO("Sample",
                            "Sticks {}: left {:+.2f}, {:+.2f}; right {:+.2f}, {:+.2f} (up is +)",
                            moved ? "pushed" : "back", axes[0], axes[1], axes[2], axes[3]);
        }

        if (input.was_pressed(Key::G) || input.was_pressed(Key::H)) {
            show_dialog(window, input.was_pressed(Key::H));
        }
        if (input.was_pressed(Key::Escape)) {
            if (captured) {
                window.release_cursor();
                captured = false;
                AURORE_LOG_INFO("Sample", "Capture released by Escape after {:+.0f}, {:+.0f}",
                                motion_x, motion_y);
            } else {
                window.request_close();
            }
        }
        if (++frame == frames) {
            window.request_close();
        }
        // Nothing is drawn, so nothing else paces the loop.
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
    });

    AURORE_LOG_INFO("Sample", "Exiting cleanly after {} frames.", frame);
    return 0;
}
