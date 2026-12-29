# Aurore Engine — Milestones

The execution index below owns current closure and dependency state.
Feature task ledgers own atomic completion evidence. `PROJECT_STATUS.md`
owns the selected execution checkpoint; ROADMAP owns long-term direction.

Milestone narratives are **historical as-delivered snapshots**. Their test
counts, limitations and initial scope describe that revision, not today's
API or evidence that later quality gates ran. Follow subsequent-resolution
links and the index for current state. A COMPLETE milestone has no open
required tasks; missing acceptance stays VALIDATION_PENDING.

## Execution index

| Work item | Phase | Feature | State | Depends on |
|---|---|---|---|---|
| M0 | 0 | 0000-project-foundation | COMPLETE | none |
| M1 | 1 | 0001-platform-layer | COMPLETE | M0 |
| M2 | 2 | 0002-vulkan-rhi | COMPLETE | M1 |
| M3 | 3 | 0003-rendering-foundation | COMPLETE | M2 |
| M4 | 4 | 0004-resource-lifetime-correctness | COMPLETE | M3 |
| M5 | 5 | 0005-shader-system | COMPLETE | M4 |
| M6 | 6 | 0006-materials | COMPLETE | M5 |
| M7 | 7 | 0007-pbr | COMPLETE | M6 |
| M8 | 8 | 0008-lighting | COMPLETE | M7 |
| M9 | 8b | 0009-shadows | COMPLETE | M8 |
| M10 | 9 | 0010-ecs | COMPLETE | M9 |
| M11 | 10 | 0011-scene-system | COMPLETE | M10 |
| M12 | 11a | 0012-editor-shell | COMPLETE | M11 |
| M13 | 11b | 0013-editor-inspector-gizmos | COMPLETE | M12 |
| M14 | 12a | 0014-asset-pipeline-foundation | COMPLETE | M13 |
| M15 | 13a | 0015-physics-foundation | COMPLETE | M14 |
| M16 | 11c | 0018-editor-viewport-selection | COMPLETE | M15 |
| M17 | 11d | 0019-editor-authoring-essentials | COMPLETE | M16 |
| M18 | 12b-import | 0020-project-assets-static-import | COMPLETE | M17 |
| M19 | 12c-lit | 0021-editor-lit-scene-rendering | COMPLETE | M18 |
| M20 | 12d-materials | 0022-textured-pbr-material-assets | COMPLETE | M19 |
| M21 | 12b-browser | 0023-asset-browser-placement | COMPLETE | M20 |
| M22 | 12e-skylight | 0024-hdr-skylight | COMPLETE | M21 |
| M23 | 8c-spotlights | 0025-spotlights | COMPLETE | M22, MAINT-0028, M24 |
| M24 | 13a-authoring | 0026-collision-authoring | COMPLETE | M22, MAINT-0028 |
| M26 | 13c-playmode | 0029-editor-play-stop | COMPLETE | M24 |
| M27 | 13d-input | 0030-input-actions | COMPLETE | M22 |
| M28 | 13b-controller | 0031-character-controller | COMPLETE | M24, M26, M27 |
| M29 | 13e-camera | 0032-character-camera | COMPLETE | M27, M28 |
| M30 | 13f-walking-skeleton | 0033-playable-walking-skeleton | COMPLETE | M24, M26, M27, M28, M29 |
| M31 | 13g-character-polish | 0034-character-polish | COMPLETE | M30 |
| M32 | 17a-sky | 0035-physical-sky | COMPLETE | M31 |
| M33 | 17b-fog | 0036-volumetric-fog | COMPLETE | M32 |
| M34 | 17c-terrain | 0037-terrain | COMPLETE | M33 |
| M35 | 17d-vegetation | 0038-vegetation | COMPLETE | M34 |
| M38 | 0b-audit | 0039-agentic-audit | COMPLETE | M35 |
| M39 | 0b-workflow | 0040-workflow-v2 | COMPLETE | M38 |
| M40 | 0b-tooling | 0041-agent-harness | COMPLETE | M39 |
| M41 | 0b-tooling | 0042-editor-automation | COMPLETE | M40 |
| M42 | 0b-architecture | 0043-architecture-layering | COMPLETE | M41 |
| M43 | 0b-architecture | 0044-backend-neutral-rhi | COMPLETE | M42 |
| M44 | 0b-architecture | 0045-graph-frame-pipeline | COMPLETE | M43 |
| M45 | 0b-architecture | 0046-jobs-and-scale | COMPLETE | M44 |
| M46 | 0b-crossplatform | 0047-cross-platform | COMPLETE | M45 |
| M47 | 0b-metal | 0048-metal-backend | COMPLETE | M46 |
| M48 | 0b-metal | 0049-mac-editor | COMPLETE | M47 |
| M49 | 0b-editor-ui | 0051-editor-ui | COMPLETE | M48 |
| M50 | 17d-lod | 0050-vegetation-lod | COMPLETE | M49 |
| M36 | 17e-clouds | 0052-volumetric-clouds | COMPLETE | M35, M50 |
| M37 | 16a-particles | 0053-particles | COMPLETE | M36 |
| M51 | 14a-animation | 0054-skeletal-animation | COMPLETE | M37 |
| M52 | 17f-time | 0055-time-of-day | IN_PROGRESS | M23 |
| M53 | 16b-fire | 0056-glow-and-fire | PLANNED | M52 |
| M25 | 12f-reference | 0027-reference-scene-acceptance | PLANNED | M53 |
| MAINT-0016 | maintenance | 0016-development-protocol | COMPLETE | none |
| MAINT-0017 | maintenance | 0017-ci-task-delivery | COMPLETE | MAINT-0016 |
| MAINT-0028 | maintenance | 0028-environment-import | COMPLETE | M22 |

Human-approved2026-10-13 maintenance0017:T006 replaces the active separate
receipt/closure PR procedure with one PR plus a same-private-repository
durable native evidence release (ADR-0015). T001-T006 are delivered: PR#83
MERGED at f3b01e82, current full run38404578817 all11 jobs/gate accepted,
owned cleanup observed, and published prerelease/nonlatest evidence-0017-T006
assets/native identities/digests/CRC independently re-downloaded and verified
twice with the tag at the exact merge. Archived review plus actual T001-T006
evidence establish code/spec/plan/tasks convergence and maintenance COMPLETE.
Recovery dated2026-10-13 qualifies former pending/[v] facts as prepublication;
these late clerical records travel in the next ordinary0015:T006 PR, never a
separate closure PR/direct main write. Prior multi-PR records below retain
historical original acceptance. No GPU demo applied to maintenance and no new
product approval was supplied by that receipt. M15's later closure is recorded
below; exact identities and durable evidence links remain owned by0017 tasks.

