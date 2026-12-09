# Aurore Engine - Project Status

Last updated: 2026-12-09

This dashboard owns the selected execution checkpoint, not a duplicate task
ledger or history. `MILESTONES.md`'s execution index owns milestone closure;
feature `tasks.md` owns task state/evidence. Earlier dashboard history is
preserved in Git and referenced feature/milestone records.

## Execution checkpoint

- Milestone: M34
- Feature: 0037-terrain
- Task: 0037:T005
- Phase: publication
- Branch: feature/0037-converge-m34
- Integration base: 3c7454200fc828bf9ee8dfdb8e7ca94344373182
- Checkpoint: HEAD
- Blocked by: none
- Resume: Run `/next`. 0037:T005 (M34 convergence and the DRAFT 0038 vegetation bundle) is validated `[v]` in its sole PR [#241](https://github.com/etherhum/aurore-engine/pull/241); resume its Ready/current-head CI/exact-head merge/cleanup, never another task. 0038:T000 (the vegetation research and human approval gate) follows after its verified delivery.

**0037:T005 local acceptance (2026-12-09):** documentation only. M34 convergence recorded (R1-R8 against code, ADR-0035 and ADR-0036, ledger T005 Evidence); the human ran the self-demo and answered "I checked, it works"; KI-0022 RESOLVED; the rollups name T005 as converging M34 (COMPLETE is folded after its verified delivery, as for M33); the DRAFT 0038 vegetation bundle (spec R1-R9, plan, research, tasks T000-T006) prepared with F3801 and the M35 row; the M33 status paragraphs archived. Sole PR [#241](https://github.com/etherhum/aurore-engine/pull/241).

**0037:T004 delivery recovered (2026-12-09):** sole PR#240 reviewed `d83fa6da52ddebc9c078176e99164f772e84f6e3` MERGED at `3c7454200fc828bf9ee8dfdb8e7ca94344373182` (second parent equals the reviewed head); workflow `CI` run `48400364524` success including `quality-gate`; remote and owned local branch deleted (`scripts/verify_delivery.ps1 -Pr 240`). Folded on feature/0037-converge-m34.

**0037:T004 local acceptance (2026-12-09):** the terrain on the real editor (ledger T004 Evidence): msvc-debug 1148/1148; live on the RX 7900 XTX with validation on (681 clean log lines, clean exit): `terrain_scene.json` with relief, grass/dirt/rock blending, sky, fog and shadows; the sun moved; Play with the character walking and jumping on the terrain and Stop restoring it; sculpt, paint, regenerate and height-map import with undo/redo; save/load/save and save after Play/Stop byte-identical; regression of resize, minimize/restore, `sky_scene.json`, `fog_scene.json`, picking, gizmo and undo, orbit, the HDR environment path and thumbnails. Sole PR [#240](https://github.com/etherhum/aurore-engine/pull/240).

**0037:T003d delivery recovered (2026-12-09):** sole PR#239 reviewed `360a7f98386c78ba7a69bab43938b864a88138a1` MERGED at `8ed659ea231af14e49231dfc1e4fbccc68dc7c5b` (second parent equals the reviewed head); workflow `CI` run `48396395024` success including `quality-gate`; remote and owned local branch deleted (`scripts/verify_delivery.ps1 -Pr 239`). Folded on feature/0037-terrain-acceptance.

**0037:T003d local acceptance (2026-12-09):** reverse-Z for the scene renderer's views, cascades over a 200 m shadow distance (lambda 0.75) with a fade, the cluster range following the point lights, a background fog distance input, the editor's 5 km far plane and 1 km orbit (ledger T003d Evidence); msvc-debug 1148/1148, clang-format clean; live on the RX 7900 XTX with validation on (180 clean log lines): `terrain_scene.json` and a 1024 m resize seen whole with no clipping or z-fighting, Play walk, the sky and fog scenes, picking, gizmo and thumbnails; `lighting_demo` clean. Sole PR [#239](https://github.com/etherhum/aurore-engine/pull/239).

**0037:T003c delivery recovered (2026-12-09):** sole PR#238 reviewed `aa4166872789096a9b35c46e0843b41fa6a741ef` MERGED at `28bdf0aa0d2f68aa82b7ecf1efa9482196678c13` (second parent equals the reviewed head); workflow `CI` run `48389355799` success including `quality-gate`; remote and owned local branch deleted (`scripts/verify_delivery.ps1 -Pr 238`). Folded on feature/0037-reverse-z.

**0037:T003c decision (2026-12-09):** the human disposed KI-0022 with "Reverse-Z + shadow dist. (Recommended)"; recorded as [ADR-0036](docs/decisions/ADR-0036-reverse-z-view-range.md) (ACCEPTED): reverse-Z depth for the main views with a multi-kilometer far plane, the cascades over a separate shadow distance (working 200 m), the cluster and background-fog ranges kept off the far plane, the editor orbit up to about 1 km. New task T003d implements it before T004.

**0037:T003b delivery recovered (2026-12-09):** sole PR#237 reviewed `0e04270bfd331bc71a439b6f0b7fa12aafc27ada` MERGED at `4411671084aae83244c5b67da2a190010b26f97d` (second parent equals the reviewed head); workflow `CI` run `48386000027` success including `quality-gate`; remote and owned local branch deleted (`scripts/verify_delivery.ps1 -Pr 237`). Folded on feature/0037-view-range-decision.

**0037:T003b local acceptance (2026-12-09):** terrain layer painting in the editor (ledger T003b Evidence): Paint as the terrain tool's fifth brush (layer, radius, strength, falloff), renormalised RGBA8 weights, one undo entry per stroke holding its dirty rectangle's weights, no collision rebuild for paint strokes, the Inspector "Sculpt and Paint" section. msvc-debug 1142/1142, Format and Tidy passed; the live run on the RX 7900 XTX with validation was clean (951 log lines): rock and grass painted with height-blended edges, undo saved the sidecars byte-identical to the committed files, redo restored the painting, save/load/save byte-identical. Sole PR [#237](https://github.com/etherhum/aurore-engine/pull/237).

**0037:T003a delivery recovered (2026-12-09):** sole PR#236 reviewed `8e11c13ff4eb1d8cfd71034c9d6ed5dbe334a7fd` MERGED at `cadc0722f4842ad14770e25f231cb51a8d1a3b44` (second parent equals the reviewed head); workflow `CI` run `48267227072` success including `quality-gate`; remote and owned local branch deleted (`scripts/verify_delivery.ps1 -Pr 236`). Folded on feature/0037-terrain-paint.

**0037:T003a local acceptance (2026-12-09):** terrain sculpting in the editor (ledger T003a Evidence): the Inspector Terrain section's Sculpt Tool with Raise, Lower, Smooth and Flatten (radius, strength, falloff), left-drag in a view through a CPU ray march, a brush outline on the surface, one undo entry per stroke holding its dirty rectangle, only the changed chunks rebuilt, and in paused Play the collision rebuilt at stroke end and on Undo/Redo. msvc-debug 1134/1134, Format and Tidy passed; the live run on the RX 7900 XTX with validation was clean (148 log lines): undo/redo and load/save byte-identical, the character walked on the sculpted hill and climbed a bump raised while paused, the save after Stop identical. Paused-Play sculpting is a recorded reversible choice (ADR-0035 section 4 as-built note).

**0037:T003 delivery recovered (2026-12-09):** sole PR#235 reviewed `2335c9bf41d113db234777b8964ab86e5e1cb48a` MERGED at `64a3f2dfabebc6448a74bc4eeece91fbc2ba01bf` (second parent equals the reviewed head); workflow `CI` run `48117933586` success including `quality-gate`; remote and owned local branch deleted (`scripts/verify_delivery.ps1 -Pr 235`). Folded on feature/0037-terrain-sculpt.

**0037:T003 local acceptance (2026-12-08):** the terrain authoring in the editor (ledger T003 Evidence): Create > Terrain and Add Component > Terrain (one per scene), the Inspector's Terrain section (size, spacing, height scale, generator with Regenerate and Import Height Map, rules with Apply Rules, layer maps, tiling, contrast, triplanar), terrain undo entries (whole-component data entries counted against the byte bound, settings entries keeping the data), terrain data actions refused in Play (a recorded choice in ADR-0035's section 4 "As built"); msvc-debug 1122/1122, Format and Tidy; live V-GUI on the RX 7900 XTX: create, resize, settings, Apply Rules, Regenerate, import with undo/redo, a layer map, save/load and Play/Stop byte-identical, clean logs. Sole PR [#235](https://github.com/etherhum/aurore-engine/pull/235).

**0037:T002b delivery recovered (2026-12-08):** sole PR#234 reviewed `03b612c3c6c9d24dd75e9e6580b7b61c7fb7682c` MERGED at `7db04131aeeab18adbc8d190734e71a5d96f2b34` (second parent equals the reviewed head); workflow `CI` run `48075954938` success including `quality-gate`; remote and owned local branch deleted by the merge (`scripts/verify_delivery.ps1 -Pr 234`). T002b `[x]` folded on the 0037:T003 branch.

**0037:T002b local acceptance (2026-12-08):** the terrain content (ledger T002b Evidence), split from T003 (AGENTS.md section 2): ambientCG Ground048 (dirt) and Grass004 (grass) maps downloaded with the human's approval and recorded under CC0, the grass without its glossy roughness map; the generated `terrain_scene.json` and its sidecars (128 m, 30 m relief, dirt 54 %, grass 33 %, rock 12 %, sky, fog, player), reproducible byte for byte; msvc-debug 1112/1112, Format and Tidy; live V-GUI on the RX 7900 XTX: the three layers under the sky and the fog, Play with the character walking on the terrain, Stop restoring, clean logs. Sole PR [#234](https://github.com/etherhum/aurore-engine/pull/234).

**0037:T002a delivery recovered (2026-12-08):** sole PR#233 reviewed `88750af9f93e17bdb4cdbd752ee0873b66040841` MERGED at `b59110c0b98e28a0d49254ed94bbf0f7f67da5cb` (second parent equals the reviewed head); workflow `CI` run `47907105550` success including `quality-gate`; remote and owned local branch deleted by the merge (`scripts/verify_delivery.ps1 -Pr 233`). T002a `[x]` folded on the 0037:T002b branch.

**0037:T002a local acceptance (2026-12-07):** the layered terrain materials (ledger T002a Evidence): the 224-byte `TerrainParams` record at set 0 binding 17 (`rhi::Device::update_terrain`, a reflection test), `shaders/terrain.frag.slang` (RGBA8 weight map, height blend, triplanar with whiteout normals on flagged layers, macro variation, far tiling blended over 25-90 m) sharing the meshes' lighting through the new `shaders/lit_common.slang`, the editor's `TerrainFeed` uploading the weights and resolving the layer textures; msvc-debug 1107/1107, Format and Tidy passed; live V-GUI on the RX 7900 XTX: rock on the escarpment without stretching, grass in the gentle lows, height-blended boundaries, picking, the unlit Viewport, `sky_scene.json` unchanged, 0 validation/error/warning lines. Sole PR [#233](https://github.com/etherhum/aurore-engine/pull/233).

**0037:T002 delivery recovered (2026-12-07):** sole PR#232 reviewed `0364a749b4351c57f62bf1ea761eb8e200113b93` MERGED at `8ad00d0eded14daaee1dc61ecf0c7f11692455c9` (second parent equals the reviewed head); workflow `CI` run `47864138033` success; remote and owned local branch deleted by the merge (`scripts/verify_delivery.ps1 -Pr 232`). T002 `[x]` folded on the 0037:T002a branch.

**0037:T002 local acceptance (2026-12-07):** the terrain drawing (ledger T002 Evidence): terrain pipelines in the scene renderer (the CDLOD vertex stage `shaders/terrain.vert.slang` with the meshes' fragment stage, a cascade-depth pipeline), `plan_terrain` (level L below 2.25 chunk diagonals x 2^L, morph over [0.75, 0.98], per-view and per-cascade culling), the editor's `TerrainFeed`; msvc-debug 1101/1101, Format and Tidy passed; live V-GUI on the RX 7900 XTX (four runs, the last three with 0 validation/error/warning lines): relief, sun, shadows, sky ambient, fog, no cracks or popping, picking in both tabs, the demo scene unchanged. An independent review's three low findings fixed, the fourth (dirty-chunk rebuilds) noted for T003a. Found KI-0022 (the editor camera's 100 m far plane; disposition pending before T004). Sole PR [#232](https://github.com/etherhum/aurore-engine/pull/232).

**0037:T001a delivery recovered (2026-12-07):** sole PR#231 reviewed `f24879f317527890fb79c5e0150529f32848172d` MERGED at `3ac8447087218c21437ad50b9fd4d6be46d29f1a` (second parent equals the reviewed head); workflow `CI` run `47852545118` success including `quality-gate` (the earlier head `b4e1f56` failed run `47849126491` in clang-tidy only, recorded in the ledger and the PR); remote and owned local branch deleted by the merge (`scripts/verify_delivery.ps1 -Pr 231`). T001a `[x]` folded on the 0037:T002 branch.

**0037:T001a local acceptance (2026-12-07):** the terrain collision (ledger T001a Evidence): `PhysicsBackend::create_height_field`/`rebuild_height_field` (Jolt `HeightFieldShape`, 16 bits per sample, Jolt 5.6.0 padding the 2^k + 1 sizes itself), `scene::colliding_terrain`, `PhysicsSync` building, moving and rebuilding it in Play, the Play body count including it; msvc-debug 1089/1089, Format and Tidy, clang-asan 174/174 on the physics/terrain/Play cases; a character stands, walks and jumps on a generated terrain and the camera cast sees it (window-free). No editor-visible change. Sole PR [#231](https://github.com/etherhum/aurore-engine/pull/231).

**0037:T001 delivery recovered (2026-12-07):** sole PR#230 reviewed `11dcd4226189c2b8b3bd5b97ce2ad4739b7e2fe3` MERGED at `96d4f18a823642d80548b9be745b845913bfaf45` (second parent equals the reviewed head); workflow `CI` run `47837502608` success including `quality-gate`; remote and owned local branch deleted by the merge (`scripts/verify_delivery.ps1 -Pr 230`). T001 `[x]` folded on the 0037:T001a branch.

**0037:T001 local acceptance (2026-12-07):** the terrain data and its persistence (ledger T001 Evidence): `ecs::Terrain`, the 16-bit PNG/`.r16` decoders, the fBm generator, normals, slope/height rules, 64-quad chunks with 4 LODs and morph heights, the `Terrain` registry entry, `.r16`/`.splat` sidecars beside the scene, scene format version 4 with the identity 3-to-4 migration; msvc-debug 1084/1084, Tidy and Format, clang-asan 152/152 on the scene/terrain/Play cases. No editor-visible change. Sole PR [#230](https://github.com/etherhum/aurore-engine/pull/230).

**0037:T000 delivery recovered (2026-12-07):** sole PR#229 reviewed `e4908735ead5dba158dbc1850f18dd03978bc354` MERGED at `25171e3253a3ef5276570c0211cf1f5bba4698ec` (second parent equals the reviewed head); workflow `CI` run `47828640907` success including `quality-gate`; remote and owned local branch deleted by the merge (`scripts/verify_delivery.ps1 -Pr 229`). T000 `[x]` folded on the 0037:T001 branch.

**0037:T000 decisions (2026-12-07):** the human answered the terrain decision form: "Chunked heightfield (Recommended)", "Splat + height blend (Recommended)", "Jolt HeightFieldShape (Recommended)" and, for authoring, "I would chose a full sculpt and paint, with the generate / importe / paint option to generate quickly a procedural terrain but the possiblity to create / edit one". Recorded as [ADR-0035](docs/decisions/ADR-0035-terrain-layered-materials.md) (ACCEPTED; amends ADR-0009 with scene format version 4); T001-T003 re-split into T001, T001a, T002, T002a, T003, T003a, T003b. Documentation only; V-DOC consistent and ready. Sole PR [#229](https://github.com/etherhum/aurore-engine/pull/229).

Older dated paragraphs (2026-10-06 to 2026-12-07, through M33) are archived verbatim in [docs/history/project-status-2026.md](docs/history/project-status-2026.md).

## Current scope

**Scene authoring priority approved (2026-10-13):** the human accepts the
recommended selection/import/lit-editor/materials/browser/skylight/spotlight
order plus authoring essentials, default docking, explicit collision authoring
and persistent reference-scene acceptance before the playable character.
ROADMAP owns priority; MILESTONES owns active/reserved stage mapping;
ADR-0016 records product approval versus unchosen technical design gates.
ADR-0024 (2026-12-03) amends the order after M22: the playable-character block
(M24, M26-M30, then M31) now precedes spotlights (M23) and the reference-scene
capstone (M25), which are deferred, not cancelled.
ADR-0032 (2026-12-05) places the nature and atmosphere block after M31: M32
physical sky and sun (0035), M33 fog, M34 terrain, M35 vegetation, M36 clouds,
M37 particles, then M25 as the nature reference-scene capstone; M23 stays
deferred until after the block.
M16/0018, M17/0019 and M18/0020 are COMPLETE (see below). M19/0021 is VALIDATION_PENDING: T000 (ADR-0020 approval), T001 (additive RHI calls), T001a (scene renderer, `lighting_demo` migration, frame-in-flight fix), T002 (the editor's Viewport and Renderer tabs), T003 (the `ecs::Light` component and its scene persistence) and T004 (editor light authoring) are delivered (PR#112, PR#114, PR#115, PR#116, PR#117, PR#118) and T005 (the sun's shadows in the Renderer tab) is delivered (PR#119) and T006 (the live acceptance) is delivered (PR#120); T007 (convergence, DoD and the prepared M20 bundle) is the selected task, validated on PR#121. M19 is COMPLETE once that delivery is folded. Maintenance 0017 is delivered.

Older dated paragraphs (2026-10-06 to 2026-12-01) are archived verbatim in [docs/history/project-status-2026.md](docs/history/project-status-2026.md).

## Delivery boundary

- **M0-M14:** COMPLETE under delivered contracts and explicit current human
  acceptance; missing historical captures are waived, not performed.
- **0005:T017 and 0014:T011/T012:** complete. Native state/49-fixture/
  147-file-format/109-link/fresh-checkout and CI evidence are retained in
  the owning task ledgers. No historical implementation was repeated.
- **M15 /0015:** COMPLETE under all recorded approved source/CPU/quality/live
  acceptance and final convergence plus verified native terminal receipt.
  The new authoring-before-controller priority changes future scheduling only;
  delivered threading, memory, API, collision and fixed-step policies stay.
- **M16 /0018:** COMPLETE: T000-T007 terminal delivery and accepted ADR-0017
  verified; T005-T007 through the one-time ADR-0015 close-out PR#93 and
  evidence-0018-T007. Final convergence/DoD recorded in T007.
- **M17 /0019:** COMPLETE: T000-T007 delivered (ADR-0018 accepted 2026-10-15; names via
  PR#95, frame selection via PR#98, duplicate via PR#99, history core via PR#100, integration via PR#101, live acceptance + convergence via PR#102 under the one-time close-out exception); final convergence/DoD recorded in 0019:T007.
- **M18 /0020:** COMPLETE: T000-T005 delivered (ADR-0019 accepted 2026-10-15; PR#103-PR#111, T005 reviewed 71f9d6ec merged af7aabd2); final convergence/DoD recorded in 0020:T005.
- **M19 /0021:** IN_PROGRESS: bundle prepared by 0020:T005 (spec, plan, research, tasks T000, T001, T001a, T002-T007); T000 (ADR-0020 approved 2026-10-16) is COMPLETE (PR#112); T001 (additive RHI) is COMPLETE (PR#114); T001a (scene renderer and the frame-in-flight fix) is COMPLETE (PR#115); T002 (editor Viewport and Renderer tabs on the scene renderer) is COMPLETE (PR#116); T003 (`ecs::Light` and its scene persistence) is COMPLETE (PR#117); T004 (editor light authoring and the `LightData` shader padding fix) is COMPLETE (PR#118); T005 (the sun's shadows in the Renderer tab and the `ShadowCascadeData` shader padding fix) is COMPLETE (PR#119); T006 (live lit-scene and persistence acceptance and the approved measurements) is COMPLETE (PR#120); T007 (convergence, DoD and the prepared 0022 bundle) is validated awaiting native delivery on PR#121; M19 closes when that delivery is folded and M20 / 0022 (DRAFT, T000 research and human approval first) is next.
- **MAINT-0017:** COMPLETE from actually delivered T001-T007 contracts and
  verified native evidence releases under ADR-0015. Its policy-only work has
  no engine/GPU demo; guarded merge authority and every actual gate remain.

## Navigation

- `MILESTONES.md` - execution index and historical as-delivered summaries.
- `.specify/specs/0015-physics-foundation/tasks.md` - T001's actual human approval, native validation and PR/CI delivery evidence; pre-M15 historical acceptance remains in the 0005/0008/0009/0014 ledgers and audit evidence in 0016.
- `.specify/specs/0017-ci-task-delivery/tasks.md` - actual CI/runner/protection/native delivery evidence and merge-authority clarification.
- `docs/architecture/overview.md` and `docs/decisions/` - current contracts.
- `docs/known-issues.md` / `docs/technical-debt.md` - persistent constraints.
- `docs/setup/toolchain.md` - environment and executable validation.
- `ROADMAP.md` / `FEATURES.md` - direction and stable implementation catalog.

## Next allowed action

**Only allowed action:** `/next` — finish 0037:T005's publication (PR #241: Ready, current-head CI, exact-head merge, cleanup); no other task starts.
