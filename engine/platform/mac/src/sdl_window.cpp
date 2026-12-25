// The Mac window and input backend over SDL3 (ADR-0047 Decision 2). SDL owns the AppKit window,
// its event queue and the gamepads; no SDL type leaves this directory except through the
// private UI hook. The file dialogs are in file_dialog.mm.

#include <aurore/core/logging.hpp>
#include <aurore/platform/events.hpp>
#include <aurore/platform/sdl_display_info.hpp>
#include <aurore/platform/sdl_ui_hook.hpp>
#include <aurore/platform/window.hpp>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_video.h>
#include <memory>
#include <pthread.h>
#include <stdexcept>
#include <string>
#include <utility>

#include "sdl_events.hpp"
#include "sdl_gamepad.hpp"

namespace aurore::platform {

namespace {

[[noreturn]] void fail(const std::string& what) {
    AURORE_LOG_ERROR("Platform", "{}", what);
    throw std::runtime_error(what);
}

// SDL's subsystems, for the life of the window. SDL has one event queue per process, which the
// window drains, so there is one engine window at a time.
class SdlSession {
public:
    explicit SdlSession(bool hidden) {
        if (pthread_main_np() == 0) {
            fail("On a Mac only the main thread can create a window");
        }
        if (active_) {
            fail("The Mac backend supports one window at a time");
        }
        // A held key repeats, as on Windows, instead of opening the accent menu.
        SDL_SetHint(SDL_HINT_MAC_PRESS_AND_HOLD, "0");
        // Ctrl+C and kill keep their usual effect.
        SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
        // SDL would drop a button held while the focus returns; poll() applies the focus rule.
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        // The engine does not decide when the display sleeps.
        SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "1");
        if (hidden) {
            // No Dock icon and no focus taken from the user. macOS keeps the choice of the
            // process's first window.
            SDL_SetHint(SDL_HINT_MAC_BACKGROUND_APP, "1");
        } else {
            SDL_ResetHint(SDL_HINT_MAC_BACKGROUND_APP);
        }
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
            fail(std::string("SDL video initialization failed: ") + SDL_GetError());
        }
        gamepads_ = SDL_InitSubSystem(SDL_INIT_GAMEPAD);
        if (!gamepads_) {
            AURORE_LOG_WARN("Platform", "Gamepad input unavailable: {}", SDL_GetError());
        }
        active_ = true;
    }

    ~SdlSession() {
        active_ = false;
        if (gamepads_) {
            SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
        }
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }

    SdlSession(const SdlSession&) = delete;
    SdlSession& operator=(const SdlSession&) = delete;

private:
    static inline bool active_ = false; // main thread only
    bool gamepads_ = false;
};

struct DestroyWindow {
    void operator()(SDL_Window* window) const noexcept {
        SDL_DestroyWindow(window);
    }
};
using SdlWindowHandle = std::unique_ptr<SDL_Window, DestroyWindow>;

SdlWindowHandle create_window(const WindowDesc& desc) {
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (desc.hidden) {
        flags |= SDL_WINDOW_HIDDEN;
    }
    SdlWindowHandle window(SDL_CreateWindow(desc.title.c_str(), desc.width, desc.height, flags));
    if (!window) {
        fail(std::string("SDL_CreateWindow failed: ") + SDL_GetError());
    }
    return window;
}

WindowGeometry geometry_of(SDL_Window* window) {
    WindowGeometry geometry;
    // SDL keeps the size of a minimized window; the contract is an empty one.
    if ((SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) == 0) {
        SDL_GetWindowSize(window, &geometry.logical.width, &geometry.logical.height);
        SDL_GetWindowSizeInPixels(window, &geometry.pixels.width, &geometry.pixels.height);
    }
    return geometry;
}

} // namespace

class SdlWindow final : public Window {
public:
    SdlWindow(const WindowDesc& desc, InputSystem& input)
        : input_(input), session_(desc.hidden), window_(create_window(desc)),
          events_(input, geometry_of(window_.get())) {
        // Text always arrives, as on Windows; the keys do not depend on it.
        if (!SDL_StartTextInput(window_.get())) {
            AURORE_LOG_WARN("Platform", "No text input: {}", SDL_GetError());
        }
        // Since macOS 14 SDL shows a window without activating a program started from a shell:
        // it would open behind the terminal, without the keyboard.
        if (!desc.hidden) {
            SDL_RaiseWindow(window_.get());
        }
    }

    ~SdlWindow() override {
        release_cursor();
    }

    SdlWindow(const SdlWindow&) = delete;
    SdlWindow& operator=(const SdlWindow&) = delete;

