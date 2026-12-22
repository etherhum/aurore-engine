#pragma once

#include <cstdint>

namespace aurore::platform {

// The native window kinds a platform backend can lend (ADR-0047 Decision 2).
enum class NativeWindowKind : std::uint8_t {
    None = 0,
    Win32, // window: HWND, instance: HINSTANCE
    Cocoa, // window: NSWindow* (the Mac backend, 0047:T009); instance unused
};

// A borrowed native window at the surface boundary (ADR-0047 Decision 2). It never owns
// anything: the platform Window keeps the native window alive, and whoever creates a
// surface from it (the RHI device) destroys that surface before the Window goes away.
// The pointers are opaque here so this header stays free of any SDK type; only the
// backend that understands `kind` casts them.
struct NativeWindow {
    NativeWindowKind kind = NativeWindowKind::None;
    void* window = nullptr;
    void* instance = nullptr;

    [[nodiscard]] bool valid() const noexcept {
        return kind != NativeWindowKind::None && window != nullptr;
    }
};

} // namespace aurore::platform
