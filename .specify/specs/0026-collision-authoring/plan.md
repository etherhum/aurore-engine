# Plan: 0026 - Collision authoring (M24 / Phase 13a-authoring)

Status: VALIDATION_PENDING (2026-12-03; M24 closes when PR#166 is verified MERGED; was IN_PROGRESS) — opened by 0026:T000; T001 re-split the implementation under [ADR-0025](../../../docs/decisions/ADR-0025-collision-authoring.md): T002 (physics data model and eligibility), T002a (persistence), T003 (Inspector authoring, history and fit), T003a (the overlay), then T004 and T005; IDs and R1-R8 preserved. The sections below describe the approved boundaries; ADR-0025 owns the design.

## Authority and starting boundary

[Spec](spec.md) owns R1-R8; [ADR-0024](../../../docs/decisions/ADR-0024-playable-character-priority.md) owns the priority and the milestone order; [ADR-0016](../../../docs/decisions/ADR-0016-scene-authoring-priority.md) owns the scene-authoring scope. [Tasks](tasks.md) is the only atomic ledger. [Research](research.md) records the 2026-12-03 source baseline (main `a92e5b1`), the candidate options and the measurement scenarios.

It builds on delivered contracts: the physics foundation of [ADR-0013](../../../docs/decisions/ADR-0013-physics-foundation-integration.md) (Jolt-free `PhysicsBackend`, root-only eligibility, meter dimensions, no runtime body id in serialization, sample-local synchronization), the scene schema rules of [ADR-0009](../../../docs/decisions/ADR-0009-scene-serialization-hierarchy.md), the editor authoring surface of [ADR-0018](../../../docs/decisions/ADR-0018-editor-authoring-essentials.md) (snapshots, history, names, duplicate) and the lit scene and picking contracts of ADR-0017/0020.

## Fresh-session recovery

1. Read the constitution and injected repository instructions, PROJECT_STATUS checkpoint, MILESTONES execution index, this feature's spec and the selected task record. Follow the existing `/next` protocol and ADR-0015.
2. Verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015 2026-10-15 amendment).
3. Create the ordinary owned task branch; reconcile only observed `[x]`/index/checkpoint facts there (never a bookkeeping PR), then run `pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json`.
4. Execute only the first incomplete task. T001 (research, decision packet and the human decision, a new ADR) ends after its own delivery; once its delivery is verified the next task is **T002**, never a later one.

**Gate:** T002+ cannot start until T001's delivery is verified. If an approved approach does not fit a bounded task, revise the decomposition under the repository task protocol; do not hide new systems in a later task.

## T001 decision packet and architecture gate

Minimum packet, based on actual source and official references rather than guesses (the research file lists the facts and the candidate options per area; T001 re-verifies them against the then-current source). Each item is one decision area of the spec's Architecture approval boundary; keep the questions to the few that gate the work:

