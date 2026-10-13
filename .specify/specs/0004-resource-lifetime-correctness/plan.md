# Plan: 0004 — Resource Lifetime Correctness (M4)

Status: COMPLETE — historical implementation and closure per tasks.md; approval records remain below (reconciled 2026-10-06).

## Module layout (proposed)

```
engine/rhi/vulkan/src/
  vulkan_deletion_queue.hpp   # NEW: generic, GPU-independent scheduling
  vulkan_deletion_queue.cpp   # NEW: (header-only logic may make this unnecessary;
                               #      see design notes — a .cpp may not be needed)
  vulkan_device.{hpp,cpp}     # EXTENDED: owns one VulkanDeletionQueue instance,
                               #           flushes it at the frame "safe point"
                               #           and unconditionally at wait_idle()
  vulkan_resources.{hpp,cpp}  # EXTENDED: destroy_buffer/destroy_image accept a
                               #           deferred path instead of destroying
                               #           immediately
  vulkan_descriptors.{hpp,cpp} # EXTENDED: free_slot() call deferred alongside
                               #           the image destruction it's paired with
  vulkan_pipeline.{hpp,cpp}   # EXTENDED: destroy_pipeline deferred the same way
```

No changes to `engine/rhi/include/aurore/rhi/*.hpp` (the public,
Vulkan-free interface) are needed — `Device::destroy_texture/
destroy_buffer/destroy_pipeline`'s signatures and contracts stay
exactly as they are (per spec R6); only what happens *inside* the
Vulkan backend after those calls changes.

## Design notes

### The deferred-deletion queue

A small, GPU-independent scheduling structure — deliberately kept
generic over "what to destroy" via a type-erased callback (mirrors the
`std::deque<callback_t>` idiom from the Vulkanised talk cited in
research.md), so textures, buffers, and pipelines all share one
mechanism (R4):

```cpp
// Vulkan-free logic (type-erased callback holds the actual Vulkan
// destroy call) — independently unit-testable without a VkDevice,
// per spec R7.
class DeferredDeletionQueue {
public:
    // `frames_to_wait` is normally VulkanFrameContext::kMaxFramesInFlight
    // (2) — see design notes below for why.
    explicit DeferredDeletionQueue(std::uint32_t frames_to_wait);

    // Schedules `destroy_fn` to run once the current frame slot has
    // cycled back around `frames_to_wait` times from now.
    void schedule(std::function<void()> destroy_fn);

    // Called once per frame, at the "safe point" (immediately after
    // that frame slot's in-flight fence has been waited on — the same
    // point M2/M3 already use for bindless descriptor updates).
    // Runs (and removes) every entry whose scheduled frame has been
    // reached, then advances the internal frame counter.
    void advance_frame_and_flush();

    // Called once at final shutdown (Device::wait_idle() or
    // equivalent) — runs every remaining pending entry unconditionally
    // (R5). Safe to call because wait_idle() guarantees no GPU work is
    // in flight at all at that point.
    void flush_all();

private:
    struct Entry {
        std::uint64_t eligible_at_frame;
        std::function<void()> destroy_fn;
    };
    std::uint64_t current_frame_ = 0;
    std::uint32_t frames_to_wait_;
    std::vector<Entry> pending_;
};
```

`eligible_at_frame = current_frame_ at schedule() time + frames_to_wait_`.
`advance_frame_and_flush()` increments `current_frame_` first, then
destroys+removes every entry with `eligible_at_frame <= current_frame_`.

This is pure C++ (`std::function`, `std::vector`, integers) — no Vulkan
types — so it lives cleanly as GPU-independent logic even though its
`.hpp` sits under `engine/rhi/vulkan/src/` (mirrors
`BindlessSlotAllocator`'s precedent from M3: Vulkan-adjacent file
location, Vulkan-free content, independently unit-testable).

### Why `frames_to_wait = kMaxFramesInFlight`, not +1

