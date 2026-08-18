# ADR-0003: Renderer / RHI abstraction

Status: ACCEPTED (2026-08-18)

## Context

The engine must support Vulkan first while not structurally preventing a
future DirectX 12 (or other) backend, and gameplay/engine code must never
depend on a specific graphics API.

## Problem

How is the rendering stack layered, and where do API-specific concerns
live?

## Decision

Layering (see `docs/rendering/architecture.md` for full detail, to be
authored in the Phase 2 spec):

```
Engine
  -> Renderer (render graph, materials, GPU scene, passes)
  -> RHI (Render Hardware Interface — API-agnostic types & calls)
  -> Backend (Vulkan first; DX12 possible later)
```

- The RHI defines API-agnostic abstractions: device, queue, buffer,
  texture, pipeline, descriptor/bindless model, command list, sync
  primitives, swapchain.
- No Vulkan (or future DX12) types/headers may leak outside
  `engine/rhi/vulkan/` (the backend module). Engine and gameplay code only
  ever include RHI headers.
- A Render Graph / Frame Graph sits above the RHI and owns pass
  scheduling, resource lifetime within a frame, and barrier/synchronization
  derivation. Precise ownership split between Render Graph and RHI for
  synchronization is intentionally deferred to the Phase 3 ("Rendering
  Foundation") spec/ADR, since it requires prototyping to answer well —
  flagged in `docs/technical-debt.md` as an open design question, not
  guessed at here.
- First backend: **Vulkan**, targeting Vulkan 1.4 core (SDK 1.4.35x as of
  2026-08), using dynamic rendering (core in 1.4), bindless-style descriptor
  indexing, and timeline semaphores as baseline assumptions.

## Consequences

- Enables swapping/adding backends later without touching gameplay code.
- Forces upfront API design discipline (RHI must be designed before large
  amounts of Vulkan-specific code are written) — aligns with the
  "Setup-first" / "research before code" project rule.

## Rejected alternatives

Directly coupling engine code to Vulkan (fastest short-term, rejected: it
violates the constitution's priority on architecture over speed and would
make any future backend or clean unit-testing of engine logic very costly).

## Future reconsideration criteria

Revisit if the RHI abstraction proves to leak Vulkan-specific concepts that
have no DX12 equivalent (e.g. certain extension-only bindless features) —
to be evaluated once the first non-Vulkan backend is actually attempted, if
ever.
