// The Mac window backend (spec 0047 R4, 0047:T009), through SDL's real event queue. The visible
// cases use SDL's dummy video driver and a virtual gamepad: no display and no hardware. The
// hidden [gui] cases open a real AppKit window and need a user session:
//   aurore_platform_tests "[gui]"

#include <aurore/platform/input.hpp>
#include <aurore/platform/sdl_display_info.hpp>
#include <aurore/platform/sdl_ui_hook.hpp>
#include <aurore/platform/window.hpp>

#include <SDL3/SDL.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <thread>

using namespace aurore::platform;

namespace {

// One window of the dummy driver, shown and focused, and its input.
struct TestWindow {
    InputSystem input;
    std::unique_ptr<Window> window;

    explicit TestWindow(const char* driver = "dummy", bool hidden = false) {
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, driver);
        window = Window::create({.width = 640, .height = 480, .hidden = hidden}, input);
        pump();
    }

    const InputState& pump() {
        input.begin_frame();
        window->pump_events();
        return input.state();
    }

    // The engine's window: the only one SDL has in these cases.
    static SDL_Window* native() {
        int count = 0;
        SDL_Window** windows = SDL_GetWindows(&count);
        REQUIRE(count == 1);
        SDL_Window* window = windows[0];
        SDL_free(windows);
        return window;
    }
};

void push_key(SDL_Scancode scancode, bool down) {
    SDL_Event event{};
    event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    event.key.windowID = SDL_GetWindowID(TestWindow::native());
    event.key.scancode = scancode;
    event.key.down = down;
    REQUIRE(SDL_PushEvent(&event));
}

void push_window_event(SDL_EventType type) {
    SDL_Event event{};
    event.type = type;
    event.window.windowID = SDL_GetWindowID(TestWindow::native());
    REQUIRE(SDL_PushEvent(&event));
}

// A gamepad without hardware, driven through SDL's own joystick code.
class VirtualGamepad {
public:
    VirtualGamepad() {
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        id_ = SDL_AttachVirtualJoystick(&desc);
        REQUIRE(id_ != 0);
        joystick_ = SDL_OpenJoystick(id_);
        REQUIRE(joystick_ != nullptr);
    }
    ~VirtualGamepad() {
        unplug();
    }
    VirtualGamepad(const VirtualGamepad&) = delete;
    VirtualGamepad& operator=(const VirtualGamepad&) = delete;

    void axis(SDL_GamepadAxis axis, Sint16 value) {
        REQUIRE(SDL_SetJoystickVirtualAxis(joystick_, axis, value));
    }
    void button(SDL_GamepadButton button, bool down) {
        REQUIRE(SDL_SetJoystickVirtualButton(joystick_, button, down));
    }
    void unplug() {
        if (joystick_ != nullptr) {
            SDL_CloseJoystick(joystick_);
            SDL_DetachVirtualJoystick(id_);
            joystick_ = nullptr;
        }
    }

private:
    SDL_JoystickID id_ = 0;
    SDL_Joystick* joystick_ = nullptr;
};

} // namespace

TEST_CASE("The Mac window routes one pump's events in order", "[platform][sdl]") {
    TestWindow test;
    CHECK(test.window->geometry().logical == Extent{640, 480});
    CHECK(test.window->has_focus());
    CHECK(sdl::sdl_window(*test.window) == TestWindow::native());

    push_key(SDL_SCANCODE_SPACE, true);
    push_key(SDL_SCANCODE_SPACE, false);
    push_key(SDL_SCANCODE_W, true);
    SDL_Event text{};
    text.type = SDL_EVENT_TEXT_INPUT;
    text.text.windowID = SDL_GetWindowID(TestWindow::native());
    text.text.text = "\u00E9";
    REQUIRE(SDL_PushEvent(&text));

    const InputState& state = test.pump();
    CHECK(state.was_pressed(Key::Space));
    CHECK(state.was_released(Key::Space));
    CHECK_FALSE(state.is_down(Key::Space));
    CHECK(state.is_down(Key::W));
    CHECK(state.text() == std::u32string_view(U"\u00E9"));

    // Focus loss: nothing stays held (ADR-0027 section 1).
    push_window_event(SDL_EVENT_WINDOW_FOCUS_LOST);
    test.pump();
    CHECK(test.input.state().was_released(Key::W));
    CHECK_FALSE(test.input.state().is_down(Key::W));
}

