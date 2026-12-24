# Spec: 0049 - The scene renderer and the editor on the Mac (M48, with M49 / Phase 0b-metal)

Status: APPROVED (2026-12-24)

## Objective and decision batch

- **Objective (human, verbatim, 2026-12-24):** "M48"
- **Restated:** the Aurore editor runs on the M2 Pro with the full scene renderer on Metal, reference images prove that it draws
  what Windows draws, and its speed is measured, tuned and recorded. M49 is part of it (D1).
- **Research:** [research.md](research.md), with a working prototype; planner slices: none.
- **Out of scope:** a separate quality profile for the Mac (ADR-0044 Decision 4), an `.app` bundle, signing and distribution,
  the editor's new UI (M49, formerly M50), a GPU job in CI, Metal ray tracing.

### Decisions

| ID | Question | Options | Recommendation | Answer (verbatim, date) |
|---|---|---|---|---|
| D1 | What does M48 deliver? | (a) The Mac editor and all nine golden scenes; M49 keeps performance: second queue, Mac quality profile; (b) the lit scene only, nature in M49 as ADR-0051 says; (c) M48 and M49 together | (a): the prototype already draws the nine scenes | "M48 and M49 together" (2026-12-24): (c) |
| D2 | What are Mac images compared with? | (a) An exact Mac set and a perceptual limit against the Windows set; (b) the perceptual limit only; (c) the exact Mac set only | (a): exact finds small Mac regressions, the limit keeps the two hosts alike. It adds about 21 MB to Git LFS, and again at each update | "Mac set + Windows limit (Recommended)" (2026-12-24) |
| D3 | Which metric between hosts? | (a) NVIDIA FLIP, worst tile, one pinned header (BSD-3); (b) our own implementation of FLIP; (c) worst tile of the plain error | (a): twice the margin of (c), without a copy of the algorithm to maintain. It is a new dependency of the CLI only | "NVIDIA FLIP (Recommended)" (2026-12-24) |
| D4 | Viewport on a Retina display? | (a) Every pixel, with a View option for half resolution; (b) every pixel, no option; (c) one pixel per unit, as now | (a): sharp by default. It shades four times the pixels, at a cost not yet measured | "Full + half option (Recommended)" (2026-12-24) |
| D5 | Default quality and speed on the Mac? Asked after D1 joined M49, with the frame times measured since | (a) High by default, 120 frames per second at full density as the goal; (b) High, 60 frames per second; (c) Medium as computed today, times recorded without a goal | (a): the two views measured hold it in Debug | "High, 120 fps goal (Recommended)" (2026-12-24) |

### Bundle

- **ADR:** [0052](../../../docs/decisions/ADR-0052-mac-editor-and-image-parity.md) (ACCEPTED 2026-12-24).
- **Milestone:** M48 after M47, one feature 0049-mac-editor (F4901). The former M49 is absorbed. Its number goes to the editor UI, planned as M50 before 2026-12-24. [Plan and demo](plan.md#human-demo), [tasks](tasks.md).
- **First task for `/next`:** 0049:T001 (any host).
- **Still needs the human:** file dialogs and a look at the Mac editor in T006, the Windows PC for T011.

### Execution rule

`/next` executes this bundle without further gates. It stops and asks on a material change to a decision above, a destructive or
irreversible action, a new dependency or public format change outside the batch, a GPU/UI check that needs the human, or two
failed diagnosis-and-fix cycles.

## Requirements

- **R1. The editor on macOS.** `aurore_editor` builds with the macOS presets and in CI, opens a project, and keeps its settings and layout between runs.
  Everything the Windows editor does works, with the shortcuts and texts of a Mac.
- **R2. Sharp and exact.** The viewport follows D4. Picking, gizmos, outlines and drops land on the pixel under the pointer at any display scale.
- **R3. Automation.** `aurore scenario`, `aurore golden` and the MCP `capture_view` image work on the Mac as on Windows.
- **R4. Image parity.** Nine golden cases pass on the M2 Pro under D2 and D3, with clean API and shader validation. Planted renderer faults fail.
  The Windows comparison stays exact, at zero changed pixels.
- **R5. Samples.** `lighting_demo`, `volume_demo` and `atmosphere_check` build and run on the Mac.
- **R6. Measured speed.** The frame times of the nine scenes on the M2 Pro are recorded, with the cost of indirect draws, and D5 holds or its misses are named.
- **R7. The second queue.** Deferred by the human on 2026-12-24, with its task T009. A second queue cannot fix what T007 found: shadows take most of the frame.
- **R8. The table of features by backend.** Deferred by the human on 2026-12-24, with its task T010. The conformance suite and the golden cases still prove parity.

## Acceptance

The nine cases pass on both hosts, the live check covers each editor workflow of T006, and the demo runs from the documented commands.

Constraints: [ADR-0040](../../../docs/decisions/ADR-0040-agent-tooling.md), [ADR-0047](../../../docs/decisions/ADR-0047-cross-platform-foundations.md),
[ADR-0051](../../../docs/decisions/ADR-0051-metal-backend.md), [KI-0001](../../../docs/known-issues.md).
