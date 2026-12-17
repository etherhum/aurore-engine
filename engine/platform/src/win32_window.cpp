#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define UNICODE
#define _UNICODE
#include <windows.h>

#include <aurore/core/logging.hpp>
#include <aurore/platform/window.hpp>

#include <mutex>
#include <string>
#include <windowsx.h>

#include "win32_gamepad.hpp"

namespace aurore::platform {

namespace {

constexpr const wchar_t* kWindowClassName = L"AuroreWindowClass";
constexpr USHORT kGenericDesktopPage = 0x01; // HID_USAGE_PAGE_GENERIC
constexpr USHORT kMouseUsage = 0x02;         // HID_USAGE_GENERIC_MOUSE

std::wstring to_wide(const std::string& utf8) {
    if (utf8.empty()) {
        return {};
    }
    const int size =
        MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), nullptr, 0);
    std::wstring wide(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), wide.data(), size);
    return wide;
}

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
    default:
        return Key::Unknown;
    }
}

} // namespace

class Win32Window final : public Window {
public:
    Win32Window(const WindowDesc& desc, InputSystem& input)
        : input_(input), width_(desc.width), height_(desc.height) {
        register_class_once();

        const std::wstring wide_title = to_wide(desc.title);

        hwnd_ = CreateWindowExW(0, kWindowClassName, wide_title.c_str(), WS_OVERLAPPEDWINDOW,
                                CW_USEDEFAULT, CW_USEDEFAULT, desc.width, desc.height, nullptr,
                                nullptr, GetModuleHandleW(nullptr), this);

        if (hwnd_ == nullptr) {
            AURORE_LOG_ERROR("Platform", "CreateWindowExW failed (GetLastError={})",
                             GetLastError());
            return;
        }

        register_raw_mouse();

        if (!desc.hidden) {
            ShowWindow(hwnd_, SW_SHOW);
            UpdateWindow(hwnd_);
        } else {
            // A hidden window may never receive the initial WM_SIZE.
            RECT client{};
            if (GetClientRect(hwnd_, &client)) {
                width_ = client.right;
                height_ = client.bottom;
            }
        }
    }

    ~Win32Window() override {
        release_cursor();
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
        return should_close_;
    }
    void request_close() override {
        should_close_ = true;
    }

    [[nodiscard]] int width() const override {
        return width_;
    }
    [[nodiscard]] int height() const override {
        return height_;
    }

    [[nodiscard]] void* native_handle() const override {
        return static_cast<void*>(hwnd_);
    }

    void set_message_hook(RawMessageHook hook) override {
        message_hook_ = std::move(hook);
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
        input_.on_mouse_relative(static_cast<float>(raw.data.mouse.lLastX),
                                 static_cast<float>(raw.data.mouse.lLastY));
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
        if (message_hook_ &&
            message_hook_(static_cast<void*>(hwnd), static_cast<std::uint32_t>(msg),
                          static_cast<std::uintptr_t>(wparam),
                          static_cast<std::intptr_t>(lparam))) {
            return 0;
        }

        switch (msg) {
        case WM_CLOSE:
            release_cursor();
            should_close_ = true;
            return 0;

        case WM_SIZE:
            // A new size or a minimize leaves the clip rectangle stale: release (ADR-0027
            // section 3); the owner notices through cursor_captured().
            release_cursor();
            width_ = LOWORD(lparam);
            height_ = HIWORD(lparam);
            return 0;

        case WM_MOVE:
            release_cursor();
            return DefWindowProcW(hwnd, msg, wparam, lparam);

        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            input_.on_key_event(key_from_vk(wparam), true);
            return 0;

        case WM_KEYUP:
        case WM_SYSKEYUP:
            input_.on_key_event(key_from_vk(wparam), false);
            return 0;

        case WM_MOUSEMOVE:
            input_.on_mouse_move(static_cast<float>(static_cast<short>(LOWORD(lparam))),
                                 static_cast<float>(static_cast<short>(HIWORD(lparam))));
            return 0;

        case WM_LBUTTONDOWN:
            input_.on_mouse_button(MouseButton::Left, true);
            return 0;
        case WM_LBUTTONUP:
            input_.on_mouse_button(MouseButton::Left, false);
            return 0;
        case WM_RBUTTONDOWN:
            input_.on_mouse_button(MouseButton::Right, true);
            return 0;
        case WM_RBUTTONUP:
            input_.on_mouse_button(MouseButton::Right, false);
            return 0;
        case WM_MBUTTONDOWN:
            input_.on_mouse_button(MouseButton::Middle, true);
            return 0;
        case WM_MBUTTONUP:
            input_.on_mouse_button(MouseButton::Middle, false);
            return 0;

        case WM_MOUSEWHEEL:
            input_.on_mouse_scroll(static_cast<float>(GET_WHEEL_DELTA_WPARAM(wparam)) /
                                   static_cast<float>(WHEEL_DELTA));
            return 0;

        case WM_INPUT:
            handle_raw_input(lparam);
            // DefWindowProc must still run for WM_INPUT so the system can
            // clean up the raw input data.
            return DefWindowProcW(hwnd, msg, wparam, lparam);

        case WM_KILLFOCUS:
            // Alt+Tab, a click in another window, minimizing: nothing stays
            // held (ADR-0027 section 1).
            input_.on_focus_lost();
            release_cursor();
            return DefWindowProcW(hwnd, msg, wparam, lparam);

        default:
            return DefWindowProcW(hwnd, msg, wparam, lparam);
        }
    }

    HWND hwnd_ = nullptr;
    InputSystem& input_;
    int width_;
    int height_;
    bool should_close_ = false;
    RawMessageHook message_hook_;
    GameInputGamepad gamepad_;
    bool cursor_captured_ = false;
    bool cursor_hidden_ = false;
};

std::unique_ptr<Window> Window::create(const WindowDesc& desc, InputSystem& input) {
    return std::make_unique<Win32Window>(desc, input);
}

} // namespace aurore::platform