Human-approved2026-10-14 maintenance0017:T007 removes routine local full-matrix
duplication and repeated context/evidence handling; protected CI, live/GPU
acceptance, approval and durable single-PR delivery remain unchanged. T001-T007
are delivered: T007 PR#90 reviewed2b14b509 merged07d7b870, full run38569639917
all11 checks/gate accepted, owned cleanup and published re-downloaded
evidence-0017-T007 native identities/assets/digests/CRC verified. Its owning
ledger records exact proof and contract convergence; no new GPU demo applies.
Only these late facts reconcile on ordinary0018:T003a before readiness;
T003a, T004 and the M16 close-out delivery are verified (below).

Order is deterministic, not permission to skip an incomplete dependency.
M15's Phase 13a/13b split and complete integration contract were explicitly
approved on 2026-10-12 in 0015:T001; its documentary approval is delivered
with observed PR#63 CI, not physics implementation at that revision. T002
dependency/private registration integration is delivered in PRs#67/#68.
Human-requested 0017:T005 guarded merge clarification is delivered in PRs #69/#70
with full/source and lightweight/receipt CI, native exact-head merges and owned
cleanup observed. Completion bookkeeping PR #71 is MERGED at e6ad4283 after
its own lightweight run38272002345 scope/state/quality-gate pass and owned
cleanup. T003 public types/abstract interface is delivered in PRs #72/#73
with full source and lightweight receipt CI; T004 backend/local CPU/quality
acceptance, fresh full CI and clean source/receipt delivery observed in
PRs #76/#77 after verified bridge shutdown/replacement (KI-0014); owned cleanup
observed. Completion bookkeeping PR #78 is MERGED at f51feee after its own
lightweight run38391742849 scope/state/quality-gate pass; owned closure local/
remote branches are absent. Recovery #79 is MERGED at0bcd546 after its own
run38393182977 scope/state/gate pass and owned cleanup. T005 approved ECS
components/sample sync is delivered in PRs #80/#81 with local/full source
CI and lightweight receipt acceptance, exact-head merges and owned cleanup.
T006 actual physics_demo/live acceptance is delivered in PR#84 at2b63a8b1;
full run38412500293 all11 jobs/gate pass, owned cleanup and published native
evidence-0015-T006 receipt/assets/digests/CRC verified. The user's2026-10-13
one-PR request consolidated T007 architecture and former T008 convergence/
closure into one atomic T007, preserving all criteria and T008 provenance.
Pre-CI final code/spec/plan/tasks/DoD convergence is recorded in the ledger.
PR#85 is MERGED at987bb325, reviewed138169d; run38421987761 documentary
scope/state/quality-gate succeeds, engine/analysis/format explicitly NOT
APPLICABLE/skipped, not passing tests. Published evidence-0015-T007 receipt/
assets re-downloaded and verified against native identities/gate/tag/cleanup,
SHA256/raw artifact digests/CRC; both owned refs absent, clean main at merge.
These observed facts establish M15 COMPLETE and reconcile its historical
[v]/VALIDATION_PENDING snapshot in this ordinary0018:T000 approval/roadmap PR.
No second M15 closure PR or direct main completion write. The human now
approves scene authoring/visual quality before controller (ADR-0016).
MAINT-0016 is maintenance, not engine milestone M16.
`COMPLETE` means the recorded milestone acceptance at its delivered
revision; no historical sanitizer/static-analysis run is invented.

2026-10-09 recovery: M5's original RenderDoc parity comparison was explicitly
unperformed (0005:T012). The human waived only that historical comparison;
0005:T012b records amended acceptance, not a passing capture result.
On 2026-10-12 the human authorized completion of manually checked milestones
before M15 and accepted the missing M8/M9 historical captures. Their owning
spec/plan/task receipts preserve the absence of GPU pass/content inspection.
The human separately confirmed M14's full import/render/save/reload, same
mesh, clean validation and repeated-load single-upload workflow in 0014:T011.
T017 and 0014:T012 close the documentary convergence with amendment `50edba4`
in PR #62 and all nine checks passing in run 38230977712. M5-M14 closure is
restored from owning ledgers and current human acceptance; no delivered code
or historical tests were replayed. PR #62 was subsequently human-merged at
`55b331f` on 2026-10-12 after all nine head checks passed at `30eaa73`
(run 38233586078). M15 T001 now records a separate explicit architecture
approval; T002-T008 remain unstarted. Later quality gates are not backdated
into historical milestone evidence or revisions preceding their runs.

## Approved scene-authoring queue (2026-10-13)

Approval: the user accepts the preceding recommendation and requests all
roadmap/status/context documentation for the next `/new` and `/next`;
[ADR-0016](docs/decisions/ADR-0016-scene-authoring-priority.md) records exact
scope versus still-required technical approval gates. Priority is approved,
not implementation. Milestone numbers and feature IDs are independent.

