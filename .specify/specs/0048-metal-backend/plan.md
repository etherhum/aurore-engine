# Plan: 0048 - Native Metal backend

Status: APPROVED (2026-12-23) — [decision batch](spec.md#decisions), [ADR-0051](../../../docs/decisions/ADR-0051-metal-backend.md)

## Boundary

- New private code in `engine/rhi/metal/src/` (`metal_*.cpp`, `metal_*.hpp` and one `.mm` for the window's layer), target `aurore_rhi_metal`, built on
  Apple only and linked privately to metal-cpp, Metal, QuartzCore, Foundation and AppKit. The umbrella `aurore_engine` links it on the Mac as it links Vulkan on Windows.
- Shared code changes only in T001 to T003: Slang records, reflection, `rhi/bind_group.hpp`, `rhi/shader.hpp` and the GPU tests.
- The renderer, the render graph and the editor do not change. If a Metal task needs that, it stops (ADR-0051).

## Design

- **Ownership.** `NS::SharedPtr` for every owned object, one autorelease pool per frame. The metal-cpp implementation macros live in one source file, as VMA's do.
- **Frames.** One `MTL4CommandQueue`, one allocator and one ring per frame slot, one shared event as the timeline. It replaces fences for frame reuse,
  uploads and deferred destruction.
- **Binding.** An argument table per stage. A parameter block is written into the frame's ring as 8-byte handles and addresses, in the order reflection
  gives. Push constants go through the same ring. Vertex bindings take the top of the 31 buffer slots.
- **Residency.** One set for the device, attached to the queue and updated when resources are created and really destroyed.
- **Barriers.** `ResourceState` maps to stages and visibility as `vulkan_barriers.cpp` does. Metal has no image layout, so a transition is a
  stage barrier or nothing. Only the graph's order is trusted: resources are untracked.
- **Clip space.** Handled in one place in the backend, by the method T004 proves.
- **Errors.** Validation messages reach the engine log under one backend-neutral category that the tests can read.

## Order

1. T001 to T003 on Windows: the shared contract and the portable suite, proven on Vulkan first.
2. T004 on the Mac: the unknowns, measured before any design rests on them.
3. T005 to T010 on the Mac: device, resources, pipelines, binding, synchronization, then the UI renderer. Each one turns more of the suite on.
4. T011: convergence on both hosts.

T001, T002 and T003 can all run before the Mac is available. T004 needs none of them.

## Validation

- **W.** `./scripts/dev.ps1 configure`, `build` and the affected `test -Label`; the hidden `[gpu]` cases on the RX 7900 XTX.
- **G.** The nine golden cases on Windows, zero changed pixels, logs read through teardown ([live-editor-check](../../../.agents/procedures/live-editor-check.md)).
- **M.** `scripts/dev.sh configure`, `build`, `test` and `tidy` with `macos-debug`, and `macos-asan` for lifetime work.
- **MG.** The hidden `[gpu]` cases on the M2 Pro with `MTL_DEBUG_LAYER=1` and `MTL_SHADER_VALIDATION=1`: all pass, no message.
- **P.** State checks, and the scope and inventory fixtures when paths or cases move.

## Human demo

1. On the M2 Pro, `scripts/dev.sh build`, then `build/macos-debug/samples/triangle_demo/triangle_demo`: a window with a red, green and blue
   triangle, red at the top as on Windows. Resize it, change its display scale, press Escape. The log names the Metal device and shows no validation message.
2. The same machine: the hidden `[gpu]` cases, with their count beside the one of Windows.
3. On Windows, `aurore golden compare`: nine cases, zero changed pixels.

Caveats: a real Mac and a user session are needed. No scene, editor or image parity on the Mac before M48 and M49.