// The dummy driver cannot minimize: the [gui] case covers it.
TEST_CASE("The Mac window follows a resize", "[platform][sdl]") {
    TestWindow test;
    REQUIRE(SDL_SetWindowSize(TestWindow::native(), 800, 600));
    test.pump();
    CHECK(test.window->geometry().logical == Extent{800, 600});
    CHECK(test.window->pixel_size() == Extent{800, 600});
}

TEST_CASE("The Mac display diagnostic follows the window", "[platform][sdl]") {
    TestWindow test;
    REQUIRE(SDL_SetWindowPosition(TestWindow::native(), 30, 40));
    test.pump();
    const sdl::DisplayInfo before = sdl::display_info(*test.window);
    CHECK(before.window_x == 30);
    CHECK(before.window_y == 40);
    CHECK_FALSE(before.display.empty());
    CHECK_FALSE(before.display_size.empty());
    CHECK(before.pixel_density == test.window->geometry().pixel_scale());
    CHECK(before.content_scale > 0.0F);
    CHECK(sdl::display_info(*test.window) == before);

    REQUIRE(SDL_SetWindowPosition(TestWindow::native(), 70, 90));
    test.pump();
    const sdl::DisplayInfo after = sdl::display_info(*test.window);
    CHECK(after.window_x == 70);
    CHECK(after.window_y == 90);
    CHECK(after.display == before.display);
}

TEST_CASE("The Mac window reports a close request once asked", "[platform][sdl]") {
    TestWindow test;
    CHECK_FALSE(test.window->should_close());
    SECTION("the close button") {
        push_window_event(SDL_EVENT_WINDOW_CLOSE_REQUESTED);
    }
    SECTION("Cmd+Q") {
        SDL_Event quit{};
        quit.type = SDL_EVENT_QUIT;
        REQUIRE(SDL_PushEvent(&quit));
    }
    CHECK_FALSE(test.window->should_close());
    test.pump();
    CHECK(test.window->should_close());
    // The program asks first: the request is forgotten, and the next one counts again.
    test.window->cancel_close();
    test.pump();
    CHECK_FALSE(test.window->should_close());
    test.window->request_close();
    CHECK(test.window->should_close());
}

TEST_CASE("The Mac window shows the title it is given", "[platform][sdl]") {
    TestWindow test;
    test.window->set_title("sc\xC3\xA8ne.json* - Aurore");
    int count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    REQUIRE(count == 1);
    CHECK(std::string_view(SDL_GetWindowTitle(windows[0])) == "sc\xC3\xA8ne.json* - Aurore");
    SDL_free(static_cast<void*>(windows));
}

TEST_CASE("The Mac UI hook sees every event first and can consume it", "[platform][sdl]") {
    TestWindow test;
    int keys = 0;
    bool consume = true;
    sdl::set_ui_event_hook(*test.window, [&](const SDL_Event& event) {
        keys += event.type == SDL_EVENT_KEY_DOWN ? 1 : 0;
        return consume;
    });
    push_key(SDL_SCANCODE_A, true);
    test.pump();
    CHECK(keys == 1);
    CHECK_FALSE(test.input.state().is_down(Key::A));

    consume = false;
    push_key(SDL_SCANCODE_A, true);
    test.pump();
    CHECK(keys == 2);
    CHECK(test.input.state().is_down(Key::A));

    sdl::set_ui_event_hook(*test.window, {});
    push_key(SDL_SCANCODE_D, true);
    test.pump();
    CHECK(keys == 2);
    CHECK(test.input.state().is_down(Key::D));
}

