# Plan: 0025 - Unshadowed spotlights (M23 / Phase 8c)

Status: DRAFT (2026-12-01; DEFERRED by ADR-0024 on 2026-12-03: it resumes after M30, the playable walking skeleton, and nothing here changes) — prepared by 0024:T007; nothing is approved or implemented. The task decomposition below is a draft that T000 may re-split under the repository task protocol, preserving IDs T000-T005 and requirements R1-R10.

## Authority and starting boundary

[Spec](spec.md) owns R1-R10; [ADR-0016](../../../docs/decisions/ADR-0016-scene-authoring-priority.md) owns the product-priority amendment. [Tasks](tasks.md) is the only atomic ledger. [Research](research.md) records the 2026-12-01 source baseline (main `646db04`), the consequences M22 hands over, the candidate options and the measurement scenarios. This bundle was prepared by 0024:T007's handoff duty from the approved M23 reservation; Main owns global-document integration.

It builds on delivered contracts: the scene renderer, the light model and the clustered culling of [ADR-0020](../../../docs/decisions/ADR-0020-editor-lit-scene-rendering.md) (one frame state, device-global lights/shadow map/clusters, `lights[0]` is the sun, one shadowed view per frame), the image-based ambient and colour path of [ADR-0023](../../../docs/decisions/ADR-0023-hdr-skylight.md), the scene schema rules of [ADR-0009](../../../docs/decisions/ADR-0009-scene-serialization-hierarchy.md), the entity-id picking of ADR-0017, the preview isolation of [ADR-0022](../../../docs/decisions/ADR-0022-asset-browser-placement.md) and the recorded KI-0003/0004/0005/0017/0018.

## Fresh-session recovery

1. Read the constitution and injected repository instructions, PROJECT_STATUS checkpoint, MILESTONES execution index, this feature's spec and the selected task record. Follow the existing `/next` protocol and ADR-0015.
2. Verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015 2026-10-15 amendment). M23 is deferred by ADR-0024 and starts only after M30's terminal delivery (the playable walking skeleton); M22 and MAINT-0028 are already delivered.
3. Create the ordinary owned **0025:T000** branch; reconcile only observed `[x]`/index/checkpoint facts there (never a bookkeeping PR), then run `pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json`.
4. Execute only the first incomplete task. T000 (research, decision packet and the human decision, a new ADR) ends after its own delivery; once its delivery is verified the next task is **T001**, never a later one.

**Gate:** T001+ cannot start until T000's delivery is verified. If an approved approach does not fit a bounded task, revise the decomposition under the repository task protocol; do not hide new systems in a later task.

## T000 decision packet and architecture gate

Minimum packet, based on actual source and official references rather than guesses (the research file lists the facts and the candidate options per area; T000 re-verifies them against the then-current source). Each item is one decision area of the spec's Architecture approval boundary:

- **Light model and scene format.** A third `LightType` of `ecs::Light` versus a separate component; the stored fields (inner and outer angle, falloff, any direction); the direction source; units and limits; the JSON spelling and the optional keys; the scene-schema impact (additive optional, version 1) and, because today's loader refuses any other `type` string, what an older binary does with a spot; `default_light`; KI-0008's rules.
- **GPU ABI.** The `LightData` growth, reuse of its pad or a second array; the constants duplicated by hand (`kLightDataStride`, `kMaxLights`, the cluster constants) in the RHI, `light_culling.comp.slang` and `textured_mesh.frag.slang`; the layout and reflection tests; every sample that links the lit shader (`lighting_demo`, `pbr_demo`, `textured_mesh_demo`); the queued `update_lights` contract; no push-constant change (KI-0004). This is the ADR-0016 item 7 approval.
- **Shading law.** The cone smoothing, the distance attenuation, the intensity convention and the energy against a point light, unit tests of the CPU twin of the law if one is kept, and how the heat map and the permutations see a spot.
- **Culling.** The bound (sphere, cone-AABB or both), the CPU reference of the cluster test, the 64-light cap and the 32-per-cluster drop with a diagnostic, the compute-to-fragment barrier ownership (KI-0003), and the cost scenarios.
- **Editor surface.** Create menu and Hierarchy buttons, Inspector fields and widget ids, `LightEdit`/`same_light`, `EntitySnapshot`, the marker or cone visualisation and any gizmo, frame selection, the light feed and counts text, and the KI-0018 items.
- **Exposure, ambient and previews.** Intensity-only and ACES unchanged versus a gate for an exposure control or an HDR intermediate; the spot against the image-based ambient; the preview rig staying isolated.
- **Shadow boundary.** What `cast_shadows` means for a spot, the UI wording, and what a later spot-shadow stage would need (recorded, not built).
- **Content, validation, measurement.** The authored sample scene, the CPU test contract, the live protocol, the regression policy (the lit samples, both tabs, M16-M22) and the measurement scenarios as unmeasured hypotheses with real later scenarios.
- Enumerate concrete affected files/interfaces and any needed amendments to ADR-0003/0009/0020/0023. Keep generic engine APIs free of editor concepts. Give every mutation and resource exactly one owner. Any dependency is its own approval.
- Present alternatives, recommendation, rejected options, consequences, revisit criteria; ask for explicit human disposition per decision area in plain product terms (the human asked for plain-language explanations in 0020-0024 and delegated some engineering choices to "what a real engine like Unity or Unreal does"; record each answer exactly).

**Gate:** T001+ start only after T000's delivery is verified and the human's answers and Main's resolutions are in the [tasks receipt](tasks.md). A needed RHI change, dependency, scene-schema or ownership change outside the approved ADR, or an open bound that cannot be met, returns to human disposition.