M17/0019, M18/0020, M19/0021 and M20/0022 are COMPLETE (M18: T000-T005 delivered through PR#103-PR#111, the last PR#111 reviewed 71f9d6ec, merge af7aabd2, documentary run38911159072; each verified with gh/git). M19/0021: its bundle (spec, plan, research, tasks T000, T001, T001a, T002-T007) was prepared by 0020:T005; T000 (architecture research and the human's approval of ADR-0020, 2026-10-16) is delivered (PR#112, verified 2026-10-20), T001 (additive RHI) is delivered (PR#114), T001a (scene renderer extraction and the frame-in-flight fix) is delivered (PR#115, merge 88666284, run 39441523527; verified 2026-10-20) and T002 (the editor's Viewport and Renderer tabs on the scene renderer) is delivered (PR#116, merge d7f072eb, run 39456199261; verified 2026-10-23); T003 (the `ecs::Light` component and its scene persistence) is delivered (PR#117, merge 92bfdb0f, run 39953339620; verified 2026-10-23); T004 (editor light authoring and the `LightData` shader padding fix) is delivered (PR#118, merge 36b94a03, run 39961916816; verified 2026-11-02); T005 (the sun's shadows in the Renderer tab and the `ShadowCascadeData` shader padding fix) is delivered (PR#119, merge 33b3b638, run 41447097167; verified 2026-11-02); T006 (the live lit-scene and persistence acceptance and measurements) is delivered (PR#120, merge c1ec4fb2, documentary run 41455170262; verified 2026-11-02); T007 (convergence, DoD and the prepared M20 bundle) is delivered (PR#121, reviewed 818e1f1b, merge acddab52, run 41457896572 with `quality-gate` success; verified 2026-11-03 with gh/git, branch absent). With T007's recorded final convergence and DoD, M19 is COMPLETE. M20/0022 is COMPLETE: its bundle was prepared by 0021:T007; T000 (material/texture architecture research and the human's decision, [ADR-0021](docs/decisions/ADR-0021-textured-pbr-material-assets.md)) is delivered (PR#122, reviewed 9cd87a2c, merge 2a6a603a, documentary run 41611546348; verified 2026-11-03 with gh/git) and T001 (the additive RHI texture path) is delivered (PR#123, reviewed 61408807, merge e386e7e, run 41621791323; verified 2026-11-03 with gh/git, branch absent) and T002 (material and texture assets, the catalog and the licensed content) is delivered (PR#124, reviewed c1851e0e, merge 0b564fcd, run 41656706984; verified 2026-11-03 with gh/git, branch absent) and T003 (the tangent basis and the 36 B mesh attribute layout) is delivered (PR#125, reviewed ffec272f, merge 37038e4a, run 41667996602; verified 2026-11-03 with gh/git, branch absent) and T003a (the 64 B material record, the five-map fragment shader and the frame-synchronized `update_material`) is delivered (PR#126, reviewed af8acbfd, merge b204db7d, run 41684324670; verified 2026-11-04 with gh/git, branch absent) and T004 (the optional `MaterialRef` scene component, per-entity material draws and the removal of `MeshRenderer::material`) is delivered (PR#127, reviewed a5260424, merge 1ff8a255, run 41806046770; verified 2026-11-04 with gh/git, branch absent) and T005 (the Inspector Material entry, undoable assignment and material edits, texture slots and saving dirty materials) is delivered (PR#128, reviewed f1f377f8, merge d366bcd5, run 41818876943; verified 2026-11-05 with gh/git, branch absent) and T006 (the complete real-editor material and persistence acceptance, a documentation-only delta) is delivered (PR#129, reviewed 2fac7f6e, merge 7821a61a, run 42029286955; verified 2026-11-05 with gh/git, branch absent) and T007 (the M20 convergence, three convergence fixes and the documentation-only M21 bundle) is delivered (PR#130, reviewed a4a552cf, merge 7516dc4f, full run 42062427167 with all 11 jobs success including `quality-gate`; verified 2026-11-06 with gh/git, branch absent). With T007's recorded final convergence and DoD, M20 is COMPLETE. Later IDs and
slugs below are reservations, not links to nonexistent files or permission
to choose arbitrary unchecked tasks. Work proceeds in table order; prepare
the next reserved bundle from this approved scope during current-stage final
convergence, with its own first research/architecture-approval checkpoint.
Activate that successor only after current delivery/dependencies are verified;
reconcile actual prior completion in its ordinary branch before offline
readiness checks. Never infer renderer/API/serialization approval from order.

| Work item / feature | Phase | Approved scope and dependency | Observable exit before successor |
|---|---|---|---|
| M16 / 0018-editor-viewport-selection | 11c | After M15: viewport click picking, shared selection, input/lifetime/DPI safety; sane fresh dock layout. [Spec](.specify/specs/0018-editor-viewport-selection/spec.md) (COMPLETE). | Visible supported geometry selects the nearest covered entity, empty click deselects, hierarchy/inspector/gizmo agree, input is not stolen, stale results never select recycled/reloaded entities; actual GUI/validation proof. |
| M17 / 0019-editor-authoring-essentials (COMPLETE) | 11d | After M16: names, duplicate, frame-selection, undo/redo for creation/deletion/transforms. Ownership, persistence and hierarchy-duplication semantics require research/approval. | Names persist; duplication and undo/redo preserve approved hierarchy/reference semantics; framing works for imported and builtin bounds. |
| M18 / 0020-project-assets-static-import (COMPLETE) | 12b-import | After M17/M14: user-facing project-managed glTF2 import, GLB preferred/.gltf retained; catalog/relaunch UUID resolution incl. builtin content; node transforms, required primitives, normals/UVs. Import ownership/catalog format/schema gates (approved by ADR-0019, 2026-10-15). | Import a non-hardcoded static opaque asset; meaningful errors for unsupported data; save/restart/reload resolves the same mesh without manual preloading or lost sidecars. |
| M19 / 0021-editor-lit-scene-rendering (COMPLETE; T000-T007 delivered, PR#112-PR#121) | 12c-lit | After M18/M7/M8/M9: reusable editor scene renderer, existing PBR/directional/point/cluster/directional-shadow integration, editable persistent scene lights. Module/render-graph/API/ownership gates (approved by ADR-0020, 2026-10-16). [Spec](.specify/specs/0021-editor-lit-scene-rendering/spec.md). | Editor meshes respond to authored lights and directional shadows; save/restart/reload preserves light state; clean actual rendering validation. |
| M20 / 0022-textured-pbr-material-assets (COMPLETE; T000-T007 delivered, PR#122-PR#130) | 12d-materials | After M19: stable material/texture assets and inspector/assignment; basecolour/normal/roughness/metallic/AO maps, tangent basis, correct colour space and mipmaps; small licensed PNG/JPEG rock/wood/metal assets. Data-format/GPU-layout/texture-lifetime gates. | Material maps visibly affect supported geometry correctly; colour vs data maps differ correctly; references/authoring survive restart, no transient GPU slots/pointers serialized. |
| M21 / 0023-asset-browser-placement (COMPLETE; T000-T006 delivered, PR#131-PR#138) | 12b-browser | After M20/M16: searchable catalog, rendered thumbnails/preview pane using scene renderer, drag/drop creating selected entities with explicit placement. Preview/cache/resource and placement gates (approved by ADR-0022, 2026-11-06). Basic list may appear earlier. | Browse/preview mesh/material/texture assets, place and edit them without hardcoded paths; saved placements reload with original references. Hierarchy reparent drag/drop is not this capability. |
| M22 / 0024-hdr-skylight (COMPLETE 2026-12-01; T000-T007 delivered, PR#139-PR#148; bundle prepared by 0023:T006; T000 recorded the human's architecture approval, ADR-0023, and is delivered (PR#139); T001 (the sampled-image RHI path) is delivered (PR#140), T001a (the compute side of the RHI) is delivered (PR#141), T002 (the environment asset kind) is delivered via PR#142, T003 (the GPU environment build) is delivered via PR#143, T003a (the shader integration and renderer inputs) is delivered via PR#144, T004 (the environment authoring and persistence) is delivered via PR#145, T005 (the visible-environment pass and the browser/preview finish) is delivered via PR#146, T006 (the real-editor acceptance) is delivered via PR#147, T007 (the convergence, the DoD record and the M23 handoff) is delivered via PR#148, T000 re-split T001/T001a and T003/T003a) | 12e-skylight | After M21: preserved floating-point HDR environments, diffuse/specular IBL with roughness filtering/BRDF support, authoring controls; visible sky optional. Texture/cubemap/prefilter/memory/renderer gates. | Environment actually illuminates diffuse objects and rough/metal reflections; correct HDR/exposure handling under approved design; authored environment survives reload. A sky image alone cannot pass. |
| M23 / 0025-spotlights (approved 2026-12-28, [ADR-0058](docs/decisions/ADR-0058-spotlights.md), tasks T001-T008; replaces the draft of 2026-12-01) | 8c-spotlights | Cone lights with an outer and an inner angle, edited in the Inspector with their outline in the view and saved in scene version 10: on surfaces, in the fog and on particles, with a fog strength per light and shadows for up to four at a time. | The human accepts the night scene in motion and its new golden cases on both hosts, and the nineteen present cases do not change ([demo](.specify/specs/0025-spotlights/plan.md#human-demo)). |
| M24 / 0026-collision-authoring (COMPLETE 2026-12-03; bundle prepared and opened by 0026:T000, the playable-character priority of ADR-0024; T001 approved the architecture as ADR-0025 on 2026-12-03; T002 delivered the physics data model (PR#152), T002a scene persistence (PR#161), T003 Inspector authoring (PR#162), T003a the collider overlay (PR#164), T004 the live acceptance (PR#165) and T005 converged M24 and prepared the 0029 bundle (PR#166)) | 13a-authoring | First stage of the playable-character block, after M22 and MAINT-0028 (no longer after M23): explicit collision authoring before controller. Existing root/meter/box-sphere/runtime-ID boundaries stay until approved extension; broader shapes/persistence/ownership gates. | Visible models are not assumed collidable; authored collision dimensions/poses and references remain correct across the approved scene workflow. Editor Play/Stop is the separate milestone M26 (ADR-0024). |
| M25 / 0027-reference-scene-acceptance (approved 2026-12-29, [ADR-0061](docs/decisions/ADR-0061-nature-reference-scene.md), tasks T001-T008; after M52 and M53) | 12f-reference | The nature reference scene: a forest valley with a camp and a viewpoint, by day, at night and in a storm, with colliders of a model's own shape and cheaper forests. | The human walks the path and accepts the scene; at most 16.7 ms of GPU time on the M2 Pro at 1920x1080 and High; import, place, edit, save, exit, restart and reload keep every reference ([demo](.specify/specs/0027-reference-scene-acceptance/plan.md#human-demo)). |
| M26 / 0029-editor-play-stop (COMPLETE 2026-12-04, bundle prepared by 0026:T005; T000 recorded the human architecture approval, ADR-0026 accepted 2026-12-03 (PR#167); T001 delivered the `aurore_simulation` module (PR#168), T002 the Play session (PR#169), T002a editing on the runtime copy and the Play refusals (PR#170), T003 the controls and mode indication (PR#171), T004 the live acceptance (PR#172) and T005 converged M26 and prepared the 0030 bundle (PR#173); follows M24) | 13c-playmode | After M24: the editor's Play/Stop simulation: the physics synchronization becomes engine code, the editor runs bodies in Play and restores the scene exactly on Stop. Runtime-state, ownership and snapshot gates. | Press Play: authored bodies fall and settle; press Stop: the scene is exactly as before; undo history and selection stay coherent. |
| M27 / 0030-input-actions (COMPLETE 2026-12-04, bundle prepared by 0029:T005; T000 recorded the human architecture approval, ADR-0027 accepted 2026-12-04 (PR#174); T001 delivered the `aurore_input` action layer with keyboard and Raw Input mouse (PR#175), T001a the simulation tick clock (PR#176), T002 GameInput gamepads (PR#177), T003 Play capture, routing and the Input panel (PR#178), T004 the live acceptance with a PS5 DualSense (PR#179) and T005 converged M27 and prepared the 0031 bundle (PR#180); follows M26 in the execution order) | 13d-input | After M22 (independent of M26): named input actions over keyboard, mouse and gamepad, cursor capture and relative mouse, a fixed-update-friendly input snapshot. Public input API gate. | Move, look and jump actions work from keyboard/mouse and a gamepad in a runtime context; the editor shortcuts and ImGui input keep working. |
| M28 / 0031-character-controller (COMPLETE 2026-12-04, bundle prepared by 0030:T005; T000 recorded the human architecture approval, ADR-0028 accepted 2026-12-04 (PR#181): Jolt `CharacterVirtual` behind a Jolt-free character API, a saved `CharacterController` component with tunable fields, `move` relative to the view's yaw at Play start, a committed course scene; T001 the physics character surface (PR#182), T002 the component, scene entry and character system (PR#183), T002a the editor authoring surface (PR#184), T003 the Play reference yaw and the course (PR#186), T004 the live acceptance with the human's recorded waiver of the unexecuted scenarios (PR#187) and T005 converged M28 and prepared the 0032 bundle (PR#188); follows M27 in the execution order) | 13b-controller | After M24, M26 and M27: a capsule character on Jolt's character support behind the Jolt-free interface: walking, jumping, slopes, steps, ground detection, blocked by walls; ADR-0013 shape/query/boundary amendments. | In Play, a capsule walks and jumps on the authored scene and is stopped by walls and floors. |
| M29 / 0032-character-camera (COMPLETE 2026-12-04, bundle prepared by 0031:T005; T000 records the human architecture approval, ADR-0029 accepted 2026-12-04: a saved `Camera` component, a per-tick `CameraSystem` in `aurore_simulation`, a Jolt-free sphere cast pulling the camera in, the follow camera rendering in Play, `move` relative to the live camera yaw, the extended character course; T000-T004 delivered (PR#189-#194; T004's unexecuted live matrix waived by the human, not passed) and T005 converged M29 and prepared the M30 bundle (PR#195); follows M28 in the execution order) | 13e-camera | After M27 and M28: a camera component and a third-person follow camera with obstruction handling, chosen as the scene's rendering camera in Play. | The camera follows the character smoothly and does not clip through walls; the editor camera is unchanged outside Play. |
| M30 / 0033-playable-walking-skeleton (COMPLETE 2026-12-05, bundle prepared by 0032:T005: spec R1-R6, plan, research, tasks T000-T005; T000 is the research and human approval gate, its decisions recorded as ADR-0030 (accepted 2026-12-04: a generated starter scene with the sky, four committed Poly Haven CC0 props, static colliders plus pushable crates, File > Load, render interpolation of everything that moves in Play moved from M31); T000 delivered (PR#196), T001 delivered (PR#197), T001a delivered (PR#198), T002 delivered (PR#199), T003 delivered (PR#200), T004 delivered (PR#201) and T005 converged M30 and prepared the M31 bundle (PR#202; the human chose M31 next, 2026-12-05); follows M29 in the execution order) | 13f-walking-skeleton | After M24-M29: the integrated vertical slice #5 on a starter scene (a floor and a few props from the existing import and material paths): walk, jump and look around in Play, end to end, with real-hardware logs. | A person walks, jumps and looks around the starter scene in the editor's Play mode; no screenshot-only or code-reading substitute. |
| M31 / 0034-character-polish (COMPLETE 2026-12-05, bundle prepared by 0033:T005 after the human chose it as the next stage ("M31 character (Recommended)"); interpolation moved to M30 by ADR-0030; T000 obtained the human's decisions, recorded as ADR-0031 (accepted 2026-12-05: a blocky body of three built-in cubes as children of the player with a Steel visor, the simulation turning the root's yaw toward the move direction at 720°/s, no editor rule change), delivered (PR#203); T001 (PR#204), T002 (PR#205), T003 (PR#206) and T004 (PR#207) delivered; T005 converged M31 and prepared the M32 bundle (PR#208) after the human chose the nature and atmosphere block (ADR-0032); follows M30 in the execution order) | 13g-character-polish | After M30: a character mesh and facing; animation stays Phase 14. | The character has a visible body that faces its walking direction. |
| M32 / 0035-physical-sky (COMPLETE 2026-12-06, bundle prepared by 0034:T005; T000-T004 delivered (PR#209-PR#217) and T005 converged M32 and prepared the 0036 M33 bundle (PR#218); T000 obtained the human's decisions, recorded as ADR-0033 (accepted 2026-12-05: Hillaire 2020 lookup tables on the GPU with RHI additions, physical light units with EV100 exposure and scene format version 2 with a look-preserving migration, a camera froxel volume for aerial perspective, the environment rebuilt from the sky on change, a `sky` entry with the sun as the first directional light, a new generated sky scene, no measurement, the HDR target deferred to M33); tasks re-split into T000, T001, T001a, T001b, T002, T002a, T002b, T003, T004, T005; the first stage of the nature and atmosphere block, ADR-0032; follows M31) | 17a-sky | After M31: a physically based sky and sun from an atmosphere model and the sun direction, a sun disc agreeing with the directional light, aerial perspective on the scene, sky lighting, authoring and persistence. | The scene has a physically based sky and sun that light it and haze the distance, set by the sun's direction. |
| M33 / 0036-volumetric-fog (COMPLETE 2026-12-07, opened 2026-12-06 by 0036:T000; T000-T005 delivered (PR#219-PR#228); T005 converged M33 and prepared the 0037 M34 bundle; bundle prepared by 0035:T005 from the ADR-0032 reservation; T000 obtained the human's decisions, recorded as ADR-0034 (accepted 2026-12-06: an AAA-style camera froxel volume (8 x 8 px by 128 slices) with analytic height fog beyond, an RGBA16F HDR target and a post pass applying fog, aerial perspective, exposure and ACES, exponential height fog with animated 3D noise, the sun with cascaded-shadow light shafts, the sky ambient and point lights, temporal reprojection with jitter, scene format version 3, a new generated fog scene, no measurement); tasks re-split into T000, T001, T001a, T002, T002a, T002b, T003, T004, T005, then T002c added 2026-12-07 for KI-0021; follows M32) | 17b-fog | After M32: volumetric fog lit by the sun and the sky, light shafts from the sun's shadows, a stable image, authoring and persistence. | The outdoor scene shows sunlit volumetric fog with visible light shafts behind occluders, consistent with the sky and sun and changing with them. |
| M34 / 0037-terrain (COMPLETE 2026-12-09, opened 2026-12-07 by 0037:T000; T000-T005 delivered (PR#229-PR#241); T005 converged M34 and prepared the 0038 M35 bundle; bundle prepared by 0036:T005 from the ADR-0032 reservation; T000 obtained the human's decisions, recorded as ADR-0035 (accepted 2026-12-07: a chunked height field with CDLOD morphing, a splat map with height blending, triplanar rock and tiling breakup, a private Jolt height field, generate/import plus full sculpt and paint brushes, scene format version 4 with sidecar files, CC0 dirt and grass, a generated terrain scene, no measurement); tasks re-split into T000, T001, T001a, T002, T002a, T002b (split from T003 on 2026-12-08), T003, T003a, T003b, T003c, T003d (added 2026-12-09 for KI-0022: reverse-Z, a long view range and a separate shadow distance, ADR-0036), T004, T005; follows M33) | 17c-terrain | After M33: a terrain with relief, layered dirt, grass and rock materials, collision, authoring and persistence. | In the editor an outdoor terrain with visible relief shows dirt, grass and rock blended by the approved rules under the M32 sky and the M33 fog, and the character walks on it in Play. |
| M35 / 0038-vegetation (COMPLETE 2026-12-11; T000-T006 delivered (PR#242-PR#255; T006's delivery folded by 0039:T000); T006 converged M35 without an M36 bundle (deferred by the human 2026-12-11), opened by 0038:T000; bundle prepared by 0037:T005 from the ADR-0032 reservation; T000 obtained the human's decisions, recorded as ADR-0037 (accepted 2026-12-09: imported alpha-tested cards plus procedural grass blades, GPU-driven culling with indirect draws, Crysis-style bending with one scene wind shared with the fog, stored instances filled by rules and edited by brushes, tree collision and grass bending around the character, scene format version 5 with a `.veg` sidecar, a small CC0 set, an informational frame-time measurement); tasks re-split into T000, T001, T002, T002a, T003, T003a, T003b, T004, T004a, T004b, T005, T005a, T005b (added 2026-12-11 for the grass shadows), T006; T000-T005 delivered (PR#242-PR#252: the decisions, alpha-tested, double-sided, translucent foliage materials, the vegetation data, the scene wind and scene format version 5, then the scatter-by-rules fill, the Add/Erase brushes and the terrain re-snap, then the GPU culling and indirect drawing of the stored plants, then their bending in the shared wind, then the procedural grass with character bending, then the vegetation authoring in the editor, then the tree trunks colliding in Play, then the five CC0 plant models and the generated vegetation scene, then the live acceptance on the real editor); T006's convergence review found that the grass casts no shadows and the human chose a fix task (T005a records it, T005b implements it); follows M34) | 17d-vegetation | After M34: alpha-tested foliage, instancing, wind and scattering over the terrain, authoring and persistence. | In the editor the terrain is covered by grass and plants scattered by the approved rules, drawn with alpha-tested leaves that cast and receive the sun's shadows, moving in the wind under the M32 sky and the M33 fog, and the character walks among them in Play. |
| M36-M37 (reserved by ADR-0032, 2026-12-05; DEFERRED 2026-12-11 by the human at 0038:T006, ADR-0032 amendment: no M36 bundle prepared; M36 resumed by the human on 2026-12-26, see its own row; M37 on 2026-12-27, the same) | 17e-clouds, 16a-particles | In order, when the human resumes the block: M36 volumetric clouds; M37 GPU particles for the outdoor scene. Each design is gated in its own first task. | Each stage's observable exit is fixed when its bundle is prepared. |
| M38 / 0039-agentic-audit (COMPLETE 2026-12-11, PR#256-PR#257; opened by 0039:T000; first stage of the agentic and cross-platform foundation program, [ADR-0038](docs/decisions/ADR-0038-agentic-foundation-program.md): the human chose "Audit puis outils (Recommandé)", "Backend Metal natif", "Large, avec garde-fous (Recommandé)"; T000 delivered (PR#256); T001 converges M38 with the human's re-plan (ADR-0038 amendment: "Protocole d'abord (Recommandé)", "Un lot par objectif (Recommandé)", "Réduire + nightly (Recommandé)"); tasks T000 (record the program, close M35, audit) and T001 (the human's disposition of the re-plan, the next bundle); follows M35) | 0b-audit | A read-only audit of code, build, tests, CI and protocol, then the human-approved re-plan of stages 2-7 (tooling, workflow, architecture, cross-platform, Metal, editor UI). | An evidence-backed audit report exists and the human has approved the re-planned program and the next stage's bundle. |
| M39 / 0040-workflow-v2 (COMPLETE 2026-12-12, PR#258-PR#263; opened by 0040:T000; bundle prepared by 0039:T001; opened by 0040:T000 after M38's verified delivery; ADR-0038 amendment; tasks T000 (ADR-0039 and the approved protocol texts), T001 (same-PR delivery, `deliver.ps1`), T002 (generated status and rollups, evidence lint), T003 (per-PR and nightly CI, CTest labels), T004 (`/objective`, shorter instructions), T005 (convergence through a real `/objective` run for M40)) | 0b-workflow | A lighter, objective-driven protocol: same-PR delivery, one delivery command, generated state, a reduced per-PR CI with a nightly full matrix, `/objective` with one decision batch per objective. | A task is delivered with its own record by one command, the dashboards are generated, and `/objective` has prepared the M40 bundle from one human decision batch; before/after start-up tokens and CI time are recorded. |
| M40 / 0041-agent-harness (COMPLETE 2026-12-13, planned 2026-12-12 by 0040:T005, the first `/objective` run; ADR-0040 accepted from the human's decision batch; tasks T001-T004b and T008, re-scoped by ADR-0041 on 2026-12-13; [demo](.specify/specs/0041-agent-harness/plan.md#human-demo)) | 0b-tooling | The editor's logic as a library, its state in `EditorApp`, a command registry with one result type, `--scene`/New Scene/`--log-file`, an agent-agnostic workflow (`.agents/`, `scripts/dev.ps1`). | Commands run through the registry, a scene opens by flag, any agent follows the workflow and builds with one script; the human demo is given. |
| M41 / 0042-editor-automation (COMPLETE 2026-12-17, [demo](.specify/specs/0042-editor-automation/plan.md#human-demo), planned 2026-12-12 by 0040:T005 with M40; ADR-0040 as amended; tasks T001-T009 with T005a-T005c moved from 0041 by ADR-0041; follows M40) | 0b-tooling | Persistent entity GUIDs (scene v6), component JSON get/set, a current-user named-pipe endpoint, the `aurore` tool and its `aurore mcp` bridge, deterministic frames, colour capture to PNG, per-pass GPU timings, scenario replay, pixel comparison with 1080p references in Git LFS, unattended runs. | An agent drives the editor from PowerShell and any MCP agent, replays a scenario and passes or fails the reference suite without a human; the human demo is given. |
| M42 / 0043-architecture-layering (planned 2026-12-17 by `/objective` "architecture and cleanup (M42-M45)"; [ADR-0042](docs/decisions/ADR-0042-layering-and-hygiene.md) accepted from the human's decision batch; tasks T001-T008 with T004b) | 0b-architecture | Dependencies point down only: an `ecs` kernel on `core`, `world`, `procedural` and `scene_io` modules, `core::AssetId`, `expected` at module boundaries, crash-safe saves with content-addressed sidecars, logging without spdlog in headers, UTF-8 paths, legacy samples retired, shared RHI test fakes. | A layering test proves no scene or simulation module links the renderer, a crash during a save leaves the previous scene loadable, a non-ASCII project opens (KI-0023), the goldens are unchanged and the human demo is given. |
| M43 / 0044-backend-neutral-rhi (planned 2026-12-17 with M42; [ADR-0043](docs/decisions/ADR-0043-backend-neutral-rhi.md); tasks T001-T009; follows M42) | 0b-architecture | Capabilities, per-pipeline push constants, exception-safe frames, `ShaderBlob` and a shader library with a Metal-source probe, GPU layouts generated from Slang, one upload service, a hybrid bindless table plus typed parameter blocks, renderer features out of `rhi::Device`. | `rhi::Device` names no renderer feature and shaders carry no `vk::binding`; the goldens pass with zero changed pixels; the Metal probe report exists; the human demo is given. |
| M44 / 0045-graph-frame-pipeline (planned 2026-12-17 with M42; [ADR-0044](docs/decisions/ADR-0044-graph-frame-pipeline.md), amending ADR-0006; tasks T001-T009 with T005a-T005b; follows M43) | 0b-architecture | A complete RDG-style render graph (buffers, compute, load/store, transient aliasing, async compute where faster) building every view's frame, feature modules, CPU culling, quality profiles with a runtime switch, an in-frame time-sliced sky rebuild. | No manual barrier remains in the renderer or editor; profiles switch live; the goldens at High are unchanged; before/after barrier, memory and timing tables are recorded; the human demo is given. |
| M45 / 0046-jobs-and-scale (planned 2026-12-17 with M42; [ADR-0045](docs/decisions/ADR-0045-jobs-physics-scale-asset-residency.md), amending ADR-0013 and ADR-0037; tasks T001-T008; follows M44) | 0b-architecture | One job system on enkiTS shared with Jolt, settings-driven physics capacity with per-tile tree compounds, a CPU asset database and an async budgeted residency manager replacing `AssetManager`, a world-partition ADR proposed to the human. | A 50,000-tree forest enters Play with collisions, assets load and unload under budget, the world-partition ADR is answered, and the human demo is given. |
| M46 / 0047-cross-platform (approved 2026-12-21, [ADR-0047](docs/decisions/ADR-0047-cross-platform-foundations.md) and [ADR-0048](docs/decisions/ADR-0048-host-aware-delivery.md), 22 tasks including T004a and T015a to T015c) | 0b-crossplatform | Windows primary, Apple Silicon CPU builds, SDL3 and AppKit on Mac, ImGui via RHI, native tools, host selection and CI. | Prove portable CPU coverage, Metal libraries, automation, native input and dialogs, Mac-only delivery without Windows jobs, Windows editor parity, full CI and the two-host demo. |
| M47 / 0048-metal-backend (approved 2026-12-23, [ADR-0051](docs/decisions/ADR-0051-metal-backend.md), tasks T001-T011) | 0b-metal | One push-constant layout and richer reflection, one GPU conformance suite on the public RHI, a Metal 4 backend with metal-cpp. | The suite passes on the RX 7900 XTX and the M2 Pro with clean validation, the Windows goldens stay at zero changed pixels, and the triangle shows on both hosts ([demo](.specify/specs/0048-metal-backend/plan.md#human-demo)). |
| M48 / 0049-mac-editor (approved 2026-12-24, [ADR-0052](docs/decisions/ADR-0052-mac-editor-and-image-parity.md), tasks T001-T012; includes the former M49) | 0b-metal | The editor, its automation and the samples on macOS, FLIP between backends, exact Mac references, full Retina density, frame times. A second Metal queue and the parity table are deferred (human, 2026-12-24). | Nine golden cases pass on both hosts with clean validation, the Windows ones at zero changed pixels, and the Mac editor passes the live check ([demo](.specify/specs/0049-mac-editor/plan.md#human-demo)). |
| M49 / 0051-editor-ui (approved 2026-12-24, [ADR-0054](docs/decisions/ADR-0054-editor-interface.md), tasks T001-T013) | 0b-editor-ui | Our own widgets, style, font and icons with ImGui hidden below, one view and a new arrangement, one table of keys, tools with local axes and snapping, a question before unsaved work is lost, several entities, described fields, a command palette, captures of the whole window. | The human accepts the interface on both hosts, the nine golden cases do not change, and KI-0030, ED-8 and ED-12 are closed ([demo](.specify/specs/0051-editor-ui/plan.md#human-demo)). |
| M50 / 0050-vegetation-lod (approved 2026-12-24, [ADR-0053](docs/decisions/ADR-0053-plant-levels-of-detail.md), tasks T001-T006 and T005a) | 17d-lod | Automatic simplified versions of plants, a cache on the machine, a choice per plant and view on the GPU, a dithered cross-fade. | `grass`, `grass_low` and `foliage` take at most 8.33 ms on the M2 Pro at full density, and the human accepts their image ([demo](.specify/specs/0050-vegetation-lod/plan.md#human-demo)). |
| M36 / 0052-volumetric-clouds (approved 2026-12-26, [ADR-0055](docs/decisions/ADR-0055-volumetric-clouds.md), tasks T001-T012) | 17e-clouds | Clouds computed from maps and noise in one system with the fog, as in Red Dead Redemption 2: two layers, thin high clouds, the inside of clouds, shadows, sky light, and weather states with a sequence. | The human accepts the five weather states in motion and the new golden cases on both hosts, and the nine present cases do not change ([demo](.specify/specs/0052-volumetric-clouds/plan.md#human-demo)). |
| M37 / 0053-particles (approved 2026-12-27, [ADR-0056](docs/decisions/ADR-0056-particles.md), tasks T001-T011) | 16a-particles | Dust, pollen and leaves in the wind, and rain and snow from the weather, moved on the GPU around the camera: a map from above for cover, splashes, wet surfaces, leaves that land and rise with gusts and the character. | The human accepts dust, leaves, rain, wet ground and snow in motion and the new golden cases on both hosts, and the twelve present cases do not change ([demo](.specify/specs/0053-particles/plan.md#human-demo)). |
| M51 / 0054-skeletal-animation (approved 2026-12-28, [ADR-0057](docs/decisions/ADR-0057-skeletal-animation.md), tasks T001-T010) | 14a-animation | Skinned glTF models with their skeleton and clips, moved by one compute pass that every other pass draws from, an `Animator` with a preview in the editor, a run key and an acceleration, and idle, walk, run, jump and fall chosen by the real movement. | The human accepts the character in motion in the particle scene and the character course and the new golden cases on both hosts, and the cases without it do not change ([demo](.specify/specs/0054-skeletal-animation/plan.md#human-demo)). |
| M52 / 0055-time-of-day (approved 2026-12-29, [ADR-0059](docs/decisions/ADR-0059-time-of-day.md), tasks T001-T007) | 17f-time | A time of day that moves the sun, a moon and stars at night, a steady light of the sky while the sun moves, and an exposure that adapts to the image, in scene version 11. | The human accepts a whole day in motion and its new golden cases on both hosts; KI-0034 is closed ([demo](.specify/specs/0055-time-of-day/plan.md#human-demo)). |
| M53 / 0056-glow-and-fire (approved 2026-12-29, [ADR-0060](docs/decisions/ADR-0060-glow-and-fire.md), tasks T001-T006) | 16b-fire | Glowing materials (material format 2), a halo around bright places, and a `Fire` component with flames, embers, smoke and a flickering light, in scene version 12. | The human accepts the camp at night in motion and its new golden cases on both hosts ([demo](.specify/specs/0056-glow-and-fire/plan.md#human-demo)). |

ADR-0024 (2026-12-03) amends this order: the playable-character block (M24, then M26-M30, with M31 after) comes before M23 and M25, which resume after M30. ADR-0032 (2026-12-05) then places the nature and atmosphere block (M32-M37) after M31, with M25 as its capstone after M37 and M23 deferred until after the block. Its amendments of 2026-12-28 place M51 (Phase 14), then M23, before M25. Its amendment of 2026-12-29 resumes M25 after M52 and M53. Each reserved bundle is prepared by the previous milestone's final task; no controller bundle is invented here. The
reference scene does not satisfy the playable-controller vertical slice.
Terrain, full GI, ray tracing, all import formats, cooking/streaming and broad
hot reload remain deferred. Optional spot/point shadows do not silently become
mandatory gates; the editor Play/Stop preview is the scheduled milestone M26.

0018:T000 and T001 documentary/architecture deliveries are independently
verified through PR#86/#87 and their published native evidence releases.
T001 reviewed7d8533d merged5ab9363; run38438333580 documentary scope/state/
gate, exact native identities/ancestry/cleanup, asset SHA256 and ZIP CRC pass.
This ordinary T002 branch carries observed late T001[x]/checkpoint facts.
T002 accepted shared-selection/lifecycle/gizmo correction is delivered through
sole PR#88, reviewed8e62e9c/merge6e5cefa, full run38551236589 all11 jobs accepted,
owned cleanup and published re-downloaded evidence-0018-T002 identities/hash/CRC
verified. Observed late completion is reconciled on this ordinary T003 branch;
T003 bounded RHI capability is delivered through sole PR#89, reviewed16d3ca89/
mergeae35a075, full run38562528464 all11 jobs accepted, owned cleanup and
published re-downloaded evidence-0018-T003 identities/digests/CRC verified.
These already observed late facts travel in the ordinary0017:T007 maintenance
PR. T003a's full-handle path is delivered through sole PR#91, reviewed7b916915/
merge5334025a, full run38582024166 all11 checks/gate accepted, owned cleanup and
published re-downloaded evidence-0018-T003a identities/digests/CRC verified;
those facts travel on the ordinary M16 close-out branch. T004 image-click routing
is delivered through sole PR#92, reviewed49fa0746/merge480501ea, full
run38591956291 all11 checks/gate accepted, owned cleanup and published
re-downloaded evidence-0018-T004 identities/digests/CRC verified. **M16 close-out
(2026-10-14):** under the human-approved one-time ADR-0015 amendment, T005 fresh
dock layout, T006 live acceptance (incl. the KI-0015 minimize correction) and T007
convergence/0019 bundle preparation shared one PR (#93) with one release
(evidence-0018-T007). **Delivered and verified (2026-10-15):** sole PR#93 reviewed
bd781ac3 MERGED at 8696fff3, full run38598090298 all11 checks/gate accepted at
tested merge aa369718, owned cleanup, and the published prerelease/nonlatest
evidence-0018-T007 receipt/assets re-downloaded with SHA256/GitHub digests,
outer+12 nested ZIP CRC and native identities verified. With T007's recorded final
convergence/DoD, M16 is COMPLETE; its late facts are folded here on the ordinary
0019:T000 branch. M17/0019 is COMPLETE: T000 (ADR-0018 approval) is delivered (PR#94,
reviewed 93d16e33, merge 7e4a58e8, run38703080447, evidence-0019-T000 verified 2026-10-15); T001
(persistent names) is delivered (PR#95, reviewed 5ef34df7, merge c7ebc3d0, run38707293834, verified 2026-10-15
with gh/git); T002 (frame selection) is delivered (PR#98, reviewed d9f8393a, merge 3b2ec817, run38716894838, verified 2026-10-15 with gh/git); T003 (duplicate entity) is delivered (PR#99, reviewed 4e22883a, merge ff9a5d90, run38720618437, verified 2026-10-15 with gh/git); T004 (undo/redo history core) is delivered (PR#100, reviewed b93e5b37, merge 09ef2187, run38728131298, verified 2026-10-15 with gh/git); T005 (undo/redo integration) is delivered (PR#101, reviewed b1e04361, merge 9ead54ad, run38733768096, verified 2026-10-15 with gh/git); T006 (live acceptance) and T007 (convergence and the prepared M18 bundle) are delivered through sole PR#102 under the one-time ADR-0015 M17 close-out exception (reviewed 00d0577d, merge 5f29fe1b, documentary run38741481615 scope/state/quality-gate success with engine/analysis/format explicitly skipped, owned branch absent; verified 2026-10-15 with gh/git). With T007's recorded convergence/DoD M17 is COMPLETE; those late facts are folded on the ordinary 0020:T000 branch.
M18/0020 is COMPLETE: T000 (ADR-0019 approval) through T005 (convergence, DoD and the prepared M19 bundle) are delivered and verified with gh/git (T005: PR#111, reviewed 71f9d6ec, merge af7aabd2, documentary run38911159072 change-scope/project-state/quality-gate success with engine/analysis/format explicitly skipped, owned branch absent; verified 2026-10-16). With T005's recorded final convergence/DoD M18 is COMPLETE; those late facts are folded on the ordinary 0021:T000 branch.

## Historical milestone records

M0-M15 as-delivered records are archived verbatim in [docs/history/milestones-m0-m15.md](docs/history/milestones-m0-m15.md); the execution index above owns current state.

## MAINT-0016 - Development protocol maintenance

**Status:** IN_PROGRESS. Human-authorized audit remediation (2026-10-06).
See `.specify/specs/0016-development-protocol/spec.md`, `plan.md` and
`tasks.md`; this is not engine milestone M16.
**Scope:** Reconcile evidence/authority, add deterministic one-task resume,
compact state/read-only checks, and executable quality/adapter safety.
**Exit:** Recorded applicable validation/review, scoped Conventional
Commits and PR/required CI; restore the first incomplete engine checkpoint.
Missing M14 UI evidence and M15 approvals remain explicit engine blockers,
not failure to preserve their state correctly.

Subsequent engine-boundary resolution (2026-10-12): M14 T011/T012 record
human acceptance and delivered closure, and 0015:T001 records actual
physics architecture approval. The maintenance narrative above retains its
historical delivery scope; those earlier engine blockers are not current.

## MAINT-0017 - Task-final CI and clean delivery

**Status:** COMPLETE (2026-10-12), human-authorized tooling maintenance.
Not engine milestone M17 or physics implementation.
**Scope:** two isolated local runner services, draft/final and change-adaptive
CI with a required fail-closed aggregate, governed native merge/head cleanup,
and same-task docs-only evidence receipt publication. See feature 0017 and
ADR-0014 for actual selected options, bounded units and acceptance.
**Exit observed:** native 56-classifier/49-state and 13 gate scenarios;
real cancelled dependencies rejected; full run38252478379 passes all 11
checks, documentary run38254757185 executes scope/state/gate without builds.
Actual STATION/id22 and STATION-2/id23 build overlap and both eight-worker
caps observed. Actual UAC elevation installed the second isolated NETWORK
SERVICE service without changing STATION. Strict Actions-app quality-gate,
no bypass and native exact-head PR #64/#65 merges with remote/local owned
cleanup observed. Raw archives and convergence are owned by 0017 tasks.
Completion bookkeeping requires its own fresh lightweight CI, not copied
source checks. No engine/GPU demo; inspect `gh run view 38252478379` from
the repository root and the runner API/service inventory in setup docs.

## MAINT-0028 - Environment import command

**Status:** COMPLETE (2026-12-03; PR#149 delivered), human-scheduled small maintenance (0024:T007 asked and the human chose "a standalone small maintenance task right after M22, before M23 T000"). Not an engine milestone.
**Scope:** File > Import Environment... so a user can register their own Radiance `.hdr` from the editor through the existing `import_project_environment`, closing KI-0020 (found live by 0024:T006). One task, no architecture change. See feature 0028; M23 depends on it.