Research.md's RetroArch case study uses `num_swapchain_images` frames of
delay; the official Vulkan tutorial's simpler (non-timeline) framing
uses `MAX_FRAMES_IN_FLIGHT`. This project's frame orchestration
(`VulkanFrameContext`) already guarantees: at the start of using frame
slot S (before recording that frame's commands), the *previous*
occupant of slot S has had its fence waited on
(`wait_and_reset_in_flight_fence()`), meaning the GPU has finished all
work submitted for slot S's *previous* use. A resource destroyed while
processing frame N (any point during that frame, including inside a
pass callback) may still be referenced by the command buffer *currently
being recorded* for frame N itself — so it isn't safe to destroy until
frame N's own submission has also been waited on, i.e. the next time
slot `N % kMaxFramesInFlight` comes around, which is exactly
`kMaxFramesInFlight` frame-advances later. This matches
`kMaxFramesInFlight = 2` (M2/M3's existing constant, `vulkan_frame_
context.hpp`) — no `+1` fudge factor needed given this project's
specific "wait happens at the *start* of reusing a slot" ordering
(confirmed against `VulkanDevice::render_frame`'s existing sequencing).

### Integration points

- `VulkanDevice` owns one `DeferredDeletionQueue`. `render_frame()`
  calls `advance_frame_and_flush()` once per frame, at the same point
  it already waits on the frame context's in-flight fence (the existing
  "safe point," already used for descriptor-set-update timing per
  research.md's spec-0003 findings) — no new synchronization added,
  reusing the exact wait that already happens.
- `Device::destroy_texture(Texture)`: instead of immediately calling
  `bindless_->free_slot(...)` and `resources_->destroy_image(...)`,
  schedules a single callback on the deletion queue that does both (the
  slot must not be reused before the image it pointed to is actually
  gone — bundling them into one callback keeps that ordering trivially
  correct, no separate scheduling needed for R3).
- `Device::destroy_buffer`/`destroy_pipeline`: same pattern — schedule
  the existing immediate-destroy logic as the deferred callback body,
  rather than calling it inline.
- `Device::wait_idle()`: after the existing `vkDeviceWaitIdle()` call,
  additionally calls `deletion_queue_.flush_all()` (R5) — safe, since
  `vkDeviceWaitIdle()` guarantees nothing is in flight at that point,
  and this guarantees no resource is ever silently leaked just because
  it was destroyed too close to shutdown to reach its normal eligible
  frame.

### Testing plan

- Unit tests (GPU-independent, run in CI): `DeferredDeletionQueue`'s
  pure scheduling logic — schedule at frame N, advance frames one at a
  time, assert the callback fires exactly once, on the correct frame
  advance (not earlier), for several values of `frames_to_wait` and
  interleaved schedule/advance sequences (including scheduling multiple
  entries across different frames and confirming each becomes eligible
  independently, and `flush_all()` firing every remaining callback
  regardless of eligibility).
- Manual/system test: extend or add a sample that creates and destroys
  a texture repeatedly in a loop while the render loop is actively
  running (not just once at shutdown) — the most direct way to
  exercise R2/R3 under real GPU load and confirm zero Vulkan validation
  warnings (a validation-layer catch here would previously have been a
  real, if narrow-timing-window-dependent, use-after-free). This can be
  a small addition to `samples/textured_mesh_demo` (e.g., every N
  seconds, destroy and recreate the debug texture) rather than a new
  sample, since the existing render loop and bindless texture plumbing
  are already in place there.
- Validation: Vulkan Validation Layers unconditionally enabled in
  Debug, zero unexplained warnings (same standard as M2/M3) — this is
  the primary empirical confirmation that the fix actually works, since
  the underlying hazard (GPU reading a destroyed resource) is exactly
  the class of bug validation layers are designed to catch when
  resources are destroyed while a command buffer referencing them is
  still tracked as in-flight by the validation layer's internal state.

## Task breakdown

See `tasks.md`.