- **Component form and scene format.** Serialize the existing components or a new form; the keys and their defaults; validation and refusals; the schema impact (additive, version 1) and what an older binary does; KI-0008's rules.
- **Duplicate and copy.** `EntitySnapshot` content, the history entries and the test that pins today's opposite behaviour.
- **Shapes.** Box and sphere now; where the capsule (the character's shape) is introduced; the `BodyDesc` and sync consequences; this is an ADR-0013 boundary change and needs the human's approval.
- **Eligibility and reporting.** The root-only, exactly-one-collider rule and the Inspector's reasons; any approved change.
- **Inspector surface.** Sections, widgets, units, add and remove, the history bracket.
- **Visualisation.** ImGui lines, marker meshes or a debug pass; any renderer or RHI change (an ADR-0003/0020 gate); picking and entity-id isolation.
- **Play-mode link.** Where the synchronization will live (recorded for M26, not decided).
- **Validation, measurement.** The CPU contract, the live protocol and the cost scenarios as unmeasured hypotheses.
- Enumerate concrete affected files/interfaces and any needed amendments to ADR-0009/0013/0018/0020. Keep generic engine APIs free of editor concepts. Give every mutation exactly one owner. Any dependency is its own approval.
- Present alternatives, recommendation, rejected options, consequences, revisit criteria; ask for explicit human disposition per decision area in plain product terms (the human asks for plain-language explanations and delegates some engineering choices to "what a real engine like Unity or Unreal does"; record each answer exactly).

**Gate:** T002+ start only after T001's delivery is verified and the human's answers and Main's resolutions are in the [tasks receipt](tasks.md). A needed backend or public-API change, scene-schema change, ownership change or dependency outside the approved ADR returns to human disposition.

## Implementation boundaries (approved by ADR-0025)

Behavioral test contract common to all tasks: CPU tests are ImGui-free; permanent tests cover behaviour and boundaries (round trips with exact floats, malformed and out-of-range values, one undo step per edit, duplicate, eligibility reasons, bodies produced from a loaded scene), never wiring or constants alone.

### T000 - Record the priority and open the bundle (documentation only)
ADR-0024, the ROADMAP/MILESTONES/FEATURES/overview/PROJECT_STATUS updates, the deferral notes on 0025, and this bundle; no engine or editor code.

### T001 - Research, decision packet and architecture approval (documentation only)
The packet above, the human's actual approval recorded exactly, [ADR-0025](../../../docs/decisions/ADR-0025-collision-authoring.md), and the later tasks' scopes updated to the approved design (the re-split into T002, T002a, T003, T003a below).

### T002 - Physics data model and eligibility
`physics::Shape` (box, sphere) and `BodyDesc{ shape, shape_offset }`, the Jolt translated shape for an offset, `ecs::Collider{ center, shape }` replacing `BoxCollider`/`SphereCollider`, the `scene::` eligibility classifier with reasons, and the migration of `samples/physics_demo` and the existing tests. No serialization, no Inspector UI and no visualisation.

### T002a - Persistence and the loaded-scene proof
The `RigidBody` and `Collider` registry entries with the tolerant loader, exact floats, Duplicate and undo through the snapshots, malformed/absent/older-format cases, and a loaded scene driving the existing synchronization to the expected bodies and a falling box.

### T003 - Inspector authoring, history and mesh fit
The Inspector sections, Add/Remove/shape selector, the `PhysicsEdit` history entry, the limits, the mesh-bounds fit and the eligibility message.

### T003a - Collider overlay
The ImGui-free outline geometry and clipping, the viewport overlay for the selected entity, the session-only "Show all colliders" toggle and the green/amber colouring; no renderer change.

### T004 - Live acceptance
The live matrix below with real logs, the approved measurements and the required behavioural regressions. Bounded corrections only; no new mechanism.

### T005 - Convergence and next reservation
Code vs Spec vs Plan vs Tasks/ADRs and the full DoD, the self-demo and the documentation-only M26 (0029 editor Play/Stop) bundle with its own research/approval first task. The handoff carries what this stage leaves for M26 (the relocation of the synchronization, the eligibility rule, the shapes, the data format).

## Validation protocols

These are required future execution commands/scenarios, **not results observed by this preparation**. Record actual environment/tool prerequisites and every nonzero exit; missing UI/GPU/tool/evidence stays pending.

### V-DOC — Documentation and readiness

From the repository root, after integration/reconciliation:

```powershell
pwsh -NoProfile -File scripts/test_project_state.ps1
pwsh -NoProfile -File scripts/test_ci_change_scope.ps1
pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json
pwsh -NoProfile -File scripts/verify_project_state.ps1 -CheckTracked -Json
```

Expect native zero exits, passing fixtures and consistent selected-task/dependency/approval/checkpoint state. Review local Markdown targets and cross-document IDs/stage order against their owners. Obtain actual current-head documentary CI scope/state/quality-gate; engine/analysis/format jobs are NOT APPLICABLE/skipped only for a truly documentation-only delta.

### V-CODE — Behavioral and applicable quality checks

Routine source tasks use one relevant local Debug preset, affected behavioral tests and the task's actual changed-path editor smoke in the [native developer environment](../../../docs/setup/toolchain.md#exact-quality-commands):

```powershell
cmake --preset msvc-debug
cmake --build --preset msvc-debug
ctest --preset msvc-debug --output-on-failure
```

Add local compiler/Release/sanitizer/analysis checks for affected configuration, memory/UB, diagnostic or performance risks (a new serialized component, a backend shape and a renderer pass are such risks), recording the reason. Do not run the ASan test binary without the LLVM runtime directory on the Windows `PATH`. Full current-head protected CI still runs the six presets, Tidy, Format and the mandatory state/scope/gate. GUI-only behaviour is V-GUI.

### V-GUI — Real editor scenarios and logs

From the repository root, launch `& .\build\msvc-debug\editor\aurore_editor.exe [--project <dir>]` on real Vulkan hardware with validation enabled (use temp project copies so the repository is not written; Escape closes the editor). Record revision, build, GPU/driver, OS, display scale, rendered extent, project folder and settings state. Capture complete editor/stdout/stderr/Vulkan logs and inspect them through clean shutdown. Matrix:

1. Author: add a rigid body and a box or sphere collider to an entity, edit their values (a drag is one step), remove them; invalid values are refused or clamped with one diagnostic.
2. See: the collider is drawn at the right shape, size and pose for the selected entity (move, rotate and scale the entity: the collider follows as the approved rules say); a mesh without a collider shows none.
3. Eligibility: an entity with a parent, a collider without a Rigid Body (or the reverse) or an invalid value says why in the Inspector.
4. Persistence: undo/redo, duplicate, save, quit, relaunch with the same `--project`, load: the same bodies and colliders; a scene without them loads unchanged; the older-format behaviour approved in T001.
5. Regression (in each tab): picking, gizmos, framing, orbit, import, light and material authoring, the browser, the environment, resize, three minimize/restore cycles per tab; the physics sample still falls its boxes.
6. Measurement: the approved scenarios, recorded with the exact environment (only what is actually measured).

Expected: all R1-R7 outcomes, no crash/assert/dangling access, clean actual Vulkan validation and no unexplained editor errors; deliberate diagnostics are retained and identified. Report only measurements actually performed.

## Per-task evidence and terminal delivery

Follow [ADR-0015](../../../docs/decisions/ADR-0015-single-pr-task-delivery.md) (2026-10-15 amendments) and the [toolchain delivery record](../../../docs/setup/toolchain.md#one-pr-delivery-record). Each atomic task has one owned draft-to-Ready PR containing its code/contracts/local evidence; record the actual PR before final CI. Use truthful `[v]` pending-terminal snapshots only after actual required acceptance; native current-head CI and the exact-reviewed-head protected merge with owned cleanup are required before `[x]`. The delivery line (PR, heads, run id) is folded in by the next ordinary task's PR, never a bookkeeping PR.