TEST_CASE("Events of a window the UI library opened reach only the hook", "[platform][sdl]") {
    TestWindow test;
    int keys = 0;
    sdl::set_ui_event_hook(*test.window, [&keys](const SDL_Event& event) {
        keys += event.type == SDL_EVENT_KEY_DOWN ? 1 : 0;
        return false;
    });
    SDL_Window* other = SDL_CreateWindow("panel", 100, 100, SDL_WINDOW_HIDDEN);
    REQUIRE(other != nullptr);
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.windowID = SDL_GetWindowID(other);
    event.key.scancode = SDL_SCANCODE_S;
    event.key.down = true;
    REQUIRE(SDL_PushEvent(&event));
    event.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    event.window.windowID = SDL_GetWindowID(other);
    REQUIRE(SDL_PushEvent(&event));
    test.pump();
    CHECK(keys == 1);
    CHECK_FALSE(test.input.state().is_down(Key::S));
    CHECK_FALSE(test.window->should_close());
    SDL_DestroyWindow(other);
}

TEST_CASE("The Mac window follows gamepads as they come and go", "[platform][sdl]") {
    TestWindow test;
    CHECK_FALSE(test.input.state().gamepad_connected());

    VirtualGamepad first;
    test.pump();
    REQUIRE(test.input.state().gamepad_connected());

    first.axis(SDL_GAMEPAD_AXIS_LEFTX, SDL_JOYSTICK_AXIS_MAX);
    first.axis(SDL_GAMEPAD_AXIS_LEFTY, SDL_JOYSTICK_AXIS_MIN); // pushed away from the player
    first.axis(SDL_GAMEPAD_AXIS_RIGHTY, 16384);
    first.button(SDL_GAMEPAD_BUTTON_SOUTH, true);
    test.pump();
    const InputState& state = test.input.state();
    CHECK(state.gamepad_axis(GamepadAxis::LeftX) == 1.0F);
    CHECK(state.gamepad_axis(GamepadAxis::LeftY) == 1.0F);
    CHECK(state.gamepad_axis(GamepadAxis::RightY) == Catch::Approx(-0.5F).margin(0.001));
    CHECK(state.was_gamepad_pressed(GamepadButton::South));
    CHECK_FALSE(state.is_gamepad_down(GamepadButton::East));
    first.button(SDL_GAMEPAD_BUTTON_EAST, true);
    test.pump();
    CHECK(state.was_gamepad_pressed(GamepadButton::East));

    // A second pad takes over when it is used, not when it is plugged in.
    VirtualGamepad second;
    test.pump();
    CHECK(state.gamepad_axis(GamepadAxis::LeftX) == 1.0F);
    second.axis(SDL_GAMEPAD_AXIS_RIGHTX, SDL_JOYSTICK_AXIS_MIN);
    test.pump();
    CHECK(state.gamepad_axis(GamepadAxis::RightX) == -1.0F);
    CHECK(state.gamepad_axis(GamepadAxis::LeftX) == 0.0F);
    CHECK(state.was_gamepad_released(GamepadButton::South));

    // Unplugging it returns to the first one, still held.
    second.unplug();
    test.pump();
    CHECK(state.gamepad_connected());
    CHECK(state.gamepad_axis(GamepadAxis::LeftX) == 1.0F);
    first.unplug();
    test.pump();
    CHECK_FALSE(state.gamepad_connected());
    CHECK(state.gamepad_axis(GamepadAxis::LeftX) == 0.0F);
    CHECK(state.was_gamepad_released(GamepadButton::South));
}

TEST_CASE("A refused capture leaves the cursor free", "[platform][sdl]") {
    // The dummy driver has no relative mouse mode, so SDL refuses every capture.
    TestWindow test;
    test.window->capture_cursor(10, 10, 100, 100);
    CHECK_FALSE(test.window->cursor_captured());
    CHECK_FALSE(SDL_GetWindowRelativeMouseMode(TestWindow::native()));
    CHECK(SDL_GetWindowMouseRect(TestWindow::native()) == nullptr);
    test.window->release_cursor();
    CHECK_FALSE(test.window->cursor_captured());
}