    void pump_events() override {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            gamepads_.on_event(event);
            if (ui_hook_ && ui_hook_(event)) {
                continue;
            }
            // Another window belongs to the UI library: only the hook wants its events.
            SDL_Window* target = SDL_GetWindowFromEvent(&event);
            if (target == nullptr || target == window_.get()) {
                handle_event(event);
            }
        }
        poll_gamepad();
    }

    [[nodiscard]] bool should_close() const override {
        return events_.close_requested();
    }
    void request_close() override {
        events_.request_close();
    }
    void cancel_close() override {
        events_.cancel_close();
        if ((SDL_GetWindowFlags(window_.get()) & SDL_WINDOW_MINIMIZED) != 0) {
            SDL_RestoreWindow(window_.get());
        }
    }
    void set_title(const std::string& title) override {
        SDL_SetWindowTitle(window_.get(), title.c_str());
    }

    [[nodiscard]] WindowGeometry geometry() const override {
        return events_.geometry();
    }

    [[nodiscard]] NativeWindow native_window() const override {
        void* window = SDL_GetPointerProperty(SDL_GetWindowProperties(window_.get()),
                                              SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
        if (window == nullptr) {
            return {};
        }
        return NativeWindow{.kind = NativeWindowKind::Cocoa, .window = window};
    }

    [[nodiscard]] SDL_Window* handle() noexcept {
        return window_.get();
    }

    void set_ui_hook(sdl::UiEventHook hook) {
        ui_hook_ = std::move(hook);
    }

    [[nodiscard]] sdl::DisplayInfo display_info() const {
        sdl::DisplayInfo info;
        SDL_GetWindowPosition(window_.get(), &info.window_x, &info.window_y);
        info.pixel_density = SDL_GetWindowPixelDensity(window_.get());
        info.content_scale = SDL_GetWindowDisplayScale(window_.get());
        const SDL_DisplayID display = SDL_GetDisplayForWindow(window_.get());
        if (const char* name = SDL_GetDisplayName(display)) {
            info.display = name;
        }
        if (SDL_Rect bounds; SDL_GetDisplayBounds(display, &bounds)) {
            info.display_x = bounds.x;
            info.display_y = bounds.y;
            info.display_size = {bounds.w, bounds.h};
        }
        return info;
    }

    [[nodiscard]] bool has_focus() const override {
        return (SDL_GetWindowFlags(window_.get()) & SDL_WINDOW_INPUT_FOCUS) != 0;
    }

    void capture_cursor(int x, int y, int width, int height) override {
        if (width <= 0 || height <= 0 || !has_focus()) {
            return;
        }
        // Relative mode hides the cursor and stops it; SDL still moves the position it reports,
        // inside the rectangle.
        const SDL_Rect confined =
            sdl::to_window_coordinates(x, y, width, height, events_.geometry().pixel_scale());
        cursor_captured_ = SDL_SetWindowMouseRect(window_.get(), &confined) &&
                           SDL_SetWindowRelativeMouseMode(window_.get(), true);
        if (!cursor_captured_) {
            AURORE_LOG_WARN("Platform", "Mouse not captured: {}", SDL_GetError());
            free_cursor();
        }
    }

    void release_cursor() override {
        if (cursor_captured_) {
            free_cursor();
            cursor_captured_ = false;
        }
    }

    [[nodiscard]] bool cursor_captured() const override {
        return cursor_captured_;
    }

private:
    void free_cursor() {
        SDL_SetWindowRelativeMouseMode(window_.get(), false);
        SDL_SetWindowMouseRect(window_.get(), nullptr);
    }

    void handle_event(const SDL_Event& event) {
        switch (event.type) {
        case SDL_EVENT_QUIT: // Cmd+Q, the Dock menu or the end of the session
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            route(CloseEvent{});
            break;

        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
        case SDL_EVENT_WINDOW_MINIMIZED:
        case SDL_EVENT_WINDOW_RESTORED:
            // One change sends several of these: the first one carries it.
            if (const WindowGeometry geometry = geometry_of(window_.get());
                geometry != events_.geometry()) {
                route(ResizeEvent{.geometry = geometry});
            }
            break;

        case SDL_EVENT_WINDOW_MOVED:
            route(MoveEvent{});
            break;

        case SDL_EVENT_WINDOW_FOCUS_GAINED:
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            route(FocusEvent{.gained = event.type == SDL_EVENT_WINDOW_FOCUS_GAINED});
            break;

        default:
            sdl::translate_input(event, events_.geometry().pixel_scale(),
                                 [this](const WindowEvent& portable) { route(portable); });
            break;
        }
    }

    // Applies one portable event; releases a capture the event made stale.
    void route(const WindowEvent& event) {
        if (events_.dispatch(event)) {
            release_cursor();
        }
    }

    // One gamepad poll per frame, after the events. Each connection change is logged once.
    void poll_gamepad() {
        switch (input_.on_gamepad(gamepads_.poll(has_focus()))) {
        case GamepadChange::Connected:
            AURORE_LOG_INFO("Platform", "Gamepad connected");
            break;
        case GamepadChange::Disconnected:
            AURORE_LOG_INFO("Platform", "Gamepad disconnected");
            break;
        case GamepadChange::None:
            break;
        }
    }

    // Destroyed from the last to the first: the gamepads and the window before SDL itself.
    InputSystem& input_;
    SdlSession session_;
    SdlWindowHandle window_;
    WindowEventRouter events_;
    sdl::SdlGamepads gamepads_;
    sdl::UiEventHook ui_hook_;
    bool cursor_captured_ = false;
};

std::unique_ptr<Window> Window::create(const WindowDesc& desc, InputSystem& input) {
    return std::make_unique<SdlWindow>(desc, input);
}

namespace sdl {

void set_ui_event_hook(Window& window, UiEventHook hook) {
    auto* native = dynamic_cast<SdlWindow*>(&window);
    if (native == nullptr) {
        throw std::invalid_argument("set_ui_event_hook: not a Mac window");
    }
    native->set_ui_hook(std::move(hook));
}

SDL_Window* sdl_window(Window& window) {
    auto* native = dynamic_cast<SdlWindow*>(&window);
    if (native == nullptr) {
        throw std::invalid_argument("sdl_window: not a Mac window");
    }
    return native->handle();
}

DisplayInfo display_info(const Window& window) {
    const auto* native = dynamic_cast<const SdlWindow*>(&window);
    if (native == nullptr) {
        throw std::invalid_argument("display_info: not a Mac window");
    }
    return native->display_info();
}

} // namespace sdl

} // namespace aurore::platform
