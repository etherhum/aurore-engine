# Plan: 0039 - Agentic foundation audit (M38 / Phase 0b-audit)

Status: COMPLETE (2026-12-11, PR#256-PR#257: T000-T001 delivered, T001 converged M38 and prepared the 0040 M39 bundle; T001 converged M38 with the human's re-plan; opened by 0039:T000; program approved, [ADR-0038](../../../docs/decisions/ADR-0038-agentic-foundation-program.md))

## Authority and starting boundary

The [spec](spec.md) owns the requirements; ADR-0038 owns the program order. The starting point is main `d8593ef` (M35 delivered, PR#255).

## Fresh-session recovery

Read PROJECT_STATUS's checkpoint, this spec, the selected task in [tasks](tasks.md) and ADR-0038. Verify the predecessor's delivery with `scripts/verify_delivery.ps1`.

## Audit method (T000)

1. **Five read-only audits**, each by a subagent with its own context (AGENTS.md 14.4), over the AGENTS.md 14.6 slices:
   - RHI and the Vulkan backend;
   - the renderer above the RHI and the shaders;
   - core, platform, input, physics, simulation, ECS, scene and assets;
   - the editor and its automation readiness;
   - build, CI, tests, scripts and the agent protocol, with measured sizes and CI times.
2. **Measurements by Main:** module sizes, file and function sizes, documentation start-up cost, CI times.
3. **Synthesis by Main** into `docs/audit/2026-12-codebase-audit.md`. Main deduplicates the findings and checks every critical or high finding against the cited source before including it.

## Validation protocols

- **V-DOC:**
  - `pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json` reports consistent, and is ready before implementation;
  - `-CheckTracked` passes before publication;
  - links in new and changed documents resolve;
  - the documentation-only CI scope applies.
- No engine build: no source change (AGENTS.md 2bis).

## Per-task evidence and terminal delivery

Each task has one owned draft-to-Ready PR (ADR-0015). Evidence lines stay under about 800 characters and point to the report.
