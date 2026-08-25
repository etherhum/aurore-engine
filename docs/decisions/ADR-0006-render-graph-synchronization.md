# ADR-0006: Render Graph owns synchronization (resolves TD-0001)

Status: ACCEPTED (2026-08-18)

## Context

ADR-0003 deliberately deferred the exact split of responsibility for
Vulkan synchronization (barriers, layout transitions, semaphores) between
the future Render Graph and the RHI, pending research (tracked as
TD-0001). That research is now done (see
`.specify/specs/0002-vulkan-rhi/research.md`).

## Problem

Who decides *when* and *what* synchronization happens: the RHI (thin
Vulkan wrapper) or the Render Graph (Phase 3, higher-level)?

## Options

- **A — Render Graph owns synchronization entirely.** Passes declare
  which resources they read/write and in what usage. The graph performs
  a topological sort, computes the full barrier/layout-transition
  schedule ahead of time (a "compile" step), and the execution step is a
  trivial playback of precomputed barriers. The RHI only exposes the raw
  primitives (barrier commands, semaphores, fences) — it has no opinion
  about *when* to use them.
- **B — RHI owns synchronization**, exposing a higher-level "resource
  usage" API that inserts barriers just-in-time as resources are bound,
  similar to how legacy immediate-mode APIs behave. Simpler short-term,
  but reintroduces exactly the kind of hidden/implicit behavior Vulkan
  was designed to avoid, and doesn't scale to multi-queue/async-compute
  scenarios or cross-pass optimization (barrier merging, aliasing).
- **C — Hybrid**: RHI owns simple, single-resource transitions (e.g. one
  texture upload), Render Graph owns cross-pass scheduling. Risks an
  unclear boundary and duplicate logic between the two layers.

## Decision

**Option A.** This matches the documented practice of every modern engine
researched (EA Frostbite FrameGraph, Google Filament FrameGraph, O3DE
Atom, Blender's Vulkan backend, and multiple 2025-2026 independent
implementations) and is the only option that scales to the project's
stated ambitions (GPU-driven rendering, async compute, multi-pass
deferred/Forward+ pipelines, temporal techniques).

Concretely:

- The **RHI** (Phase 2 / M2, this milestone) exposes only raw primitives:
  `VkImageMemoryBarrier2`/`VkBufferMemoryBarrier2`-equivalent barrier
  commands, semaphores (binary + timeline), fences, and command
  submission. It has no concept of "passes" or automatic scheduling.
- The **Render Graph** (Phase 3) is a DAG compiler built *on top of* the
  RHI: passes declare reads/writes, the graph performs topological sort,
  lifetime analysis, transient resource aliasing, and barrier-schedule
  compilation, then plays back precomputed barriers via the RHI's raw
  primitives at execution time.
- Until the Render Graph exists (i.e. during M2), any rendering code
  (the M2 triangle) issues its own explicit barriers directly through the
  RHI's raw primitives — this is expected and acceptable for a scope this
  small, and is exactly the kind of manual synchronization the Render
  Graph will later eliminate.

## Consequences

- The RHI's public API surface for synchronization must be a thin,
  faithful mapping of Vulkan Synchronization2 concepts (stage masks,
  access masks, layouts) rather than a bespoke abstraction — keeping it
  usable by both hand-written M2 code and the future Render Graph.
- No rework of the RHI is anticipated when the Render Graph is built in
  Phase 3; the Render Graph consumes the same primitives M2 uses by hand.

## Rejected alternatives

Option B rejected: reintroduces implicit behavior the project explicitly
wants to avoid (Constitution priority on architecture/correctness), and
doesn't scale to GPU-driven/async-compute ambitions in the roadmap.
Option C rejected: unclear ownership boundary is a documented source of
bugs and duplicated logic in the researched prior art.

## Future reconsideration criteria

Revisit only if Render Graph implementation (Phase 3) reveals that raw
RHI primitives are insufficient or actively get in the way — this would
need concrete evidence from that implementation attempt, not speculation.