## Implementation boundaries (draft, bounded by T000)

Behavioral test contract common to all tasks: CPU tests are ImGui-free and use `CountingDevice`/`NullDevice` or a stricter fake; permanent tests cover behaviour and boundaries (round trips, malformed values, the cluster test against a reference, packing and caps, one undo step per edit), never wiring or constants alone. The GPU shading and culling cannot run in CI (KI-0001): they are checked by a CPU reference where one exists and live on real hardware (a throwaway read-back or the heat map), which is mandatory evidence.

### T000 - Research, decision packet and architecture approval (documentation only)
The packet above, the human's actual approval recorded exactly, the new ADR, and the later tasks' scopes updated to the approved design (re-split if needed). No engine or editor code.

### T001 - Light model, scene format and the editor-free CPU side
The approved component form and fields, `default_light`, serialization (round trip, malformed, absent, an older-format scene), validation and clamping, `prepare_lights` packing and the caps and diagnostics, `LightData` on the CPU, the light feed's spot data (including the KI-0018 items assigned to it), and the CPU tests; no shader and no editor UI.

### T002 - GPU ABI, culling and shading
The approved `LightData` layout in C++, the RHI constants and both shaders, the cone shading law, the culling bound with its CPU reference, the permutations and samples, reflection and layout tests, and a throwaway real-GPU check with validation on; no editor authoring.

### T003 - Editor authoring and visualisation
Create menu and Hierarchy buttons, Inspector fields, history, the marker or cone visualisation and any gizmo, frame selection, the shadow wording, and the CPU tests of the ImGui-free parts.

### T004 - Live acceptance
The complete live matrix below with real logs, the approved measurements and the required behavioural regressions. Bounded corrections only; no new mechanism.

### T005 - Convergence and next reservation
Code vs Spec vs Plan vs Tasks/ADRs and the full DoD, the self-demo and the documentation-only handoff of the next reserved milestone in the ROADMAP order at that time (M25 unless the human reorders) with its own research/approval first task. The handoff carries what M23 leaves for the next milestone.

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

Add local compiler/Release/sanitizer/analysis checks for affected configuration, memory/UB, diagnostic or performance risks (a light ABI change recompiles every permutation, touches a hand-kept layout and a compute shader, and is such a risk), recording the reason. Do not run the ASan test binary without the LLVM runtime directory on the Windows `PATH` (it raised system error dialogs in M22); follow the toolchain document. Full current-head protected CI still runs the six presets, Tidy, Format and the mandatory state/scope/gate. Add behavioral tests for the CPU-testable parts; source scans, constant/default assertions or mocks do not prove behaviour. GUI-only behaviour is V-GUI.

### V-GUI — Real editor scenarios and logs

From the repository root in the documented developer/runtime environment, launch `& .\build\msvc-debug\editor\aurore_editor.exe [--project <dir>]` on real Vulkan hardware with validation enabled (use temp project copies so the repository is not written; note that Escape closes the editor). Record revision, build, GPU/driver, OS, display scale, rendered extent, project folder and settings state. Capture complete editor/stdout/stderr/Vulkan logs and inspect them through clean shutdown. Matrix:

1. Create and aim: create a spot from the Create menu and the Hierarchy, move and rotate it, and see the lit cone on a floor and props; the marker or cone shows where it points; a malformed or out-of-range value is refused or clamped with one diagnostic.
2. Cone and falloff: the inner and outer angles, the range, colour and intensity change the lit area and the soft edge as the approved law defines; a narrow and a wide cone, a spot beside a point light, the sun and the environment on and off; the heat map shows the spot in the clusters it reaches and no lit cluster misses it.
3. Authoring and persistence: one undo step per edit (a drag is one step); duplicate, delete and undo; save, quit, relaunch with the same `--project`, load: identical spots and lighting; a scene without spots loads unchanged; the older-format behaviour approved in T000.
4. Boundaries: the 64-light cap and the per-cluster limit give their diagnostic, no silent failure; `cast_shadows` on a spot does nothing and the editor says so; the sun's shadow is unchanged.
5. Regression (in each tab): picking, gizmos, framing, orbit, import, duplicate, undo/redo, the menus, materials, the browser/previews/placement, the HDR environment and its background, resize, three minimize/restore cycles per tab and the display scale as the M16-M22 matrices; the existing lit samples run.
6. Measurement: the approved scenarios (spot count against frame cost, culling cost), recorded with the exact environment (only what is actually measured).

Expected: all R1-R8 outcomes, no crash/assert/dangling access, clean actual Vulkan validation and no unexplained editor errors; deliberate failure diagnostics are retained and identified. Report only measurements actually performed.

## Per-task evidence and terminal delivery

Follow [ADR-0015](../../../docs/decisions/ADR-0015-single-pr-task-delivery.md) (2026-10-15 amendments) and the [toolchain delivery record](../../../docs/setup/toolchain.md#one-pr-delivery-record). Each atomic task has one owned draft-to-Ready PR containing its code/contracts/local evidence; record the actual PR before final CI. Record dates, revision/environment, exact commands/scenarios, observed outcomes and approvals/reviews concisely. Use truthful `[v]` pending-terminal snapshots only after actual required acceptance; native current-head CI and the exact-reviewed-head protected merge with owned cleanup are required before `[x]`. The delivery line (PR, heads, run id) is folded in by the next ordinary task's PR, never a bookkeeping PR.
