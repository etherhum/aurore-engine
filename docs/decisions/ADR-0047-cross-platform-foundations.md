# ADR-0047: Cross-platform foundations on Apple Silicon

Status: ACCEPTED (2026-12-21)

[ADR-0054](ADR-0054-editor-interface.md) extends Decision 3 on 2026-12-24: the UI renderer also draws the shapes of our own widgets.

Human decision (2026-12-21, verbatim) “ok je valide”. Option A throughout [0047](../../.specify/specs/0047-cross-platform/spec.md#decisions).
Scope in [0047](../../.specify/specs/0047-cross-platform/spec.md#objective-and-decision-batch), D1–D4.
[Research and primary sources](../../.specify/specs/0047-cross-platform/research.md).

## Context

[ADR-0038](ADR-0038-agentic-foundation-program.md) chose native Metal and an M2 Pro with 16 GB.
M46 comes before Metal device work. The live Windows editor must continue to work throughout.
[ADR-0001](ADR-0001-cpp-standard-and-platform.md) and constitution §3 previously targeted only Windows.
This decision amends that platform boundary and extends [ADR-0043](ADR-0043-backend-neutral-rhi.md)
for library blobs and UI drawing. It keeps the Windows contracts of
[ADR-0027](ADR-0027-input-actions.md) and the transport policy of [ADR-0040](ADR-0040-agent-tooling.md).

## Problem

How can the Mac build and test portable engine and editor logic without Vulkan,
while Windows proves a common UI renderer and the Mac proves native tools and platform behavior?

## Options

- D1. Native arm64 AppleClang and libc++ for all portable CPU modules, or a smaller logic subset
  that postpones renderer planning and tooling coverage. The latter shortens bootstrap but moves integration risk into Metal.
- D2. SDL3 on Mac with native modal dialogs, native AppKit and GameController throughout on Mac,
  or SDL3 on both systems. Native code avoids a dependency at the cost of more input plumbing.
  A two-system replacement reopens the Raw Input and GameInput contract.
- D3. One ImGui renderer over generic RHI operations, or upstream per-backend renderers
  behind a facade. The latter reduces initial code but keeps two texture and command bridges
  and would change M46's agreed scope.
- D4. Port the CLI transport and native shader tools with a test endpoint before the Mac editor,
  or move their integration to M47. Deferral requires explicit changes to ADR-0040 and ADR-0043.

## Decision

The following choices apply to M46.

1. Keep Windows 11 primary and C++23. Add native arm64 macOS development on the current
   stable public release with a matching stable Xcode, AppleClang/libc++, Ninja, CMake and
   the pinned vcpkg registry. Record the tested OS, SDK, deployment target and compiler
   before locking presets. Require the operations actually used. Do not silently lower
   the language level, change the standard library or add an emulation layer.
   Separate backend-independent RHI code, CPU editor logic and tests from Vulkan and host entry points.
   Compile renderer logic against the neutral API, use existing fakes in CPU tests, and account for
   each genuinely OS-specific test on its own host. Keep Windows SPIR-V, GPU tests and editor.
2. Keep the existing Window and Application ownership model. Add a tagged borrowed native
   window at the surface boundary, platform-independent events, physical keys separate from
   text, and distinct logical and pixel extents. Keep SDK handles and raw GUI event delivery
   private to the adapters. Keep Win32, Raw Input and GameInput. Use pinned SDL3 on Mac
   only for window and input, with private Objective-C++ AppKit dialogs preserving the
   blocking contract. Pump on the main thread. Release input on focus loss and teardown,
   release dependent surfaces before the window, and apply scaling and dead zones once.
3. Keep ImGui and its platform adapters in the editor. Translate draw data to Slang,
   sampled images, checked 32-bit indices and frame-safe buffers. Add opt-in straight-alpha
   blending, scissor control and a submission-safe resource reuse contract if current
   completion information is insufficient. Preserve opaque defaults. Use opaque generation-checked
   image tokens for views, previews and font images. Handle atlas updates, reset callbacks,
   offsets, DPI, minimized frames, aborted recording and deferred destruction.
   Exercise this path on Windows Vulkan before retiring the old GUI renderer and unused
   native accessors. No ImGui dependency in engine modules.
4. Keep one shader source tree. On Mac use pinned native Slang, Xcode Metal tools and a
   distinct Metal library blob format with entry, permutation and reflection checks.
   Preserve the Metal source probe and backend-specific hot reload contract. Launch tools
   with argument vectors and captured diagnostics. Use native process and filesystem support
   behind private adapters. Use the existing job thread hook for Mac QoS, without changing
   the pool model. Provide a POSIX developer entry point and keep one implementation of
   state and delivery checks via PowerShell 7.
5. Preserve the same-user JSON-RPC contract. Use a short per-user private runtime directory
   with owner and mode checks, per-instance Unix domain endpoints and mutual peer UID checks
   before exchanging messages. Reject unsafe paths, stale or foreign endpoints, malformed
   or oversized frames and timeouts. Never unlink another instance's socket. Keep queued
   main-thread dispatch, existing limits and bounded shutdown. No TCP listener or elevated
   helper. Prove the Mac transport with a local test endpoint and CLI. Live editor commands
   require a real editor later.

## Consequences

The Mac can run CPU tests, tools and a window sample. A working macOS editor and Metal
image parity remain M47–M49 acceptance. The team owns the ImGui draw implementation,
Apple toolchain pinning and two platform adapters. Windows remains the visual reference.
A public format, backend or dependency change beyond these choices needs a new decision.

## Rejected alternatives

MoltenVK was already declined in ADR-0038. Copying generated layouts, linking Vulkan
to CPU tests or accepting MSL alone would conceal integration failures.
A public asynchronous file-dialog API would change existing callers and ownership.

## Future reconsideration criteria

Revisit if a required arm64 dependency fails the clean build, native input cannot match
capture or accessibility requirements, UI translation regresses measured frame cost,
or Metal compilation exposes a binding contract that needs a new design.
