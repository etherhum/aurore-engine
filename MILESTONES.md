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
| M22 | 12e-skylight | 0024-hdr-skylight | VALIDATION_PENDING | M21 |
| M23 | 8c-spotlights | 0025-spotlights | DRAFT | M22, MAINT-0028 |
| MAINT-0016 | maintenance | 0016-development-protocol | COMPLETE | none |
| MAINT-0017 | maintenance | 0017-ci-task-delivery | COMPLETE | MAINT-0016 |
| MAINT-0028 | maintenance | 0028-environment-import | DRAFT | M22 |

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
| M22 / 0024-hdr-skylight (VALIDATION_PENDING; M22 closes when PR#148 is verified MERGED; T000-T006 delivered, PR#139-PR#147; T007 validated on PR#148; bundle prepared by 0023:T006; T000 recorded the human's architecture approval, ADR-0023, and is delivered (PR#139); T001 (the sampled-image RHI path) is delivered (PR#140), T001a (the compute side of the RHI) is delivered (PR#141), T002 (the environment asset kind) is delivered via PR#142, T003 (the GPU environment build) is delivered via PR#143, T003a (the shader integration and renderer inputs) is delivered via PR#144, T004 (the environment authoring and persistence) is delivered via PR#145, T005 (the visible-environment pass and the browser/preview finish) is delivered via PR#146, T006 (the real-editor acceptance) is delivered via PR#147, T007 (the convergence, the DoD record and the M23 handoff) is validated on PR#148, T000 re-split T001/T001a and T003/T003a) | 12e-skylight | After M21: preserved floating-point HDR environments, diffuse/specular IBL with roughness filtering/BRDF support, authoring controls; visible sky optional. Texture/cubemap/prefilter/memory/renderer gates. | Environment actually illuminates diffuse objects and rough/metal reflections; correct HDR/exposure handling under approved design; authored environment survives reload. A sky image alone cannot pass. |
| M23 / 0025-spotlights (DRAFT, bundle prepared by 0024:T007; T000-T005 pending, nothing approved; follows MAINT-0028) | 8c-spotlights | After M22: spotlight position/direction/range/inner-outer cones, falloff, culling, authoring/persistence. GPU ABI/shader/culling gates. Unshadowed first. | Editor spot illumination/culling matches authored cones and reloads correctly; optional spot shadows are not silently bundled or reported implemented. |
| M24 / 0026-collision-authoring (reserved) | 13a-authoring | After M23/M15: explicit collision authoring before controller. Existing root/meter/box-sphere/runtime-ID boundaries stay until approved extension; broader shapes/persistence/ownership gates. | Visible models are not assumed collidable; authored collision dimensions/poses and references remain correct across the approved scene workflow. Editor Play/Stop physics preview is a separately gated optional follow-on. |
| M25 / 0027-reference-scene-acceptance (reserved) | 12f-reference | After M24: final persistent reference scene acceptance, developed incrementally throughout prior stages: floor, rocks/props, dielectric/metal and controlled lighting. | Import/place/edit/save/exit/restart/reload preserves meshes, materials, textures, lights and authored colliders; inspect real GPU/full logs. No screenshot-only, serializer-only or code-reading substitute. |

Then resume approved Phase13b playable-character work through its own future
feature bundle/approval tasks; no controller bundle is invented here. The
reference scene does not satisfy the playable-controller vertical slice.
Terrain, full GI, ray tracing, all import formats, cooking/streaming and broad
hot reload remain deferred. Optional spot/point shadows and editor physics
preview do not silently become mandatory controller gates.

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

---

## M0 — Project Foundation

**Status:** DONE (2026-08-18)

**Objective:** Stand up the repository, documentation system, tooling, and
CI so that engine implementation can begin on solid ground.

**Scope:** No engine/gameplay/rendering code. Only: docs, ADRs, CMake/vcpkg
skeleton (empty buildable "hello" target(s) per module directory), CI
skeleton, environment diagnostic script, quality tooling config
(clang-format, clang-tidy), first real spec for M1.

**Dependencies:** None (this is the root).

**Features:** See `FEATURES.md` IDs `F0001`-`F0010`.

**Architecture:** See ADR-0001, ADR-0002, ADR-0005. No renderer/ECS/etc.
architecture is decided yet beyond what those ADRs cover.

**Tests:** CI must successfully configure + build the empty skeleton with
both MSVC and Clang, Debug and Release.

**Benchmarks:** N/A at this stage.

**Exit criteria:**
- [x] Repository created on GitHub (private), pushed.
- [x] Constitution, AGENTS.md, ROADMAP, MILESTONES, FEATURES, STATUS exist.
- [x] ADR-0001..0005 accepted.
- [x] CMake + CMakePresets + vcpkg.json configure cleanly on Windows
      (verified: configure, build, and ctest all succeed with MSVC).
- [x] `scripts/verify_environment.ps1` passes on the dev machine (all
      PASS after installing/wiring Vulkan SDK, Clang, RenderDoc).
- [x] CI workflow runs on GitHub Actions (build matrix: MSVC/Clang x
      Debug/Release) and is green. — verified green 2026-08-18 (run 32147713431).
- [x] clang-format + clang-tidy configured (present in repo; CI enforces
      formatting, local runs pending toolchain PATH refresh).
- [x] First spec for M1 (Platform Layer) exists under `.specify/specs/`.

**Known risks:** GitHub Actions Windows runners may lack the Vulkan SDK by
default — must be installed/cached in the workflow; verified during CI
setup, tracked in `docs/known-issues.md` if problematic.

---

## M1 — Platform Layer

**Status:** DONE (2026-08-18)

**Objective:** Establish window/input/logging/allocators/job-system
foundations required before any Vulkan/rendering work can begin.

**Scope:** `engine/core` (logging, frame allocator, tracked allocator, job
system v0), `engine/platform` (Window/Win32Window, InputSystem,
Application loop), a sample app, unit tests, and a job-system benchmark.
No rendering/Vulkan code (Phase 2).

**Dependencies:** M0 DONE.

**Features:** F0101-F0106 (see `FEATURES.md`), all implemented.

**Architecture:** See `.specify/specs/0001-platform-layer/spec.md` and
`plan.md`. Key decisions (both required human approval per AGENTS.md):
job system v0 is a simple thread pool (no dependency graph/work-stealing,
deferred to a future ADR once real workloads exist); logging uses spdlog
rather than an in-house logger.

**Tests:** 12 Catch2 tests covering FrameAllocator, TrackedAllocator,
JobSystem, and InputSystem — all passing on MSVC and Clang, Debug and
Release (see `tests/`).

**Benchmarks:** `benchmarks/aurore_bench_job_system` — array-sum, 8 chunks
across N hardware threads vs single-threaded. Baseline recorded in
`docs/performance/job-system-baseline.json` (measured speedup: ~3.4x on
the dev machine at time of writing).

**Exit criteria:**
- [x] Window opens, stays responsive, and closes cleanly (verified via
      `samples/platform_demo`).
- [x] Input state (keys + mouse) observable each frame via polling.
- [x] Log messages appear in console with level/category/timestamp
      (spdlog default pattern).
- [x] A trivial per-frame job executes correctly and measurably faster
      than single-threaded (benchmark baseline recorded).
- [x] Frame allocator resets every frame; tracked allocator correctly
      reports live allocations/leaks in Debug builds (unit-tested).
- [x] All 12 unit tests passing with MSVC and Clang, Debug and Release.
- [x] Convergence check performed against spec/plan/tasks.

**Known risks:** None currently blocking. `TrackedAllocator` diagnostics
are Debug-only by design (no-op bookkeeping in Release) — documented in
its header, not a defect.

---

## M2 — Vulkan RHI

**Status:** DONE (2026-08-25)

**Objective:** Implement the first Vulkan backend behind an RHI
abstraction, culminating in the project's first vertical slice:
Window -> Vulkan -> Triangle.

**Scope:** `engine/rhi` (Vulkan-free public interface), `engine/rhi/vulkan`
(instance, device, swapchain, per-frame sync, Synchronization2 barriers,
VMA-backed resources, graphics pipeline via dynamic rendering),
`samples/triangle_demo`, unit tests for GPU-independent RHI logic.

**Dependencies:** M1 DONE.

**Features:** F0201-F0208 (see `FEATURES.md`), all implemented.

**Architecture:** See `.specify/specs/0002-vulkan-rhi/spec.md` and
`plan.md`. Key decisions (both required human approval per AGENTS.md,
confirmed 2026-08-25): adopt VMA for GPU memory allocation (Q1);
swapchain recreation/resize is in scope for M2 (Q2). ADR-0006 (Render
Graph owns synchronization) governs the RHI's synchronization design —
the RHI exposes only thin, raw Synchronization2 primitives.

**Tests:** `test_rhi_types.cpp` — 42 assertions covering handle/type
correctness and barrier-description translation logic, all passing on
MSVC and Clang, Debug and Release. GPU-dependent behavior (instance,
device, swapchain, rendering) is not covered by CI (no real GPU on
GitHub Actions Windows runners — see `docs/known-issues.md` KI-0001) and
was instead verified manually.

**Manual verification (2026-08-25):** `samples/triangle_demo` run on
real hardware (AMD RX 7900 XTX): window opens, triangle renders via
dynamic rendering, resize handled via swapchain recreation, zero Vulkan
validation warnings, clean shutdown with no leaked objects reported.
RenderDoc successfully captured a frame:
`docs/performance/renderdoc/triangle_demo_frame1257.rdc`.

**Exit criteria:**
- [x] `samples/triangle_demo` opens a window and renders a triangle via
      Vulkan, using the M1 `Application` loop.
- [x] Resizing the window does not crash and continues rendering
      correctly (swapchain recreation verified).
- [x] Closing the window shuts down cleanly with zero Vulkan validation
      errors/warnings and zero leaked objects reported.
- [x] RenderDoc successfully captures a frame of this sample.
- [x] Unit tests cover what is reasonably testable without a GPU in CI;
      GPU-dependent code validated manually (documented limitation).

**Known risks:** None currently blocking. GPU-dependent code is not
covered by CI (no real GPU on GitHub Actions Windows runners); relies
on manual verification per rendering feature going forward (documented
in `docs/known-issues.md` KI-0001).

---

## M3 — Rendering Foundation

**Status:** DONE (2026-08-25)

**Objective:** Build a render graph v0 on top of the M2 RHI, adopt a
bindless (Descriptor Indexing) descriptor model, add minimal texture
loading, and render the project's first textured mesh (a cube) with a
basic camera — reaching the midpoint of vertical slice 2.

**Scope:** `engine/render_graph` (new), `engine/rhi` (extended:
descriptor indexing, texture upload, device-feature verification),
`engine/core` (minimal Camera + hand-rolled math type), `samples/
textured_mesh_demo`.

**Dependencies:** M2 DONE.

**Features:** F0301-F0307 (see `FEATURES.md`), all implemented.

**Architecture:** See `.specify/specs/0003-rendering-foundation/spec.md`
and `plan.md`. Key decisions (human approval, 2026-08-25): adopt
stb_image for texture loading (Q1); classic Descriptor Indexing, Vulkan
1.2 core, not the newer `VK_EXT_descriptor_heap` (Q2, NVIDIA-only
today); first textured mesh is a cube (Q3). Implements the RHI/Render
Graph synchronization split decided in ADR-0006: the render graph
performs topological sort and derives the full barrier schedule at
compile time; the RHI stays a thin primitive layer. One deliberate,
documented scope simplification: the swapchain's own present-barrier
hand-off is still placed by the RHI's `VulkanDevice::render_frame`
(unchanged from M2), not yet by the graph itself — see plan.md "as
built" for the rationale and the trigger for revisiting it.

**Tests:** `test_render_graph.cpp` (new) — 4 GPU-independent tests
covering topological sort/reordering, no-redundant-barrier, the actual
M3 two-pass scenario, and declaration-order tie-breaking.
`test_rhi_types.cpp` extended with bindless-slot-allocator and new
barrier-state tests. All passing (116 assertions / 22 test cases
total) on MSVC, Debug. GPU-dependent behavior (descriptor set,
texture upload, render graph execution against a real swapchain) is
not covered by CI (KI-0001) and was verified manually.

**Manual verification (2026-08-25):** `samples/textured_mesh_demo` run
on real hardware (AMD RX 7900 XTX): cube renders with the UV-checker
debug texture correctly mapped per face, correct perspective and depth
occlusion between faces, zero Vulkan validation warnings, clean
shutdown. RenderDoc frame capture succeeded:
`docs/performance/renderdoc/textured_mesh_demo_frame2322.rdc`.
`samples/triangle_demo` (M2) re-verified with no regression.

**Exit criteria:**
- [x] `samples/textured_mesh_demo` opens a window and renders a single
      textured, hardcoded cube via the render graph, using the M1
      `Application` loop.
- [x] The render graph correctly sequences at least two passes
      (color+depth, then present) with barriers fully derived by the
      graph's compile step for the color+depth pass — no manual
      barrier placement in sample/gameplay-level code (the swapchain's
      own present hand-off remains RHI-owned, per the documented
      scope simplification above).
- [x] Closing the window shuts down cleanly with zero Vulkan validation
      errors/warnings and zero leaked objects reported.
- [x] RenderDoc successfully captures a frame; the bindless descriptor
      set and loaded texture are correctly bound (confirmed visually
      via the rendered cube's correct UV-checker texturing).
- [x] Device feature verification (R5) checks required Vulkan 1.2/1.3
      features via `vkGetPhysicalDeviceFeatures2` before device
      creation, with clear fatal logging on any missing feature.
- [x] Unit tests cover what is reasonably testable without a GPU in CI;
      GPU-dependent code validated manually (documented limitation).

**Known risks:** TD-0002 (bindless descriptor slot reuse vs in-flight
command buffers) — inert today (M3 never frees a texture at runtime),
will need addressing before Phase 6 (materials) starts creating/
destroying textures dynamically. GPU-dependent code remains uncovered
by CI (KI-0001), unchanged risk profile from M2.

---

## M4 — Resource Lifetime Correctness

**Status:** DONE (2026-08-26)

**Summary:** Fixed TD-0002 with a generic, Vulkan-free
`DeferredDeletionQueue` (`engine/rhi/vulkan/src/vulkan_deletion_queue.hpp`)
gating `destroy_texture`/`destroy_buffer`/`destroy_image`/`destroy_pipeline`
behind fence-gated, per-frame-slot deferred deletion — flushed once per
frame at the existing in-flight-fence safe point, and unconditionally at
`Device::wait_idle()`. Verified with 5 new GPU-independent unit tests
(131/27 total at the time) and manual GPU-load testing (repeated texture
destroy/recreate while rendering — bindless slots correctly alternate,
zero validation warnings). See `.specify/specs/0004-resource-lifetime-
correctness/` for full detail; git history for the as-built record.

---

## M5 — Shader System

**Status:** DONE (2026-08-27)

**Summary:** Built a real shader system (Phase 5): build-time
Slang-to-SPIR-V compilation (`cmake/AuroreShaders.cmake`, per
ADR-0007), reflection-driven binding *validation* (not dynamic
layout generation — the Vulkan descriptor/pipeline layout stays
hand-maintained C++, reflection only checks it matches at load time),
`#define`-based permutations, build-tree caching with dependency-aware
invalidation, and Debug-only hot reload. Ported the existing M2/M3
GLSL shaders to Slang, retiring the checked-in `.spv` model. Two real
Slang-specific bugs found and fixed during manual validation: matrix
`mul()` operand order (T012) and a hot-reload thread-affinity/TDR risk
(T016). 231 assertions / 56 test cases at close. See
`.specify/specs/0005-shader-system/` for full detail; git history for
the as-built record.

---

## M6 — Materials

**Status:** DONE (2026-08-27)

**Summary:** New `engine/materials/` module (`MaterialInstance`,
`MaterialParams`, `MaterialSlotAllocator`) backed by a single
fixed-capacity `VK_DESCRIPTOR_TYPE_STORAGE_BUFFER` (`kMaxMaterials =
256`) indexed by a `material_index` push constant field, not a
descriptor-per-material model. Runtime create/destroy reuses M4's
`DeferredDeletionQueue` unmodified (verified via a 25+-second
real-hardware run cycling create/destroy every second, zero Vulkan
validation warnings). Any new Vulkan descriptor binding stays
hand-maintained, validated against shader reflection (generalized
`validate_descriptor_binding()`, mirrors M5 T015). Two real Vulkan
validation issues found and fixed while adding the second descriptor
binding (`VARIABLE_DESCRIPTOR_COUNT` must be on the highest-numbered
binding; missing `descriptorBindingStorageBufferUpdateAfterBind`
feature). Two honestly-documented deviations from plan.md
(`MaterialSlotAllocator` implemented/tested but not on the production
path — slot ownership had to move behind `Device`; the two-material
sample proof uses one mesh split across two draw calls rather than two
separate mesh objects). 264 assertions / 63 test cases at close. See
`.specify/specs/0006-materials/` for full detail.

---

## M7 — PBR

**Status:** DONE (2026-08-27)

**Objective:** Implement a physically-based Cook-Torrance BRDF,
finally consuming M6's `MaterialParams::roughness`/`::metallic`
fields, with the smallest possible amount of light data (one hardcoded
directional light + constant ambient) needed to demonstrate it — not a
general lighting system (Phase 8's job).

**Scope:** BRDF implemented directly in `textured_mesh.frag.slang`
(GGX/Smith/Schlick + Lambertian diffuse). New `LightParams` struct
(`engine/materials/`) + a third RHI descriptor binding (single
`VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER`, `Device::update_light`). Vertex
format extended with a per-vertex normal; push constant extended with
`camera_position`. Approximated ACES tone mapping. New
`samples/pbr_demo` (6-sphere roughness x metallic grid). No multi-light
system, no clustered/tiled lighting, no shadow mapping, no IBL, no
normal mapping/AO/emissive — all explicitly Phase 8/17+ or out of
scope entirely (see spec.md's non-goals).

**Dependencies:** M6 DONE (`MaterialParams::roughness`/`::metallic`,
`MaterialInstance`), M5 DONE (shader reflection/permutations), M4 DONE
(`DeferredDeletionQueue` precedent), M3 DONE (bindless descriptor
model).

**Features:** F0701-F0705 (see `FEATURES.md`), all implemented.

**Architecture:** See `.specify/specs/0007-pbr/{spec,plan,research}.md`.
Key architectural points as built:
- Investigation (T001) found the vertex format had no per-vertex
  normal and no camera world-space position existed anywhere on the
  shader side — both added (vertex format gained `normal[3]`; push
  constant gained `camera_position[3]` at offset 80, total 96 bytes,
  still well within Vulkan's 128-byte guarantee). Also confirmed
  (without needing a fix) that the swapchain is already
  `VK_FORMAT_B8G8R8A8_SRGB` and `debug_uv.png`'s texture image is
  already `VK_FORMAT_R8G8B8A8_SRGB` — both already correct from M3.
- BRDF: Cook-Torrance microfacet model — GGX (Trowbridge-Reitz)
  distribution, Smith height-correlated visibility (Filament's
  combined V term), Schlick Fresnel, standard metallic/roughness
  workflow (`F0 = lerp(0.04, albedo, metallic)`, perceptual-roughness
  squaring), energy-conserving diffuse (scaled by both `(1-metallic)`
  and `(1-F)`, a refinement beyond spec.md R1's literal wording that
  remains fully compliant with it).
- Light data: exactly one hardcoded directional light + constant
  ambient (`LightParams`, 48 bytes, std140 layout) via a new,
  single-instance `VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER` (not the push
  constant, which lacked headroom once std140 alignment is accounted
  for; not a storage buffer, since there is exactly one light for the
  whole scene) — a third set-0 descriptor binding, mirroring M6's
  material buffer pattern. Required a new Vulkan 1.2 feature
  (`descriptorBindingUniformBufferUpdateAfterBind`), added alongside
  M6's storage-buffer equivalent.
- Tone mapping: Narkowicz's approximated ACES curve, applied after all
  lighting math; confirmed the swapchain already performs linear-to-
  sRGB encoding on write, so no additional gamma-encode is applied.
- Reflection validation (mirrors M5 T015/M6 T008): a third
  `validate_descriptor_binding()` call site for the light buffer;
  positive and deliberately-mismatched negative cases both verified
  manually.
- Sample (`samples/pbr_demo`, new — not a further extension of
  `textured_mesh_demo`, which already carries M4/M5/M6's demo loops):
  a small, self-contained UV sphere generator (~30 lines) bakes each
  sphere's world position directly into its vertex data (no per-object
  model matrix exists), so all 6 spheres (3 roughness x 2 metallic
  values) share one combined vertex/index buffer, drawn via 6
  `draw_indexed()` calls using M6 T009's `first_index` parameter — no
  RHI change needed to place multiple objects.

**Tests:** 281 assertions / 65 test cases (up from M6's 264/63):
`LightParams` layout (`offsetof` assertions, mirrors `MaterialParams`'
coverage style) and a fixed regression in M5's
`test_shader_ports.cpp` (hardcoded `push_constant_size == 80`, updated
to 96 after T002's push-constant extension). The BRDF itself has no
CPU-side unit tests (per R9 — no CPU reference implementation exists
to test against; validated empirically via `slangc -target glsl`
layout inspection and visual inspection instead, consistent with
`docs/known-issues.md` KI-0001). Verified green on clang-debug
throughout.

**Manual verification (2026-08-27):** `samples/pbr_demo` run on real
hardware (AMD RX 7900 XTX): zero Vulkan validation warnings over an 8+
second run. Screenshot confirms physically correct BRDF behavior — the
metallic row renders near-black except for a colored specular
highlight that widens with increasing roughness (correct: metals have
zero diffuse contribution), while the dielectric row shows the
textured diffuse color plus a highlight that sharpens at low roughness
and softens at high roughness. `textured_mesh_demo`/`triangle_demo`
re-verified rendering correctly (unaffected, since neither wires up
real light data — `textured_mesh_demo` renders solid black post-M7,
an accepted, documented intermediate state mirroring M6 T007's
precedent, not a regression in scope for either sample). Saved at
`docs/performance/renderdoc/pbr_demo_roughness_metallic_grid_screenshot.png`.

**Exit criteria:** See `.specify/specs/0007-pbr/spec.md` "Acceptance
criteria" — all met; no deviations from plan.md beyond the diffuse
energy-conservation refinement noted above (a strict improvement on
R1's literal wording, not a scope change).

**Known risks:** None new. `textured_mesh_demo` (unlike `pbr_demo`)
never calls `update_light()`, so it renders solid black post-M7 — not
a regression (that sample's job was never to demonstrate PBR; it still
proves M6's material create/destroy/reflection-validation behavior
correctly), but worth fixing cosmetically (a one-line `update_light()`
call with sane defaults) if that sample is revisited for another
purpose later.

---

## M8 — Lighting (Phase 8: multi-light storage + culling)

**Status:** DONE (2026-08-27)

**Objective:** Replace M7's single hardcoded `LightParams` with a real
multi-light system: a GPU-resident light buffer (directional + point
lights), clustered forward-shading culling, and a new compute pass
building per-cluster light index lists consumed by M7's existing
Cook-Torrance BRDF shader. Explicit Phase 8b boundary: no shadow
mapping (deferred to M9).

**Scope:** New `engine/lighting/` module (`LightData`,
`ClusterLightRange`, cluster-grid constants). Engine's first-ever
compute pipeline (RHI `create_compute_pipeline`/`dispatch`, a new
`CommandList::memory_barrier()` global Synchronization2 primitive) and
`light_culling.comp.slang` (16x9x24 screen-tile x logarithmic-depth
cluster grid, sphere-vs-AABB culling, Doom 2016-style slice formula).
`textured_mesh.frag.slang` extended with real per-fragment cluster
lookup, multi-light BRDF accumulation, and a `DEBUG_HEATMAP`
permutation for visual verification. New `samples/lighting_demo` (3x3
PBR sphere grid, 32 animated point lights + 1 directional light, `H`
key toggles the heatmap). `LightParams`/`Device::update_light()` (M7)
removed, not kept alongside.

**Dependencies:** M7 DONE (Cook-Torrance BRDF, `MaterialParams`), M6
DONE (`MaterialInstance`/storage-buffer descriptor pattern), M5 DONE
(shader permutations/reflection), M4 DONE (buffer/image lifetime
patterns), M3 DONE (bindless descriptor model, render graph v0), M2
DONE (Synchronization2 barrier machinery, ADR-0006).

**Features:** F0801-F0806 (see `FEATURES.md`), all implemented.

**Architecture:** See `.specify/specs/0008-lighting/{spec,plan,
research}.md`. Key architectural points as built:
- **Human-approved architecture change (T001, 2026-08-27):** added the
  engine's first compute pipeline capability to the RHI
  (`ComputePipelineDesc`, `Device::create_compute_pipeline()`,
  `CommandList::dispatch()`) - purely additive, no existing
  graphics-pipeline API changed, reuses ADR-0006's Synchronization2
  barrier model with no new synchronization primitives.
- **Render graph deviation (documented, T006):** the render graph only
  tracks image resources (`GraphImageHandle`), not buffers. Rather than
  build full buffer-dependency tracking for this milestone's single
  compute->fragment edge (assessed as speculative for one use case),
  the compute pass is an ordinary `PassDesc` (no new `PassType`) whose
  `execute()` calls `bind_pipeline`/`push_constants`/`dispatch()`
  directly, plus a new global (not resource-scoped)
  `CommandList::memory_barrier(before, after)` primitive for the
  compute-write -> fragment-read hazard. Pass-declaration-order
  tie-breaking (Kahn's algorithm, verified empirically) is what
  schedules the compute pass before the color pass, not a
  graph-derived dependency edge.
- **GPU buffer layout (set 0):** binding 2 (`LightData`, `kMaxLights =
  64` entries, replaces M7's single-instance `LightParams` UBO with a
  CPU-writable storage buffer), binding 3 (`ClusterLightRange`,
  `kClusterCount = 3456` entries), binding 4 (light index list,
  `kLightIndexListCapacity = 110592`). The latter two are host-visible
  and zero-initialized at creation (not device-local-only) so samples
  that never dispatch the culling pass (`pbr_demo`,
  `textured_mesh_demo`) safely read "0 point lights" instead of
  undefined GPU memory.
- **Fragment-shader cluster lookup (T010):** computed from the
  fragment's screen-space tile plus a view-space depth reconstructed as
  `dot(worldPosition - camera_position, camera_forward)` - avoiding the
  need for a full view matrix in the fragment shader, at the cost of a
  new `camera_forward` push-constant field. Push constant reached its
  128-byte guaranteed-minimum ceiling in this milestone (no further
  headroom - a future field needs a small uniform/storage buffer
  instead). The directional light (`lights[0]`) is always applied,
  never culled; point lights are windowed-inverse-square attenuated
  (Filament/UE4 standard form) and accumulated through the existing
  Cook-Torrance BRDF (factored into a reusable `evaluate_brdf()`
  function so it's evaluated once for the sun and once per culled point
  light).
- **Debug heatmap (T012):** a `DEBUG_HEATMAP` shader permutation
  (cartesian-producted with M5's `USE_ALPHA_TEST` key, changing all
  three affected samples' compiled-variant filenames), outputting a
  blue->cyan->green->yellow->red heatmap of
  `clusterRanges[cluster_index].count` instead of the lit result.
  `lighting_demo` compiles both variants as two pipelines and swaps
  which is bound via a new `H` key (a new, small, additive
  `engine/platform` `Key::H` enum value + win32 mapping) - chosen over
  CPU-side buffer readback (no RHI readback capability exists, would be
  disproportionate infrastructure for a debug visualization) and over a
  push-constant flag (no bytes left).
- Two real bugs found and fixed during implementation: (1)
  `VulkanCommandList::push_constants()` had hardcoded graphics-stage
  flags, never exercised with a compute pipeline before - fixed to
  branch on `is_compute_pipeline()`; (2) cluster range/light index list
  buffers were initially device-local-only, which would have left
  undefined content for samples that never dispatch culling - fixed to
  host-visible + zero-initialized (see above).

**Tests:** 291 assertions / 67 test cases (net change from M7's 281/65:
+`LightData`/`ClusterLightRange` layout and cluster-config-consistency
coverage in `test_light_data.cpp`; -`test_light_params.cpp`'s removed
coverage, per R5's "replace, not extend"; RHI compute-pipeline/
memory-barrier coverage added to `test_rhi_types.cpp`). No CPU-side
test of the cluster-index/logarithmic-Z-slice math exists (R9's
condition for that test - "if implemented as a shared pure function" -
does not hold; the formula is duplicated-but-cross-checked in both
shaders, matching this codebase's existing `MaterialParams`/`LightData`
struct-duplication precedent, not a shared C++ function). Verified
green on clang-debug throughout.

**Manual verification (2026-08-27):** all four affected samples
(`triangle_demo`, `textured_mesh_demo`, `pbr_demo`, `lighting_demo`)
launched individually on real hardware (AMD RX 7900 XTX) with zero
Vulkan validation warnings/errors. Two `lighting_demo` screenshots
taken ~2 seconds apart show different spheres lit by different-colored
point lights from different directions, and the same sphere's dominant
light color changing between captures as the animated point lights
orbit - direct visual proof that per-cluster culling is live and
non-uniform, not a static fallback (saved at
`docs/performance/renderdoc/lighting_demo_clustered_culling_screenshot.png`).
The `H`-key heatmap toggle shows real per-cluster count variation,
including a visible tile-boundary seam bisecting the center sphere
(saved at
`docs/performance/renderdoc/lighting_demo_cluster_heatmap_screenshot.png`).
No RenderDoc capture was needed - direct window-content screenshots via
`PrintWindow` (unaffected by window focus/Z-order) were conclusive.

**Exit criteria:** See `.specify/specs/0008-lighting/spec.md`
"Acceptance criteria" - all met. No deviations from plan.md beyond the
two documented, justified deviations above (render-graph buffer
tracking scope, host-visible buffer correctness fix) and the small
additive `Key::H` platform change (not anticipated in plan.md, needed
for T012's runtime toggle, uncontroversial - mirrors `Camera::view()`'s
similarly small, unplanned-but-necessary addition in T010).

**Known risks:** None new. Push constant is now at its 128-byte
guaranteed-minimum ceiling across all three affected samples - any
future per-draw data addition needs a uniform/storage buffer, not a
push-constant field (tracked informally here, not yet in
`docs/technical-debt.md` since it isn't a defect, just a known
constraint for the next feature that hits it).

**Post-hoc bug fix (2026-09-09, found during M9/spec 0009-shadows T014
manual verification):** `light_culling.comp.slang` built each
cluster's view-space AABB with the screen-space tile Y axis unflipped
relative to view-space Y (view space: +Y = up, matching
`camera.hpp`'s `perspective()` Y-flip convention on the projection
matrix; screen/NDC space: +Y = down). This meant a fragment could read
a *different* cluster's light list than the one actually
geometrically overlapping it, producing a hard-edged "light cut off by
a square" artifact at cluster (tile) boundaries - visible in
hindsight in this milestone's own `docs/performance/renderdoc/
lighting_demo_cluster_heatmap_screenshot.png` (the "visible tile-
boundary seam bisecting the center sphere" noted above was this same
bug, not benign per-cluster variation as originally assumed). Not
caught by M8's own manual verification (the sphere grid's small
individual objects made the artifact easy to miss/misattribute);
became obvious once M9 T011 added a large continuous ground plane.
Fixed by negating the view-space Y component when constructing each
cluster's AABB corners (`light_culling.comp.slang`). See
`.specify/specs/0009-shadows/tasks.md` T014's completion note for the
full diagnostic trail (debug-texture tiling red herring, then this
real fix).

---

## M9 — Shadows (Phase 8b: cascaded shadow mapping)

**Status:** DONE (2026-09-10)

**Objective:** Add real-time cascaded shadow mapping (CSM) for the
engine's directional light — 4 cascades, 3x3 PCF, slope-scaled bias +
normal offset — the engine's first real light-occlusion/contact-
grounding cue. Requires the engine's first depth-only offscreen render
target capability in the RHI and render graph (human-approval-gated,
mirrors M8's compute-pipeline precedent). Explicit non-goal: point/
spot-light shadows, deferred to a future fast-follow milestone
(confirmed by the human at T001, alongside the RHI architecture
change).

**Scope:** New `engine/shadows/` module (`ShadowCascadeData`,
`compute_cascade_splits()`, `compute_cascade_view_projection()` — pure,
unit-tested CPU math). RHI gains `ImageDesc::array_layers`,
`GraphicsPipelineDesc::depth_only`, `CommandList::
begin_shadow_rendering()` (human-approved new public API), plus a
dedicated hardware-PCF comparison sampler and descriptor binding
(`kShadowMapArrayDescriptorBinding`). Render graph gains `Usage::
DepthAttachmentLayer`/`SampledArray` (image-array layer-write/whole-
array-read access). `VulkanDevice` now owns a real shadow map depth
image array + `ShadowCascadeData` storage buffer, created and bound
automatically at device-init time for every sample. New minimal
vertex-only depth-only shader (`shadow_depth.vert.slang`); 4 sequential
shadow-cascade render-graph passes wired into `samples/lighting_demo`,
executing before M8's compute pass and the color pass.
`textured_mesh.frag.slang` extended with per-fragment cascade
selection, normal offset + slope-scaled bias, 3x3 hardware PCF
(`Sampler2DArrayShadow.SampleCmp`), gated behind a new `ENABLE_SHADOWS`
shader permutation (`Key::G` runtime toggle in `lighting_demo`;
`textured_mesh_demo`/`pbr_demo` explicitly compile it out). New ground
plane in `lighting_demo` (the shadow-receiving surface).

**Dependencies:** M8 DONE (`LightData`/clustered culling, directional
light convention), M7 DONE (Cook-Torrance BRDF), M6 DONE (storage-
buffer descriptor pattern), M5 DONE (shader permutations/reflection),
M4 DONE (buffer/image lifetime patterns), M3 DONE (bindless descriptor
model, render graph v0), M2 DONE (Synchronization2/ADR-0006).

**Features:** F0901-F0909 (see `FEATURES.md`), all implemented.

**Architecture:** See `.specify/specs/0009-shadows/{spec,plan,
research}.md`. Key architectural points as built:
- **Human-approved architecture change (T001, 2026-08-28):** added the
  engine's first depth-only offscreen render target capability to the
  RHI (`ImageDesc::array_layers`, `GraphicsPipelineDesc::depth_only`,
  `CommandList::begin_shadow_rendering()`) - purely additive (default
  `array_layers = 1`/`depth_only = false` preserve every existing call
  site exactly), larger surface than M8's compute-pipeline addition but
  following the same precedent. Point/spot-light shadow deferral to a
  future fast-follow milestone confirmed at the same checkpoint (not
  yet scheduled/numbered).
- **Render graph extension needed no new scheduling logic (T008):**
  `Usage::DepthAttachmentLayer`/`SampledArray` and `ResourceAccess::
  layer` were added, but `compile()`'s existing whole-resource state-
  tracking (not per-layer) turns out to already derive the correct
  barrier schedule for N sequential cascade-layer writes followed by
  one array read - confirmed by dedicated unit tests, not just assumed.
- **Shadow cascade data flows through a real per-frame computation
  (T010):** `samples/lighting_demo` calls `compute_cascade_splits()`/
  `compute_cascade_view_projection()` every frame (camera + directional
  light direction), uploads via `Device::update_shadow_cascades()` -
  not hardcoded/static data.
- **Descriptor layout (set 0):** binding 5 (`ShadowCascadeData`,
  `kCascadeCount = 4` entries), binding 6 (shadow map image array,
  combined comparison sampler). Both created unconditionally at
  device-init time (every sample's `VulkanDevice`, not just
  `lighting_demo`'s), initialized to an identity view-projection +
  effectively-infinite `far_split_depth` per cascade slot (not zeroed)
  - a real regression was found and fixed here: a zeroed buffer is a
  singular matrix, producing a NaN light-space transform the instant
  T012 made the shared fragment shader sample it unconditionally, which
  would have corrupted `textured_mesh_demo`/`pbr_demo`'s output (they
  never call `update_shadow_cascades()`).
- **Shadow toggle is a shader permutation, not a push-constant flag
  (T013):** the shared push constant was already at its 128-byte
  ceiling (M8). `ENABLE_SHADOWS` compiles the shadow-sampling code
  *and* its descriptor-binding declarations out of the SPIR-V entirely
  when disabled - a stronger guarantee than a runtime branch. New
  `Key::G` (small, additive `engine/platform` change, mirrors `Key::H`'s
  M8 precedent).
- Two real bugs found and fixed during implementation, both surfaced by
  T014's human-performed visual verification, neither a shadow-mapping
  defect itself: (1) the ground plane's only available texture
  (`debug_uv.png`, a UV-debug checker never meant for a large continuous
  surface) was stretched once across the whole plane instead of tiled,
  looking like a lighting bug - fixed by tiling its UVs; (2) a real,
  pre-existing M8 bug in `light_culling.comp.slang` (cluster AABB
  construction missing the same view-space Y-flip `camera.hpp`'s
  `perspective()` applies to the projection matrix, causing fragments to
  sometimes read the wrong cluster's light list) - present since M8,
  only exposed by this milestone's ground plane; fixed by negating the
  view-space Y component in the AABB construction. See this file's M8
  entry (above) for the retroactive addendum and `.specify/specs/
  0009-shadows/tasks.md`'s T014 completion note for the full diagnostic
  trail. Also fixed, found during the same verification session: a
  pre-existing crash (`vmaCreateImage` `VK_ERROR_INITIALIZATION_FAILED`)
  when a sample's window was minimized/zero-sized, unrelated to shadows,
  present in all three depth-buffer-owning samples.

**Tests:** 439 assertions / 80 test cases (net +148/+13 from M8's
291/67): `engine/shadows`' `ShadowCascadeData` layout,
`compute_cascade_splits()` (boundary-case correctness against pure
uniform/logarithmic splits), `compute_cascade_view_projection()`
(frustum-corner NDC round-trip, texel-snap exact-multiple property,
camera-rotation stabilization), and the render graph's new layer-write/
array-read barrier-derivation coverage. No CPU-side test of the PCF/
bias sampling itself exists (no CPU reference implementation to test
against - mirrors M7/M8's BRDF precedent, `docs/known-issues.md`
KI-0001). Verified green on both `msvc-debug` and `clang-debug`
throughout (a clang-cl-only `-Wmissing-designated-field-initializers`
warning was caught and fixed at T008 - added to this project's proactive
verification habit going forward).

**Manual verification (2026-09-10):** all four samples (`triangle_demo`,
`textured_mesh_demo`, `pbr_demo`, `lighting_demo`) launched individually
on real hardware (AMD Radeon RX 7900 XTX) with zero Vulkan validation
warnings/errors. Two `lighting_demo` screenshots (shadows on/off via
`Key::G`) confirm clean rendering and that the T014 fixes hold (saved
at `docs/performance/renderdoc/lighting_demo_shadows_on_screenshot.png`
/ `lighting_demo_shadows_off_screenshot.png`). No RenderDoc capture was
needed - direct screenshots were conclusive, mirroring M8's own
precedent.

**Exit criteria:** See `.specify/specs/0009-shadows/spec.md`
"Acceptance criteria" - all met. No deviations from plan.md beyond the
documented items above (render-graph barrier-derivation confirmation,
the shadow-cascade-buffer NaN-safety fix, the shadow-toggle
permutation approach, the two real bugs found+fixed, and the small
additive `Key::G` platform change).

**Known risks:** Shadow bias/normal-offset (`kShadowBiasMin = 0.0015`,
`kShadowBiasMax = 0.01`, `kShadowNormalOffset = 0.2`) are flat constants
applied uniformly across all 4 cascades, not scaled by each cascade's
own (substantially larger, for farther cascades) world-space texel
size - acceptable at this milestone's visible scene scale; a future,
much larger scene may need per-cascade-scaled bias (tracked here
informally, not yet in `docs/technical-debt.md` since it isn't a
defect at current scale). Point/spot-light shadows remain unimplemented
(confirmed non-goal, not yet scheduled as a fast-follow milestone
number).

---

## M10 - ECS (Phase 9: entity/component architecture)

**Status:** DONE (2026-09-11)

**Objective:** Give the engine its first entity/component storage and
query system - a foundation that Scene (Phase 10), Editor (Phase 11),
Physics (Phase 13), and Animation (Phase 14) will all be built directly
on top of. Two architecture decisions were required and human-approved
before implementation (2026-09-10, see `.specify/specs/0010-ecs/
tasks.md` T001): (1) **sparse-set-per-component storage** (not
archetype/table) - a fit judgment for this project's near-term profile
(editor-driven component add/remove churn favored over massive-entity-
count dense-iteration throughput), not a general performance claim; (2)
**build a minimal ECS from scratch** rather than vendor EnTT (a new-
major-dependency question per AGENTS.md Section 7). A `Parent`/
hierarchy component was explicitly deferred to Phase 10 (Scene System).

**What was built:**

- New `engine/ecs/` module (mirrors `engine/shadows`'s M9 module-
  layout precedent): `Entity` handle (packed `index`/`generation`,
  `kNullEntity` sentinel), `SparseSet<T>` (paged sparse array + packed
  dense arrays, O(1) `emplace`/`erase` via swap-and-pop, page-boundary-
  safe for far-apart entity indices), `Registry` (entity create/
  destroy/recycling via a LIFO free-list + generation bump on reuse,
  type-erased per-component-type `SparseSet<T>` pools keyed by
  `std::type_index`), `View<Ts...>` (drives iteration from the smallest
  requested pool, tests membership in the rest - no archetype-style
  "groups" optimization in this first cut, per research.md), and the
  first two real components: `Transform` (`glm`-backed position/
  rotation-quaternion/scale) and `MeshRenderer` (mesh/buffer reference +
  a non-owning `aurore::materials::MaterialInstance*`).
- Per R6 (`engine/ecs` has **no dependency on `engine/rhi` or
  `engine/render_graph`**), `MeshRenderer` stores its vertex/index
  buffer references as opaque `std::uint64_t` ids (mirroring
  `rhi::BufferHandle::id`) rather than `rhi::BufferHandle` itself -
  `engine/ecs`'s only dependency beyond `aurore_core` is
  `aurore_materials` (for the existing, unmodified `MaterialInstance`
  type), which itself already depends on `engine/rhi`/
  `engine/render_graph` transitively - an explicitly sanctioned single
  exception (mirrors M6's `MaterialInstance` reference pattern), not a
  violation of R6's intent that `engine/ecs`'s own headers never
  `#include` an RHI/render-graph header or name an RHI type directly.
- `samples/pbr_demo` migrated (R7's demo/proof): one `Registry` entity
  per sphere (`Transform` + `MeshRenderer`) replaces the sample's
  previous hand-rolled parallel `sphere_index_offsets`/
  `sphere_index_counts`/`materials` arrays; an inline per-frame
  `View<Transform, MeshRenderer>` loop in the render pass's `execute`
  lambda issues the identical push-constant upload + `draw_indexed()`
  call as before - a pure data-source swap, no render graph/RHI/draw-
  call-mechanism change (confirmed directly via `git diff --stat --
  engine/rhi engine/render_graph` showing zero changes to either
  module). `triangle_demo`, `textured_mesh_demo`, `lighting_demo` were
  not migrated (spec.md's open-questions recommendation - only one
  sample needed for R7's proof).
- Deferred-destruction discipline (R5) confirmed by construction +
  targeted tests, not a new mechanism: `MeshRenderer::material` is a
  raw, non-owning pointer, so `Registry::remove<T>`/`destroy(Entity)`
  (which only erase `SparseSet<T>` dense-array entries) never
  dereference or free the pointee - a `MaterialInstance`'s actual
  (deferred, `DeferredDeletionQueue`-based) GPU-resource destruction
  remains entirely the responsibility of whichever code owns it by
  value, exactly as before ECS existed.

**Tests:** 556 assertions / 102 test cases (net +117/+22 from M9's
439/80): `Entity` size/layout/equality sanity, `SparseSet<T>` basic
emplace/erase/contains/get correctness, the swap-and-pop "erase doesn't
disturb other entities' dense positions" property, and a large-entity-
index paging edge case; `Registry` entity lifecycle + index recycling
with generation bump, stale-handle detection after recycling, and R3's
"component attach/detach touches only its own pool" property (inspected
directly, not just via `has<T>()`); `View<Ts...>` 2- and 3-component
exact-intersection queries, empty-intersection, and mutation-through-
view; `Transform`/`MeshRenderer` default-value and Registry-storage
sanity; and three targeted deferred-destruction tests (T008) proving
component/entity removal never touches a referenced external resource.
No GPU-dependent unit test was needed for the storage/query mechanism
itself (plan.md's testing strategy) - only `pbr_demo`'s sample migration
needed a real-hardware run.

**Manual verification (2026-09-11):** all four samples (`triangle_demo`,
`textured_mesh_demo`, `pbr_demo`, `lighting_demo`) launched individually
on real hardware (AMD Radeon RX 7900 XTX) with no crashes and no
`[error]`/validation-layer output in their logs. `pbr_demo`'s ECS-backed
run (`docs/performance/renderdoc/pbr_demo_ecs_migration_screenshot.png`)
shows the identical 6-sphere roughness x metallic grid as M7's original
baseline (`docs/performance/renderdoc/
pbr_demo_roughness_metallic_grid_screenshot.png`) - no visual
regression.

**Exit criteria:** See `.specify/specs/0010-ecs/spec.md` "Acceptance
criteria" - all met. No deviations from plan.md's module layout, data
layout, or testing strategy. No scope creep into scene hierarchy,
serialization, or job-system-parallel iteration (all explicit non-goals
per plan.md's "Risks / open watch-items").

**Known risks:** carried over from plan.md, none newly discovered
during implementation - `std::uint32_t` generation-counter wraparound
under extreme, long-lived per-index recycling churn remains a
documented, accepted limitation (not mitigated this milestone); no
archetype-style "groups" query optimization exists yet (research.md's
deliberate first-cut scope, revisitable if `View<Ts...>` iteration cost
ever becomes a measured bottleneck).

---

## M11 - Scene System (Phase 10: serialization, scene graph, save/load)

**Status:** DONE (2026-09-11)

**Objective:** Give the engine a scene: a hierarchy of entities built on
M10's `engine/ecs/`, with correct world-space transform propagation,
plus the ability to save and load a scene to/from a JSON file. Three
architecture decisions were required and human-approved before
implementation (2026-09-11, see `.specify/specs/0011-scene-system/
tasks.md` T001): (1) **JSON via the already-linked `nlohmann-json`
dependency** as the engine's first serialization format (no new
dependency); (2) **`Parent`+`Children` component pair** for the scene
graph (not `Parent`-only) - O(1) child enumeration, needed for Phase 11
Editor's imminent hierarchy-panel requirement; (3) **hand-written
per-component `to_json`/`from_json` + an explicit component-type
registry**, not a reflection/introspection system.

**What was built:**

- New `engine/scene/` module (mirrors `engine/ecs`'s M10 module-layout
  precedent, no dependency on `engine/rhi`/`engine/render_graph`):
  `Parent(Entity)`/`Children(std::vector<Entity>)` components, both
  exclusively maintained by `Scene::set_parent`/`clear_parent` (never
  mutated directly); `WorldTransform` (`core::Mat4`) computed every
  frame by `propagate_world_transforms()` - a depth-first walk from
  every root entity (has `Transform`, lacks `Parent`) composing
  `parent_world * child_local` at each step, no dirty-flag optimization
  in this first cut; hand-written `Transform` `to_json`/`from_json`
  (nlohmann-json's ADL convention) plus an explicit component-type
  registry `Scene::save`/`load` iterate over; `Scene::save(path)`/
  `load(path)` persisting entities as file-local sequential IDs (not
  raw `Entity::index`/`generation`, which are not stable across a
  save/load round-trip) with `"parent_ref"` remapping on load via a
  two-pass algorithm.
- `MeshRenderer` is deliberately **not** serialized this milestone (no
  asset-UUID system exists until Phase 12) - a documented gap, not an
  oversight. `WorldTransform` is derived/recomputed, never serialized.
- New `samples/scene_demo` (R7's demo/proof, a new sample rather than
  extending `pbr_demo` - avoids mixing M7's materials/PBR concerns, and
  needed a new minimal unlit shader anyway since
  `textured_mesh.frag.slang`'s push constants are already at Vulkan's
  128-byte ceiling): a 5-cube hierarchy (root + 3 children + 1
  grandchild) with the root's local rotation animated every frame - a
  live, visible proof that children move with their parent, not just a
  static screenshot - using a real per-object `WorldTransform`-derived
  model matrix (the first ECS-backed sample to do so; M10's `pbr_demo`
  migration bakes world position into vertex data and uses no model
  matrix at all). New `Key::J`/`Key::K` (save/load, mirrors `Key::G`/
  `Key::H`'s M8/M9 precedent) trigger a real `Scene::save`/`load`
  round-trip at runtime; loaded entities have their (never-serialized)
  `MeshRenderer`/color re-attached by the sample so the reloaded
  hierarchy remains visible - an honest demonstration of exactly what
  does/doesn't survive the round-trip today.

**Tests:** 624 assertions / 119 test cases (net +68/+17 from M10's
556/102): hierarchy consistency under interleaved attach/detach/
re-parent; world-transform propagation correctness for 2-3 level
hierarchies with non-identity rotation/scale at each level (verified
against independently-computed `glm` matrices, not the code under
test); `Transform` `to_json`/`from_json` round-trip and component-
registry correctness; and a full `Scene::save`/`load` round-trip test
(multi-level hierarchy into a **fresh** `Scene`, comparing entity count/
`Transform` values/hierarchy shape by local structure, not raw `Entity`
values) plus three malformed-file negative tests (non-contiguous id,
out-of-range `parent_ref`, unsupported version). No GPU-dependent unit
test was needed for the storage/serialization mechanism itself - only
`scene_demo`'s sample proof needed a real-hardware run.

**Manual verification (2026-09-11):** `samples/scene_demo` launched on
real hardware (AMD Radeon RX 7900 XTX) with zero Vulkan validation
warnings/errors. Screenshot
(`docs/performance/renderdoc/scene_demo_hierarchy_screenshot.png`)
shows the 5-cube hierarchy rendering with distinct per-entity colors at
correct composed world positions. A real `Key::J`→save→`Key::K`→reload
round-trip was exercised via simulated keypresses: the saved JSON
matched the expected schema exactly (correct `parent_ref` chains
reproducing the authored hierarchy), and the reload completed with no
errors.

**Exit criteria:** See `.specify/specs/0011-scene-system/spec.md`
"Acceptance criteria" - all met. No deviations from plan.md's module
layout, data layout, JSON schema, or testing strategy, beyond one
signature-only detail: `Scene::save` is non-`const` (enumerating
entities via `ecs::View<Transform>` requires a non-`const` `Registry&`,
and this milestone must not add new public API to `engine/ecs` per its
own acceptance criteria) - no schema/behavior change. `git diff
064b3cf --stat -- engine/rhi engine/render_graph engine/ecs` (the M10
commit this milestone builds on) confirms zero changes to any of the
three modules.

**Known risks:** carried over from spec.md, none newly discovered -
unconditional per-frame `WorldTransform` recomputation (no dirty-flag
optimization) and scene-file versioning (only a `"version"` field
exists, no migration logic) remain documented, accepted gaps,
revisitable per spec.md's "Future reconsideration criteria" once a
concrete need (a measured perf bottleneck, or a second saved-file-
producing milestone) exists.

---

## M12 - Editor Shell (Phase 11a: dedicated editor executable, viewport, hierarchy panel, load/save UI)

**Status:** DONE (2026-09-14)

**Objective:** Build the engine's first GUI editor - a new, dedicated
`editor/` executable (not an edit/play-mode toggle inside the engine
runtime) that boots Aurore, renders a `Scene`'s content into a docked
viewport panel, shows a navigable hierarchy panel, and exposes load/
save UI. `ROADMAP.md`'s Phase 11 ("Editor - viewport, hierarchy,
inspector, gizmos") was split this milestone into Phase 11a (this
milestone) and Phase 11b (inspector + gizmos, deferred, not yet
spec'd), mirroring the Phase 4/4b and 8/8b precedent. Three
architecture decisions were human-approved before implementation
(2026-09-11): (1) **Dear ImGui via vcpkg**
(`imgui[vulkan-binding,win32-binding,docking-experimental]`) as the
engine's first UI toolkit; (2) a new, separate `editor/` executable;
(3) the Phase 11a/11b split itself.

**What was built:**

- New `editor/` executable (mirrors `samples/`) booting a window +
  Vulkan device + Dear ImGui (Win32+Vulkan backends, docking enabled).
  Bridged two real architecture-boundary tensions this required: (1)
  Dear ImGui's Vulkan backend needs raw `VkInstance`/`VkDevice`/
  `VkQueue`/`VkCommandBuffer`/`VkImageView` handles that `engine/rhi`'s
  abstract `Device`/`CommandList` deliberately don't expose (ADR-0003)
  - resolved via a new, narrowly-scoped public header
  `engine/rhi/include/aurore/rhi/vulkan_native_handles.hpp`
  (`aurore::rhi::vulkan` namespace, backed by small accessors on the
  concrete `VulkanDevice`/`VulkanCommandList` classes) rather than
  changing the abstract interfaces; (2) Dear ImGui's Win32 backend
  needs raw window messages forwarded to it - resolved via a new
  `aurore::platform::Window::set_message_hook()` (generic `void*`/
  integer-typed signature, mirrors the `Key::G`/`H`/`J`/`K` precedent
  of small, non-gated platform additions). One real bug found and
  fixed during T002 verification: Dear ImGui's Win32 backend
  unconditionally sets `ImGuiBackendFlags_PlatformHasViewports`
  regardless of whether multi-viewport is requested, making
  `ImGui_ImplVulkan_Init()` assert - fixed by explicitly clearing the
  flag (this milestone never enables multi-viewport, an explicit
  non-goal).
- **Viewport panel** (`editor/viewport_panel.hpp`/`.cpp`): renders a
  `Scene`'s `Transform`+`MeshRenderer`+`WorldTransform` entities into
  an owned, resizable color+depth image pair, displayed via
  `ImGui_ImplVulkan_AddTexture`/`ImGui::Image()`. Implementation
  revealed a genuine, unanticipated architecture gap - human-approved
  (2026-09-11) mid-milestone - `CommandList::begin_rendering()`'s color
  attachment was hardcoded to the swapchain image; there was no
  existing way to render color into an arbitrary owned image at all
  (this spec's own research had incorrectly assumed otherwise). Added
  `CommandList::begin_offscreen_rendering(color_image, depth_image,
  clear_color, clear_depth)`, mirroring M9's `begin_shadow_rendering`
  precedent (a new, purpose-built entry point, zero change to
  `begin_rendering()`'s existing contract) - bypasses
  `engine/render_graph` entirely for this single pass. Two further
  real bugs found and fixed: a pipeline/image color-format mismatch
  (fixed via `GraphicsPipelineDesc::color_attachment_format`), and a
  descriptor-set-still-in-use race when recreating viewport images on
  panel resize (fixed with an explicit `wait_idle()`).
- **Hierarchy panel** (`editor/hierarchy_panel.hpp`/`.cpp`): a free
  function walking the `Scene`'s root entities and recursively
  rendering `Parent`/`Children` as `ImGui::TreeNode`s with
  click-to-select highlighting - no new `engine/ecs`/`engine/scene`
  API, reuses `scene::propagate_world_transforms`'s existing
  root-finding convention.
- **Load/save UI** (`editor/scene_io_panel.hpp`/`.cpp`): a text input
  (fixed working-file default) + "Save"/"Load" buttons wired to
  `Scene::save`/`load`, verified via real mouse clicks on the rendered
  UI (not a scripted keypress) - a full save/load round-trip through
  actual user interaction, correctly showing `MeshRenderer`/color *not*
  surviving the round-trip (spec 0011's documented gap, re-attached
  with defaults after load).

**Tests:** 624 assertions / 119 test cases (unchanged from M11 - no new
CPU-only unit-testable logic this milestone; ImGui panel layout/
rendering is not meaningfully unit-testable, per spec.md R9, mirroring
M7-M9's BRDF/shadow visual-correctness precedent). Verified green on
both `clang-debug` and `clang-release` throughout.

**Manual verification (2026-09-14):** full editor sessions on real
hardware (AMD Radeon RX 7900 XTX) across every task: boot (T002), two
live window resizes correctly recreating the viewport (T003), hierarchy
navigation/selection matching the actual scene structure (T004), and a
real save-then-load round-trip via actual mouse clicks (T005) - zero
Vulkan validation warnings throughout. Four screenshots captured (see
`docs/performance/renderdoc/editor_shell_t002..t005_*.png`).

**Exit criteria:** See `.specify/specs/0012-editor-shell/spec.md`
"Acceptance criteria" - all met. R7 (no new public API to `engine/rhi`/
`engine/render_graph`/`engine/ecs`/`engine/scene`) was amended
mid-milestone (human-approved) to exempt exactly one `engine/rhi`
addition (`begin_offscreen_rendering`) - confirmed via `git diff
--stat` that no other public API in any of the four modules changed.

**Known risks:** the load/save UI's fixed-text-path input (no native
file-picker dialog) and the single-window, single-`Scene` editor
architecture are documented, accepted simplifications for this first
cut - revisit per spec.md's "Future reconsideration criteria" once a
concrete need exists. Phase 11b (inspector, gizmos) remains unscheduled
- entity editing, transform manipulation, and undo/redo are all
explicit non-goals of this milestone.

---

## M13 - Editor Inspector & Gizmos (Phase 11b: component property editing, transform gizmos, hierarchy editing)

**Status:** DONE (2026-09-16)

**Objective:** Complete `ROADMAP.md`'s long-standing "create/edit/save
a scene" vertical slice by adding the editing capability M12 explicitly
deferred: an inspector panel for editing the selected entity's
`Transform`, viewport gizmos (translate/rotate/scale) via ImGuizmo, and
hierarchy editing (create/delete entities, drag-and-drop reparenting).
Three architecture decisions were human-approved before implementation
(2026-09-14): (1) **ImGuizmo via vcpkg** as the gizmo library - "for
now," a custom implementation remains a possible future
reconsideration; (2) **hand-written per-component `draw_inspector`
functions + an explicit registry**, structurally separate from M11's
serialization registry, not a reflection system - the third
consecutive milestone (M10, M11, M12) to reconfirm this non-goal; (3)
**entity create/delete/reparent included in this milestone** (not
deferred to a further Phase 11c).

**What was built:**

- **Inspector panel** (`editor/inspector_panel.hpp`/`.cpp`): a
  `ComponentInspectorEntry{name, has, draw}` registry with one entry
  for `Transform` (`ImGui::DragFloat3` for position/scale, Euler-degree
  conversion via `glm::eulerAngles`/`glm::quat` for rotation, GTX
  extension gated locally). `hierarchy_panel.hpp`/`.cpp` gained a
  `selected_entity()` accessor (M12's selection state was a file-local
  static, not previously exposed) as the inspector's data source.
- **Viewport gizmo** (`editor/gizmo.hpp`/`.cpp`, new `imguizmo`
  dependency): `ImGuizmo::SetDrawlist()`/`SetRect()` scoped to the
  viewport panel's own screen rectangle (drawn from inside
  `ViewportPanel::draw_panel()`, since ImGuizmo requires the panel's
  ImGui window to still be current), `T`/`E`/`R` keys toggle
  translate/rotate/scale mode, `glm::decompose` converts the gizmo's
  world-space result back to parent-relative local space when the
  selected entity has a `Parent`.
- **Orbit camera controller** (`editor/main.cpp`, added mid-session,
  human-approved 2026-09-15 - a real gap found during manual
  verification, not in the original plan: M13's spec never addressed
  camera controls at all, and a fully static camera made gizmo testing
  impractical). Right-drag orbits, middle-drag pans, scroll wheel
  zooms (Blender/Unity-like). `engine/platform` gained its first
  scroll-wheel input support (`InputState::mouse_scroll_delta()`,
  `WM_MOUSEWHEEL` in `win32_window.cpp`) and `ViewportPanel` gained
  `is_hovered()` so camera dragging never fires while interacting with
  other panels.
- **Hierarchy panel entity editing** (`editor/hierarchy_panel.cpp`,
  extends M12): "Create Entity"/"Create Child Entity" actions, a
  right-click "Delete" implementing plan.md's child-reparenting
  algorithm (a deleted entity's children are reparented to its own
  parent, or become roots, never silently destroyed alongside it -
  matches Unity/Unreal/Godot's own default single-entity-delete
  behavior), and drag-and-drop reparenting (including dropping onto
  empty space to become a root) via `Scene::set_parent()`/
  `clear_parent()`.
- R6's convergence criterion (no new public API in `engine/rhi`,
  `engine/render_graph`, `engine/ecs`, or `engine/scene`) confirmed via
  `git diff --stat` - all new logic lives in `editor/` plus the
  platform layer's additive scroll-wheel support.

**Bugs found and fixed during manual verification** (three separate
rounds of human-in-the-loop interactive testing, since this agent's own
screen-automation attempts to click/drag inside the editor window
proved unreliable and were abandoned in favor of handing verification
to the human - misclicks landed on unrelated desktop applications at
least once):

1. A pre-existing (since M12) Viewport-window auto-collapse bug: with
   no saved `imgui.ini` layout, the window had no explicit size hint
   and auto-fit to its empty first-frame content (no texture yet),
   permanently collapsing to ~32x36px - masked for months by a
   developer's own saved layout, only exposed when this session's
   troubleshooting deleted it. Fixed with
   `ImGui::SetNextWindowSize(ImGuiCond_FirstUseEver)`.
2. A leftover M12 demo animation (continuous root-entity rotation in
   `editor/main.cpp`) unconditionally overwrote the selected entity's
   `Transform` every frame, fighting with and undoing any gizmo edit -
   removed.
3. Inverted vertical gizmo-drag direction and visible shape distortion
   while rotating, both traced to the same root cause:
   `core::perspective()` bakes in Vulkan's Y-flip (correct for
   rendering) but ImGuizmo's own screen-space math assumes a standard,
   un-flipped projection - fixed by giving ImGuizmo a locally
   un-flipped copy of the projection matrix.
4. Inverted camera-orbit axes, flipped per human feedback to match
   Blender/Maya's "grab the world" convention.

A fifth apparent issue (a saved scene file containing default,
unedited `Transform` values instead of the human's gizmo edit) was
investigated by this agent directly inspecting the saved JSON - both
`Scene::save`/`load` round-tripped correctly; the human's edit had
simply not taken effect on that particular attempt (confirmed working
on retry) - no code defect, no fix needed.

**Tests:** 624 assertions / 119 test cases (unchanged - ImGui/ImGuizmo
panel interaction is not meaningfully unit-testable, mirrors M12's R9
framing; the platform layer's new scroll-delta accumulation is a
1-line `+=`, not meaningfully separable either). Verified green on both
`clang-debug` and `clang-release` after every fix.

**Manual verification:** full interactive sessions on real hardware
across T004/T004b/T005, human-in-the-loop across multiple rounds of
feedback: gizmo translate/rotate/scale (with correct, non-inverted
directionality after the fix), orbit/pan/zoom camera (with correct
axes after the fix), entity create/delete-with-reparenting/drag-and-
drop reparenting, and a save/gizmo-edit/reload round-trip - zero Vulkan
validation warnings throughout every session. Screenshots:
`docs/performance/renderdoc/editor_inspector_gizmos_t002_beginframe_screenshot.png`,
`..._t003_inspector_panel_screenshot.png`,
`..._t004_gizmo_screenshot.png`,
`..._t005_hierarchy_gizmo_screenshot.png`.

**Exit criteria:** See `.specify/specs/0013-editor-inspector-gizmos/
spec.md` "Acceptance criteria" - all met (R1-R7). R6's "no new public
API" convergence check passed without needing amendment (unlike M12's
`begin_offscreen_rendering` exception).

**Known risks:** click-to-select an entity directly in the viewport
(vs. only via the Hierarchy panel) remains unimplemented - raised by
the human as a "cool future feature," explicitly not added to this
milestone's scope (would need CPU ray/AABB picking or a GPU object-ID
buffer, neither of which exists yet) - tracked as a candidate future
task. Undo/redo, multi-entity selection, and entity renaming remain
explicit non-goals, unchanged from spec.md.

---

## M14 - Asset Pipeline Foundation (Phase 12a: asset UUIDs, glTF mesh import, MeshRenderer serialization)

**Status:** COMPLETE (2026-10-12 human acceptance/convergence recovery).
Implementation was delivered in `260de38` (PR #61, 2026-09-18); T011/T012
record the full-workflow human confirmation and current documentary CI delivery.

**Objective:** Give Aurore its first real asset-identity system and
its first external mesh importer - every entity in every sample/demo/
editor scene previously rendered a hand-authored, hardcoded cube (or,
for `pbr_demo`, procedurally-generated spheres); there was no way to
load an actual authored 3D model. `ROADMAP.md`'s one-line Phase 12
("importers, UUIDs, dependency graph, cook") was split into **Phase
12a** (this milestone) and **Phase 12b** (dependency graph, a cook/
offline-processing step, texture-asset UUIDs, hot-reload - deferred,
unscheduled), mirroring the Phase 4/4b, 8/8b, and 11a/11b split
precedent. Three architecture decisions were human-approved before
implementation (2026-09-16): (1) **`tinygltf` via vcpkg** as the glTF
2.0 parsing library - depends only on `nlohmann-json`/`stb`, both
already vendored (M11, M3), zero new transitive dependency surface;
(2) **UUID + JSON sidecar** (`<source>.meta.json`) as the asset-
identity model, mirroring this project's own M11 `nlohmann-json`
precedent rather than a central registry; (3) **`ecs::MeshRenderer`
gains an `assets::AssetId` field**, replacing its existing opaque
buffer-id fields outright - a real public API change to an M10
component, and a new `engine/ecs` -> `engine/assets` module
dependency (the same kind M6 already established for `::material`).

**What was built:**

- New `engine/assets` module: `assets::AssetId` (128-bit UUID, random
  v4, hex-string/JSON round-trip, `std::hash` specialization),
  `assets::AssetMetadata` (the `.meta.json` sidecar - mints a new
  `AssetId` + FNV-1a64 content hash on first import, otherwise reads
  the existing sidecar unmodified), a glTF 2.0 mesh importer
  (`gltf_mesh_importer.cpp`, via the new `tinygltf` dependency) that
  reads a `.gltf`/`.glb` file's first mesh primitive's POSITION + index
  buffer and uploads via the existing `rhi::Device::create_buffer()`
  API (no new RHI capability needed - the first milestone since M2 to
  not require one), and `assets::AssetManager` tying these together
  with an `AssetId -> MeshAsset` in-memory cache.
- `ecs::MeshRenderer`'s `vertex_buffer_id`/`index_buffer_id`/
  `index_count` fields replaced outright with a single `assets::
  AssetId mesh` field (`first_index`/`material` unchanged) - migrated
  every existing call site (`samples/pbr_demo`, `samples/scene_demo`,
  the editor). `engine/scene` gained a `MeshRenderer` `to_json`/
  `from_json` + registry entry, closing M11/M13's long-documented
  `MeshRenderer`-serialization gap.
- The editor's hardcoded demo scene now loads and renders
  `assets/sphere.glb` (a committed CC0 test asset) via `AssetManager`
  - the concrete, demonstrable proof this milestone exists to produce:
  a real imported mesh alongside the pre-existing hardcoded cube
  hierarchy, visually distinct (a genuinely round shape) so the
  screenshot itself makes "this is not the hardcoded cube" legible.

**Real, unplanned issues found and fixed along the way** (documented
in tasks.md's per-task as-built notes, not silently absorbed into "it
works now"):

1. `tinygltf` ships no CMake package config at all (unlike `stb`,
   which ships its own `FindStb.cmake`) - fixed with `find_path()`,
   independently confirmed correct by vcpkg's own post-install usage
   banner.
2. vcpkg's pinned registry SHA512 for `tinygltf` v3.0.0 did not match
   what GitHub actually serves for that release tarball - fixed with a
   minimal local overlay port (`vcpkg-overlays/tinygltf/`), not a
   broad `builtin-baseline` bump.
3. A wrong assumption in this milestone's own plan.md: it assumed a
   shared position+normal+UV vertex layout across samples; the actual
   integration target (the editor/`scene_demo`) turned out to use a
   position-only layout - caught by reading the actual pipeline
   vertex-input configuration before writing the importer, not after.
4. The first candidate test asset sourced for `assets/` (Khronos's own
   `Box.glb`) was rejected after downloading it - CC-BY 4.0, not CC0,
   and itself a cube, which would have silently defeated the later
   "visually distinct from the existing hardcoded cube" verification
   goal. Replaced with `assets/sphere.glb` (CC0, ~291KB) before
   anything was committed.
5. Migrating `samples/pbr_demo`'s 6-sphere grid (which shares one
   combined vertex/index buffer, sliced per-entity via `first_index`)
   to the new `AssetId`-only `MeshRenderer` only remains correct
   because every sphere's slice happens to have the same index count
   - confirmed by reading the generation loop before assuming it.
6. A real regression bug in `attach_default_renderables` (both
   `scene_demo` and the editor): once `MeshRenderer` correctly round-
   trips through save/load on its own, gating `DemoColor` re-
   attachment behind "this entity is missing a `MeshRenderer`" would
   have silently left every reloaded entity colorless and invisible -
   found and fixed before it ever shipped.
7. The real imported sphere asset initially rendered invisible in the
   editor - its source geometry is authored in tiny CAD units
   (~0.001-unit radius, confirmed by inspecting the glTF JSON's
   accessor min/max directly), not this project's usual ~1-unit scale;
   fixed with a documented, deliberately large `Transform::scale`.

**Tests:** 674 assertions / 135 test cases in `clang-debug` (up from
624/119 at M13's close - 50 new assertions / 16 new test cases this
milestone: `AssetId`, `AssetMetadata`, and `MeshRenderer` serialization
round-trips), 659/132 in `clang-release`. GPU-touching code (the
importer, `AssetManager`, the editor's render-sync integration) has no
meaningful standalone unit test short of actually rendering it (spec.md
R7's own framing, mirrors this project's established GPU-vs-CPU testing
split) - verified via real-hardware manual runs instead.

**Manual verification:** the editor's real-imported-sphere rendering
was verified on real hardware (`clang-debug`), zero Vulkan validation
warnings (full log inspected, not just absence of a crash). Screenshot:
`docs/performance/renderdoc/
editor_asset_pipeline_t009_real_gltf_mesh_screenshot.png`. The save/
reload half of the full workflow was **not** re-verified via an actual
live UI click-through this session (this agent's own screen-automation
attempts proved unreliable in the previous milestone and were not
repeated there). The 2026-10-06/09 reconciliation correctly retained that
required gap; component serialization did not establish live UI integration.
On 2026-10-12 the human explicitly selected **Full workflow manually verified**:
import/render/save/reload, the same mesh, clean Vulkan validation and repeated
loading with one upload. T011 records this current human attestation without
inventing a runtime revision/environment, raw logs, or new agent observation.
Missing historical captures are explicitly accepted, not reported performed.

**Exit criteria:** `.specify/specs/0014-asset-pipeline-foundation/spec.md`
acceptance is satisfied by the unchanged delivered evidence and T011's
2026-10-12 human receipt; T012 reviews the as-delivered contract. Documentary
amendment `50edba4` is published in PR #62 with all nine CI checks passing.

**Known risks:** a procedurally-registered mesh's `AssetId` (the
editor's/`scene_demo`'s hardcoded cube, `pbr_demo`'s sphere grid) is
only valid within the process run that minted it - never persisted to
a sidecar, unlike a real imported asset - so a scene saved in one
session referencing such a mesh would silently fail to render it if
reloaded in a separate, later launch (not a crash, documented in
`AssetManager::find()`'s own doc comment). Phase 12b (dependency
graph, cook step, texture-asset UUIDs, hot-reload) remains unscheduled
- only mesh geometry has asset-UUID identity this milestone; materials/
textures are untouched.

---

## M15 - Physics Foundation (Phase 13a)

**Status:** IN_PROGRESS — T001 approval, T002 dependency/private registration
and T003 public types/abstract interface delivered; T004 backend/local CPU/
quality, fresh full CI and clean source/receipt delivery observed in PRs
#76/#77 after verified bridge shutdown/replacement (KI-0014); owned cleanup
observed. Components/sync/demo remain pending; M15 incomplete.
See `.specify/specs/0015-physics-foundation/`.
**Dependency:** M14's required acceptance/convergence complete.
**Scope:** Approved Jolt-backed physics abstraction, rigid-body/collider
components, sample-local ECS synchronization and a falling-boxes sample.
T001's actual three-scope human receipt approves independent workers and
oversubscription risk, exact public APIs/dependencies, behavioral invariants
and the Phase 13 split; ADR-0013 indexes the decision. T005-T008 are unstarted.
Phase 13b's playable character controller is the approved next physics
milestone; vertical slice #5 remains unsatisfied by falling boxes.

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

**Status:** DRAFT (2026-12-01), human-scheduled small maintenance (0024:T007 asked and the human chose "a standalone small maintenance task right after M22, before M23 T000"). Not an engine milestone.
**Scope:** File > Import Environment... so a user can register their own Radiance `.hdr` from the editor through the existing `import_project_environment`, closing KI-0020 (found live by 0024:T006). One task, no architecture change. See feature 0028; M23 depends on it.
