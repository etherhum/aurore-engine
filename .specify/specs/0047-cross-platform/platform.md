# M46 research — window, input and dialogs

Planning slice at 1ff8b9a on Windows x64, 2026-12-21. See the [approved decisions](spec.md#decisions).

## Existing boundaries

- [ADR-0038](../../../docs/decisions/ADR-0038-agentic-foundation-program.md) reserves the Mac window and input decision for M46. Metal follows later.
- [Window](../../../engine/platform/include/aurore/platform/window.hpp) already hides SDK types, but its raw message hook encodes four Win32 parameters. [Application](../../../engine/platform/include/aurore/platform/application.hpp) owns input before the window and pumps events once per frame after clearing input edges.
- [Platform CMake](../../../engine/platform/CMakeLists.txt) selects three Windows sources and links five Windows libraries unconditionally. [The manifest](../../../vcpkg.json) requests GameInput. [ADR-0027](../../../docs/decisions/ADR-0027-input-actions.md) requires Win32 Raw Input and GameInput on Windows, click capture, release on focus loss and one action snapshot per tick.
- [EditorApp](../../../editor/editor_app.cpp) forwards messages to ImGui Win32. Four samples and the editor pass native handles into device creation. [Vulkan](../../../engine/rhi/vulkan/src/vulkan_device.cpp) casts the pointer to HWND. Passing an SDL pointer down that path would break Windows.
- The [pinned registry](../../../vcpkg-configuration.json) has [sdl3 3.4.12#0](https://github.com/microsoft/vcpkg/blob/b81cab76a175645e047601da8f982ad86bff1cc3/ports/sdl3/vcpkg.json). Checked the local vcpkg checkout with git show at that commit, including versions/baseline.json. The port allows non-UWP targets. No Mac build was attempted.

## Options

1. **Recommend SDL3 on Mac only** with a private AppKit dialog bridge. Scope the library to macOS and preserve Windows behaviour. The [SDL event pump](https://wiki.libsdl.org/SDL3/SDL_PollEvent) and [gamepad axes](https://wiki.libsdl.org/SDL3/SDL_GetGamepadAxis) reduce native device work. Cost includes a dependency and two event backends.
2. **Native Cocoa** with [AppKit windows](https://developer.apple.com/documentation/appkit/nswindow) and [Game Controller](https://developer.apple.com/documentation/gamecontroller/gccontroller). Avoid SDL, but own Objective-C++ event dispatch, relative mouse capture, keyboard layouts, gamepad lifecycle and input normalization.
3. **SDL3 on both** reduces platform differences over time. Replacing proven Windows input, native window consumers and ImGui event delivery would require an explicit ADR-0027 amendment and Windows hardware regression work.

## Proposed contracts and risks

- The owning main thread creates, pumps and tears down the window. Unregister UI hooks and destroy dependent surfaces before releasing the window. [SDL window properties](https://wiki.libsdl.org/SDL3/SDL_GetWindowProperties) expose an unretained NSWindow. Keep that borrow inside the Mac bridge. Keep SDK-specific UI events private to the editor adapter. Preserve IME and text events separately from game keys.
- [SDL high DPI](https://wiki.libsdl.org/SDL3/README-highdpi) and [window creation](https://wiki.libsdl.org/SDL3/SDL_CreateWindow) distinguish window coordinates and drawable pixels. Expose both sizes, refresh on resize, scale change and monitor move, and defer drawing at zero size. Convert absolute pointer and capture bounds once at the boundary. Keep relative motion separate. Verify Retina pick alignment with a rendered view once available.
- [Relative mode](https://wiki.libsdl.org/SDL3/SDL_SetWindowRelativeMouseMode) hides and confines the pointer to a focused window. [Mouse rectangles](https://wiki.libsdl.org/SDL3/SDL_SetWindowMouseRect) use window coordinates and do not grab on their own. Test the combination on macOS, reject failed capture, clear held state on focus loss and release on Escape, minimize, resize, move, close and destruction. Preserve edge events across a single pump. Normalize gamepad axes and apply the existing dead zone once.
- [File dialogs](../../../engine/platform/include/aurore/platform/file_dialog.hpp) block the owner and are parented. [SDL dialogs](https://wiki.libsdl.org/SDL3/SDL_ShowOpenFileDialog) return immediately and callbacks can run on another thread. Blocking the pump awaiting a callback risks deadlock. Prefer private [NSOpenPanel](https://developer.apple.com/documentation/appkit/nsopenpanel) and [NSSavePanel](https://developer.apple.com/documentation/appkit/nssavepanel) adapters. Verify parenting and event reentrancy. An asynchronous public dialog API would change Windows callers and lifetime rules.

## Candidate implementation tasks

- **Heavy, shared interface.** Read Window, Application, editor hooks, platform CMake and ADR-0027. Isolate Windows SDK integration, define geometry and native borrow lifetimes. Validate with CPU tests for edge ordering, size conversion and zero extents, Windows platform_demo and real editor focus, gamepad and resize checks.
- **Heavy, Mac window and input.** After the interface and Mac toolchain, read SDL or Apple sources above and [platform_demo](../../../samples/platform_demo/main.cpp). Test the adapter with synthetic events, then on the M2 Pro verify visible and hidden windows, scale, capture, focus, hotplug and clean shutdown. Physical gamepad and multi-display checks require hardware or recorded pending evidence.
- **Heavy, Mac dialogs.** After the Mac window, read file_dialog.hpp and [shared helpers](../../../engine/platform/src/file_dialog_args.cpp). Exercise UTF-8 paths, filters, initial directories, extension defaults, cancel and overwrite refusal in a temporary project on the live OS. A helper test alone cannot establish modality.
- Full Windows goldens and Vulkan logs apply to shared editor rendering changes. A Mac platform smoke can run before Metal. It cannot certify GPU rendering or editor parity.
