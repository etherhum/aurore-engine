# Technical Debt Registry

Each entry: ID, problem, impact, severity, affected systems, proposed
solution, reason deferred.

---

### TD-0001 — Render Graph vs RHI synchronization ownership undecided

- **Problem:** ADR-0003 intentionally defers the exact split of
  responsibility for Vulkan synchronization (barriers, semaphores) between
  the future Render Graph and the RHI layer.
- **Impact:** Cannot be fully resolved until Phase 3 (Rendering Foundation)
  prototyping exists.
- **Severity:** Low (no code depends on this yet).
- **Affected systems:** Renderer, RHI, Vulkan backend.
- **Proposed solution:** Prototype both approaches (A: fully encapsulated
  in Render Graph, B: owned by RHI, C: hybrid) during Phase 3 and write a
  dedicated ADR once real render passes exist to evaluate against.
- **Reason deferred:** Deciding this without a working render graph
  prototype would be guessing, violating the "research/prototype before
  deciding" principle.