TEST_CASE("The Mac backend allows one window at a time, on the main thread", "[platform][sdl]") {
    {
        TestWindow test;
        InputSystem input;
        CHECK_THROWS_AS(Window::create({.hidden = true}, input), std::runtime_error);
        // The refusal leaves the first window working.
        push_key(SDL_SCANCODE_W, true);
        CHECK(test.pump().is_down(Key::W));
        // No AppKit window behind the dummy driver.
        CHECK_FALSE(test.window->native_window().valid());
    }
    CHECK_FALSE(SDL_WasInit(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_EVENTS));

    // Destroyed, it makes room for another; none of its events are left.
    TestWindow again;
    CHECK_FALSE(again.input.state().is_down(Key::W));
    again.window.reset();

    bool refused = false;
    std::thread([&refused] {
        InputSystem input;
        try {
            static_cast<void>(Window::create({.hidden = true}, input));
        } catch (const std::runtime_error&) {
            refused = true;
        }
    }).join();
    CHECK(refused);
}

TEST_CASE("The Mac hook refuses a window of another backend", "[platform][sdl]") {
    struct OtherWindow final : Window {
        void pump_events() override {}
        bool should_close() const override {
            return false;
        }
        void request_close() override {}
        void cancel_close() override {}
        void set_title(const std::string& /*title*/) override {}
        WindowGeometry geometry() const override {
            return {};
        }
        NativeWindow native_window() const override {
            return {};
        }
        bool has_focus() const override {
            return false;
        }
        void capture_cursor(int /*x*/, int /*y*/, int /*width*/, int /*height*/) override {}
        void release_cursor() override {}
        bool cursor_captured() const override {
            return false;
        }
    } other;
    CHECK_THROWS_AS(sdl::set_ui_event_hook(other, {}), std::invalid_argument);
    CHECK_THROWS_AS(sdl::display_info(other), std::invalid_argument);
}

TEST_CASE("A real Mac window captures, resizes and minimizes", "[.][gui]") {
    TestWindow test("cocoa");
    const auto settle = [&test](const auto& done) {
        for (int i = 0; i < 300 && !done(); ++i) {
            test.pump();
            SDL_Delay(10);
        }
        return done();
    };
    REQUIRE(settle([&] { return test.window->has_focus(); }));
    const NativeWindow native = test.window->native_window();
    CHECK(native.kind == NativeWindowKind::Cocoa);
    CHECK(native.valid());

    const float scale = test.window->geometry().pixel_scale();
    CHECK(test.window->geometry().logical == Extent{640, 480});
    CHECK(test.window->pixel_size().width == static_cast<int>(640.0F * scale));
    CHECK(sdl::display_info(*test.window).pixel_density == scale);

    const auto capture = [&] {
        const Extent size = test.window->pixel_size();
        test.window->capture_cursor(size.width / 4, size.height / 4, size.width / 2,
                                    size.height / 2);
        REQUIRE(test.window->cursor_captured());
        REQUIRE(SDL_GetWindowRelativeMouseMode(TestWindow::native()));
        const SDL_Rect* confined = SDL_GetWindowMouseRect(TestWindow::native());
        REQUIRE(confined != nullptr);
        CHECK(confined->x == 160);
        CHECK(confined->w == 320);
    };
    const auto released = [&] { return !test.window->cursor_captured(); };

    capture();
    test.window->release_cursor();
    CHECK(released());
    CHECK_FALSE(SDL_GetWindowRelativeMouseMode(TestWindow::native()));
    CHECK(SDL_GetWindowMouseRect(TestWindow::native()) == nullptr);

    capture();
    REQUIRE(SDL_SetWindowSize(TestWindow::native(), 640, 500));
    CHECK(settle(released));
    CHECK(test.window->geometry().logical == Extent{640, 500});

    capture();
    int x = 0;
    int y = 0;
    SDL_GetWindowPosition(TestWindow::native(), &x, &y);
    REQUIRE(SDL_SetWindowPosition(TestWindow::native(), x + 40, y + 40));
    CHECK(settle(released));
    CHECK(sdl::display_info(*test.window).window_x == x + 40);
    CHECK(sdl::display_info(*test.window).window_y == y + 40);

    capture();
    REQUIRE(SDL_MinimizeWindow(TestWindow::native()));
    CHECK(settle(released));
    CHECK(settle([&] { return test.window->pixel_size().empty(); }));
    REQUIRE(SDL_RestoreWindow(TestWindow::native()));
    CHECK(settle([&] { return !test.window->pixel_size().empty(); }));
    CHECK(test.window->geometry().logical == Extent{640, 500});
}
