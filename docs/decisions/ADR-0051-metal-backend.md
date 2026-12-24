# ADR-0051: The native Metal backend

Status: ACCEPTED (2026-12-23)

[ADR-0052](ADR-0052-mac-editor-and-image-parity.md) amends Decision 1 on 2026-12-24: M48 takes over M49. What this page leaves to M49 is done in M48.

- **Research:** [0048 research](../../.specify/specs/0048-metal-backend/research.md).
- **Decision batch:** [0048 spec](../../.specify/specs/0048-metal-backend/spec.md#decisions), D1 to D7,
  answered by the human on 2026-12-23 and recorded there verbatim. D3 was delegated: "think with a long term AAA vision and chose the better option".
- **Extends:** [ADR-0002](ADR-0002-build-and-dependencies.md) (one dependency), [ADR-0038](ADR-0038-agentic-foundation-program.md) Decisions 1.6, 4 and 5, [ADR-0043](ADR-0043-backend-neutral-rhi.md),
  [ADR-0044](ADR-0044-graph-frame-pipeline.md) Decision 1.

## Context

The human chose a native Metal backend in ADR-0038. The RHI names no renderer feature, the Mac build produces Metal libraries and the
platform layer lends a Cocoa window. No Metal device exists. The target is an M2 Pro with 16 GB, and the engine already needs macOS 26.

## Problem

Which Metal API, language binding, queue model, shared contract and proof let the backend implement the RHI without a change in the renderer?

## Options

- **Stage:** the RHI and its proof first; also the Mac editor; or all three milestones at once.
- **API:** Metal 4; Metal 3; both.
- **Binding:** Objective-C++ with ARC; metal-cpp.
- **Async compute:** one queue now; a second queue now.
- **Proof:** one suite on both backends; separate Metal tests.
- **Shared contract:** one record layout and richer reflection; repair inside the backend.

## Decision

1. **Stages.** M47 delivers the backend, its conformance and the first triangle. M48 brings the scene renderer and the Mac editor, M49 sky, fog,
   terrain, vegetation and golden parity. Each is planned by its own `/objective`. M48 decides the image metric across backends (ADR-0040 Decision 3).
2. **Metal 4 only.** One `MTL4CommandQueue`, an allocator per frame slot, argument tables, untracked resources and explicit barriers from the render graph.
   No Metal 3 path. A need for one returns to the human.
3. **metal-cpp**, private to `engine/rhi/metal/src`: Apple's maintained C++ interface, Apache-2.0, a macOS-only overlay port pinned by commit.
   `NS::SharedPtr` owns objects and each frame has an autorelease pool. One Objective-C++ file attaches the layer to the window. No Apple type in a public header.
4. **One queue.** `async_compute` is false until a second queue is measured on the real frame (deferred by the human on 2026-12-24, 0049 R7). ADR-0044's second queue stays planned.
5. **One conformance suite** on the public `rhi::Device`, with the same expected values on both backends. Backend tests cover only what is private.
   It runs on real machines: CI proves the build, not the GPU (KI-0001).
6. **One shared contract.** `float3` in push-constant records is packed in the Slang source with explicit pads, which keeps the C++ offsets. `ShaderBindings`
   carries the push-constant slot, the thread-group size and slots per stage. The Vulkan goldens stay at zero changed pixels.
7. **Constitution.** Section 3 names Metal on macOS beside Vulkan, and section 6 asks for clean Metal API validation.

## Consequences

- The render graph's barriers get a second, stricter reader: nothing tracks hazards for it.
- Each RHI change now needs both backends or a recorded gap (ADR-0038 Decision 4).
- metal-cpp moves with each SDK: update its pin with Xcode.
- Macs before the Apple7 family stay unsupported, as Intel Macs already are.
- The Metal tasks need the human's Mac. Hosted Macs only build and run CPU tests.

## Rejected alternatives

- Metal 3: automatic tracking would hide a missing barrier, and the older binding model fits the RHI less.
- Both APIs: two command paths for one supported machine.
- Objective-C++ with ARC: no dependency, and the draft's recommendation. It would split the RHI between two languages for the life of the engine,
  while Apple and Epic both chose C++ for this use.
- Repairs inside the backend: a table of byte moves by record name is a second copy of the layouts.

## Future reconsideration criteria

- T004 contradicts a convention assumed here.
- A needed operation is missing or broken in Metal 4.
- A hosted Mac proves able to run the suite.
- M49 measures a gain from a second queue.
