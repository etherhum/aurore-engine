#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define UNICODE
#define _UNICODE
#include <windows.h>

#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>
#include <aurore/platform/events.hpp>
#include <aurore/platform/win32_ui_hook.hpp>
#include <aurore/platform/window.hpp>

#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>
#include <windowsx.h>

#include "win32_gamepad.hpp"

namespace aurore::platform {

namespace {

constexpr const wchar_t* kWindowClassName = L"AuroreWindowClass";
constexpr USHORT kGenericDesktopPage = 0x01; // HID_USAGE_PAGE_GENERIC
constexpr USHORT kMouseUsage = 0x02;         // HID_USAGE_GENERIC_MOUSE

Key key_from_vk(WPARAM vk) {
    switch (vk) {
    case 'W':
        return Key::W;
    case 'A':
        return Key::A;
    case 'S':
        return Key::S;
    case 'D':
        return Key::D;
    case 'G':
        return Key::G;
    case 'H':
        return Key::H;
    case 'J':
        return Key::J;
    case 'K':
        return Key::K;
    case VK_SPACE:
        return Key::Space;
    case VK_ESCAPE:
        return Key::Escape;
    case VK_UP:
        return Key::Up;
    case VK_DOWN:
        return Key::Down;
    case VK_LEFT:
        return Key::Left;
    case VK_RIGHT:
        return Key::Right;
    case 'P':
        return Key::P;
    case VK_CONTROL:
        return Key::Control;
    case VK_SHIFT:
        return Key::Shift;
    default:
        return Key::Unknown;
    }
}

// Client sizes are in pixels; `dpi` is what the window's display asks for. A process that is not
// DPI aware always gets 96, so both sizes are equal: Windows stretches what it draws.
WindowGeometry geometry_from_client(int width, int height, UINT dpi) {
    const auto logical = [dpi](int pixels) {
        return MulDiv(pixels, USER_DEFAULT_SCREEN_DPI, static_cast<int>(dpi));
    };
    return WindowGeometry{.logical = {.width = logical(width), .height = logical(height)},
                          .pixels = {.width = width, .height = height}};
}

} // namespace

class Win32Window final : public Window {
public:
    Win32Window(const WindowDesc& desc, InputSystem& input)
        : input_(input),
          events_(input, geometry_from_client(desc.width, desc.height, USER_DEFAULT_SCREEN_DPI)) {
        register_class_once();

        const std::wstring wide_title = core::utf8_to_wide(desc.title);

        hwnd_ = CreateWindowExW(0, kWindowClassName, wide_title.c_str(), WS_OVERLAPPEDWINDOW,
                                CW_USEDEFAULT, CW_USEDEFAULT, desc.width, desc.height, nullptr,
                                nullptr, GetModuleHandleW(nullptr), this);

        if (hwnd_ == nullptr) {
            AURORE_LOG_ERROR("Platform", "CreateWindowExW failed (GetLastError={})",
                             GetLastError());
            return;
        }

        register_raw_mouse();

        // The display is known only now; the asked size is in window units, as on a Mac.
        dpi_ = GetDpiForWindow(hwnd_);
        if (dpi_ != USER_DEFAULT_SCREEN_DPI) {
            const auto pixels = [this](int units) {
                return MulDiv(units, static_cast<int>(dpi_), USER_DEFAULT_SCREEN_DPI);
            };
            SetWindowPos(hwnd_, nullptr, 0, 0, pixels(desc.width), pixels(desc.height),
                         SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        }

        if (!desc.hidden) {
            ShowWindow(hwnd_, SW_SHOW);
            UpdateWindow(hwnd_);
        } else {
            // A hidden window may never receive the initial WM_SIZE.
            RECT client{};
            if (GetClientRect(hwnd_, &client)) {
                static_cast<void>(events_.dispatch(ResizeEvent{
                    .geometry = geometry_from_client(client.right, client.bottom, dpi_)}));
            }
        }
    }

    ~Win32Window() override {
        release_cursor();
        // Nothing the hook calls into may run during DestroyWindow's own messages.
        ui_hook_ = nullptr;
        if (hwnd_ != nullptr) {
            unregister_raw_mouse();
            DestroyWindow(hwnd_);
            hwnd_ = nullptr;
        }
    }

    Win32Window(const Win32Window&) = delete;
    Win32Window& operator=(const Win32Window&) = delete;

    void pump_events() override {
        MSG msg{};
        while (PeekMessageW(&msg, hwnd_, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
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
        if (IsIconic(hwnd_) != FALSE) {
            ShowWindow(hwnd_, SW_RESTORE);
        }
    }
    void set_title(const std::string& title) override {
        SetWindowTextW(hwnd_, core::utf8_to_wide(title).c_str());
    }

    [[nodiscard]] WindowGeometry geometry() const override {
        return events_.geometry();
    }

    [[nodiscard]] NativeWindow native_window() const override {
        if (hwnd_ == nullptr) {
            return {};
        }
        return NativeWindow{.kind = NativeWindowKind::Win32,
                            .window = static_cast<void*>(hwnd_),
                            .instance = static_cast<void*>(GetModuleHandleW(nullptr))};
    }

    void set_ui_hook(win32::UiMessageHook hook) {
        ui_hook_ = std::move(hook);
    }

    [[nodiscard]] bool has_focus() const override {
        return hwnd_ != nullptr && GetFocus() == hwnd_;
    }

    void capture_cursor(int x, int y, int width, int height) override {
        if (hwnd_ == nullptr || width <= 0 || height <= 0 || !has_focus()) {
            return;
        }
        POINT top_left{x, y};
        POINT bottom_right{x + width, y + height};
        if (ClientToScreen(hwnd_, &top_left) == FALSE ||
            ClientToScreen(hwnd_, &bottom_right) == FALSE) {
            return;
        }
        const RECT clip{top_left.x, top_left.y, bottom_right.x, bottom_right.y};
        if (ClipCursor(&clip) == FALSE) {
            AURORE_LOG_WARN("Platform", "ClipCursor failed (GetLastError={}): mouse not captured",
                            GetLastError());
            return;
        }
        if (!cursor_hidden_) {
            // ShowCursor keeps a display counter: one hide here, one show in release_cursor().
            ShowCursor(FALSE);
            cursor_hidden_ = true;
        }
        cursor_captured_ = true;
    }

    void release_cursor() override {
        if (!cursor_captured_) {
            return;
        }
        ClipCursor(nullptr);
        if (cursor_hidden_) {
            ShowCursor(TRUE);
            cursor_hidden_ = false;
        }
        cursor_captured_ = false;
    }

    [[nodiscard]] bool cursor_captured() const override {
        return cursor_captured_;
    }

private:
    // Relative mouse motion through Raw Input (spec 0030 T001, ADR-0027
    // section 1). Flags 0: WM_INPUT arrives only while this window is in
    // the foreground and the legacy WM_MOUSEMOVE/button messages keep
    // flowing, so the absolute cursor and every existing consumer are
    // unchanged. A failure only loses relative motion; it is logged once.
    void register_raw_mouse() const {
        RAWINPUTDEVICE device{};
        device.usUsagePage = kGenericDesktopPage;
        device.usUsage = kMouseUsage;
        device.dwFlags = 0;
        device.hwndTarget = hwnd_;
        if (RegisterRawInputDevices(&device, 1, sizeof(RAWINPUTDEVICE)) == FALSE) {
            AURORE_LOG_WARN("Platform",
                            "RegisterRawInputDevices failed (GetLastError={}): no relative "
                            "mouse motion",
                            GetLastError());
        }
    }

    // The registration is per process: remove it so it never targets a
    // destroyed window (a later window registers again).
    static void unregister_raw_mouse() {
        RAWINPUTDEVICE device{};
        device.usUsagePage = kGenericDesktopPage;
        device.usUsage = kMouseUsage;
        device.dwFlags = RIDEV_REMOVE;
        device.hwndTarget = nullptr;
        RegisterRawInputDevices(&device, 1, sizeof(RAWINPUTDEVICE));
    }

    // One gamepad poll per frame, after the messages (spec 0030 T002,
    // ADR-0027 section 2). In the background the pad reads idle, like the
    // keyboard after WM_KILLFOCUS. Each connection change is logged once.
    void poll_gamepad() {
        const bool foreground = hwnd_ != nullptr && GetForegroundWindow() == hwnd_;
        switch (input_.on_gamepad(gamepad_.poll(foreground))) {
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

    // Applies one portable event; releases a capture the event made stale.
    void route(const WindowEvent& event) {
        if (events_.dispatch(event)) {
            release_cursor();
        }
    }

    void handle_raw_input(LPARAM lparam) {
        RAWINPUT raw{};
        UINT size = sizeof(raw);
        const UINT read = GetRawInputData(reinterpret_cast<HRAWINPUT>(lparam), RID_INPUT, &raw,
                                          &size, sizeof(RAWINPUTHEADER));
        if (read == static_cast<UINT>(-1) || read == 0U || raw.header.dwType != RIM_TYPEMOUSE) {
            return;
        }
        // Absolute reports (tablets, remote desktop) carry positions, not
        // motion; they are left to WM_MOUSEMOVE.
        if ((raw.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE) != 0) {
            return;
        }
        route(RelativeMotionEvent{.dx = static_cast<float>(raw.data.mouse.lLastX),
                                  .dy = static_cast<float>(raw.data.mouse.lLastY)});
    }

    static void register_class_once() {
        static std::once_flag flag;
        std::call_once(flag, [] {
            WNDCLASSEXW wc{};
            wc.cbSize = sizeof(WNDCLASSEXW);
            wc.style = CS_HREDRAW | CS_VREDRAW;
            wc.lpfnWndProc = &Win32Window::wnd_proc;
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            wc.lpszClassName = kWindowClassName;
            RegisterClassExW(&wc);
        });
    }

    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
        Win32Window* self = nullptr;

        if (msg == WM_NCCREATE) {
            auto* create_struct = reinterpret_cast<CREATESTRUCTW*>(lparam);
            self = static_cast<Win32Window*>(create_struct->lpCreateParams);
            if (self != nullptr) {
                self->hwnd_ = hwnd;
            }
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            return DefWindowProcW(hwnd, msg, wparam, lparam);
        }

        self = reinterpret_cast<Win32Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (self != nullptr) {
            return self->handle_message(hwnd, msg, wparam, lparam);
        }

        return DefWindowProcW(hwnd, msg, wparam, lparam);
    }

    LRESULT handle_message(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
        if (ui_hook_ && ui_hook_(win32::Message{.hwnd = static_cast<void*>(hwnd),
                                                .msg = static_cast<std::uint32_t>(msg),
                                                .wparam = static_cast<std::uintptr_t>(wparam),
                                                .lparam = static_cast<std::intptr_t>(lparam)})) {
            return 0;
        }

        switch (msg) {
        case WM_CLOSE:
            route(CloseEvent{});
            return 0;

        case WM_SIZE:
            // A new size or a minimize (0 x 0) also releases the capture (ADR-0027 section 3);
            // the owner notices through cursor_captured().
            route(ResizeEvent{.geometry =
                                  geometry_from_client(LOWORD(lparam), HIWORD(lparam), dpi_)});
            return 0;

        case WM_DPICHANGED: {
            // The window moved to a display of another scale, or its scale changed. Windows
            // suggests the rectangle that keeps its size in window units.
            dpi_ = HIWORD(wparam);
            const RECT& to = *reinterpret_cast<const RECT*>(lparam);
            SetWindowPos(hwnd, nullptr, to.left, to.top, to.right - to.left, to.bottom - to.top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            // The same number of pixels sends no WM_SIZE, but they are other units now.
            RECT client{};
            if (IsIconic(hwnd) == FALSE && GetClientRect(hwnd, &client) != FALSE) {
                route(ResizeEvent{.geometry =
                                      geometry_from_client(client.right, client.bottom, dpi_)});
            }
            return 0;
        }

        case WM_MOVE:
            route(MoveEvent{});
            return DefWindowProcW(hwnd, msg, wparam, lparam);

        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            route(KeyEvent{.key = key_from_vk(wparam), .down = true});
            // The system closes a window on Alt+F4 only when it gets the keys with Alt, but then
            // Alt alone opens the system menu. A held key asks once.
            if (msg == WM_SYSKEYDOWN && wparam == VK_F4 &&
                (HIWORD(lparam) & (KF_ALTDOWN | KF_REPEAT)) == KF_ALTDOWN) {
                route(CloseEvent{});
            }
            return 0;

        case WM_KEYUP:
        case WM_SYSKEYUP:
            route(KeyEvent{.key = key_from_vk(wparam), .down = false});
            return 0;

        case WM_CHAR:
            // Text, apart from the keys (TranslateMessage makes it from the key messages).
            if (const auto code_point = text_.push(static_cast<char16_t>(wparam))) {
                route(TextEvent{.code_point = *code_point});
            }
            return 0;

        case WM_MOUSEMOVE:
            route(PointerMoveEvent{.x = static_cast<float>(GET_X_LPARAM(lparam)),
                                   .y = static_cast<float>(GET_Y_LPARAM(lparam))});
            return 0;

        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
            route(PointerButtonEvent{.button = MouseButton::Left, .down = msg == WM_LBUTTONDOWN});
            return 0;
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP:
            route(PointerButtonEvent{.button = MouseButton::Right, .down = msg == WM_RBUTTONDOWN});
            return 0;
        case WM_MBUTTONDOWN:
        case WM_MBUTTONUP:
            route(PointerButtonEvent{.button = MouseButton::Middle, .down = msg == WM_MBUTTONDOWN});
            return 0;

        case WM_MOUSEWHEEL:
            route(ScrollEvent{.delta = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wparam)) /
                                       static_cast<float>(WHEEL_DELTA)});
            return 0;

        case WM_INPUT:
            handle_raw_input(lparam);
            // DefWindowProc must still run for WM_INPUT so the system can
            // clean up the raw input data.
            return DefWindowProcW(hwnd, msg, wparam, lparam);

        case WM_SETFOCUS:
            route(FocusEvent{.gained = true});
            return DefWindowProcW(hwnd, msg, wparam, lparam);

        case WM_KILLFOCUS:
            // Alt+Tab, a click in another window, minimizing: nothing stays
            // held and the capture ends (ADR-0027 sections 1 and 3).
            route(FocusEvent{.gained = false});
            return DefWindowProcW(hwnd, msg, wparam, lparam);

        default:
            return DefWindowProcW(hwnd, msg, wparam, lparam);
        }
    }

    HWND hwnd_ = nullptr;
    UINT dpi_ = USER_DEFAULT_SCREEN_DPI;
    InputSystem& input_;
    WindowEventRouter events_;
    Utf16TextDecoder text_;
    win32::UiMessageHook ui_hook_;
    GameInputGamepad gamepad_;
    bool cursor_captured_ = false;
    bool cursor_hidden_ = false;
};

std::unique_ptr<Window> Window::create(const WindowDesc& desc, InputSystem& input) {
    return std::make_unique<Win32Window>(desc, input);
}

namespace win32 {

void set_ui_message_hook(Window& window, UiMessageHook hook) {
    auto* native = dynamic_cast<Win32Window*>(&window);
    if (native == nullptr) {
        throw std::invalid_argument("set_ui_message_hook: not a Win32 window");
    }
    native->set_ui_hook(std::move(hook));
}

} // namespace win32

} // namespace aurore::platform
