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

namespace aurore::platform {

namespace {

constexpr const wchar_t* kWindowClassName = L"AuroreWindowClass";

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

        ShowWindow(hwnd_, SW_SHOW);
        UpdateWindow(hwnd_);
    }

    ~Win32Window() override {
        if (hwnd_ != nullptr) {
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

private:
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
            should_close_ = true;
            return 0;

        case WM_SIZE:
            width_ = LOWORD(lparam);
            height_ = HIWORD(lparam);
            return 0;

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
};

std::unique_ptr<Window> Window::create(const WindowDesc& desc, InputSystem& input) {
    return std::make_unique<Win32Window>(desc, input);
}

} // namespace aurore::platform
