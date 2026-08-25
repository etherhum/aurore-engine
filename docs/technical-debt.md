# Technical Debt Registry

Each entry: ID, problem, impact, severity, affected systems, proposed
solution, reason deferred.

---

### TD-0001 — Render Graph vs RHI synchronization ownership undecided

**Status: RESOLVED (2026-08-18) — see ADR-0006.**

- **Problem:** ADR-0003 intentionally deferred the exact split of
  responsibility for Vulkan synchronization (barriers, semaphores) between
  the future Render Graph and the RHI layer.
- **Resolution:** ADR-0006 decided the Render Graph (Phase 3) owns all
  synchronization scheduling; the RHI (Phase 2/M2) exposes only raw
  Synchronization2 primitives with no automatic behavior. See ADR-0006
  for full rationale and research backing.
