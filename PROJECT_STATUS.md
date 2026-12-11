# Aurore Engine - Project Status

Last updated: 2026-12-11

This dashboard owns the selected execution checkpoint, not a duplicate task
ledger or history. `MILESTONES.md`'s execution index owns milestone closure;
feature `tasks.md` owns task state/evidence. Earlier dashboard history is
preserved in Git and referenced feature/milestone records.

## Execution checkpoint

- Milestone: M38
- Feature: 0039-agentic-audit
- Task: 0039:T001
- Phase: publication
- Branch: feature/0039-program-replan
- Integration base: b7ddece11c0facd8c99ea3f01839e0ead62faad8
- Checkpoint: HEAD
- Blocked by: none
- Resume: Run `/next`. 0039:T001 (the human's re-plan, M38 convergence, the 0040 bundle) is validated `[v]` in its sole PR [#257](https://github.com/etherhum/aurore-engine/pull/257); resume its publication (Ready, current-head CI including `quality-gate`, exact-head merge, cleanup). After its delivery, 0040:T000 folds it, closes M38, opens M39 and presents the workflow v2 texts for approval.

**0039:T001 re-plan (2026-12-11):** the human approved the audit's re-plan:
- "Protocole d'abord (Recommandé)": M39 is workflow v2, then M40-M41 tooling, M42-M45 architecture, M46 cross-platform, M47-M49 Metal, M50 UI;
- "Un lot par objectif (Recommandé)";
- "Réduire + nightly (Recommandé)";
- "Oui, supprimer": the 3 stale worktrees were removed locally.

Recorded as the [ADR-0038](docs/decisions/ADR-0038-agentic-foundation-program.md) amendment; bundle 0040 prepared (DRAFT).

**0039:T000 delivery recovered (2026-12-11):** sole PR#256 reviewed `f55d1ef0b35c796a4c67409ba080afca3a45b908` MERGED at `b7ddece11c0facd8c99ea3f01839e0ead62faad8`; workflow `CI` run `48883926189` success including `quality-gate`; branches deleted (`scripts/verify_delivery.ps1 -Pr 256`). Folded on feature/0039-program-replan.

**Agentic foundation program (2026-12-11):** after M35 the human chose a program before more engine features:
- order: "Audit puis outils (Recommandé)";
- macOS: "Backend Metal natif";
- cleanup: "Large, avec garde-fous (Recommandé)";
- protocol weight and Windows/macOS parity delegated to Claude;
- Mac target: an M2 Pro with 16 GB.

Recorded as [ADR-0038](docs/decisions/ADR-0038-agentic-foundation-program.md); M38 (feature 0039, phase 0b-audit) opened by 0039:T000.

**0038:T006 delivery recovered (2026-12-11):** sole PR#255 reviewed `74148344ea18a65cb89c35fbba1382d73a0df7dd` MERGED at `d8593ef96b61f1004cd508d6f8510abad59f4fc7` (second parent equals the reviewed head); workflow `CI` run `48841624150` success including `quality-gate`; remote and owned local branch deleted (`scripts/verify_delivery.ps1 -Pr 255`). M35 and F3801 COMPLETE; folded on feature/0039-agentic-audit.

**0038:T005b delivery recovered (2026-12-11):** sole PR#254 reviewed `a6416a307372caa4b1beacf492b3a3e03969dde9` MERGED at `7ed9af4048823c3005c11957e24e7b2b17713979` (second parent equals the reviewed head); workflow `CI` run `48837758819` success including `quality-gate`; remote and owned local branch deleted (`scripts/verify_delivery.ps1 -Pr 254`). KI-0005 resolved; folded on feature/0038-m35-convergence.

**M35 scope disposition (2026-12-11):** asked "Should I narrow T006 to closing M35 only and leave the next milestone open for your new objective?", the human answered "yes": T006 converges M35 without an M36 bundle; M36, M37 and M25 are deferred (ADR-0032 amendment) and the next milestone is the human's new objective.

**0038:T005b local acceptance (2026-12-11):** the procedural grass casts the sun's cascaded shadows (a depth-only grass caster with the same wind and character push, the view culling grown by the shadow length), and shadow receivers offset by 2 texels of their cascade instead of 1.0 m (the human's "Per-cascade texel offset", KI-0005 resolved): msvc-debug build, `ctest` 1244/1244, Format and full Tidy (265) clean; live on the RX 7900 XTX with validation on: grass blade shadows on the ground (shadows-on/off difference 87,013 pixels against 14,728 before), Play push, Pause steady, Stop restore, no acne on the default, terrain, sky, fog and vegetation scenes, 0 validation/error lines; ledger T005b Evidence. Sole PR [#254](https://github.com/etherhum/aurore-engine/pull/254).

**0038:T005a delivery recovered (2026-12-11):** sole PR#253 reviewed `9b11003b3cd68311a66d66c3dd8198d6226f1cc1` MERGED at `256381d5c6f46e8220a8acb7e6bf10b0a34c3031` (second parent equals the reviewed head); workflow `CI` run `48832780177` success including `quality-gate`; remote and owned local branch deleted (`scripts/verify_delivery.ps1 -Pr 253`). Folded on feature/0038-grass-shadows.

**0038:T005a (2026-12-11):** 0038:T006's convergence review found that the procedural grass casts no shadows (spec R1; an autonomous cost choice in T003b) and that ADR-0037 section 9's GPU frame time was never measured (no GPU timestamps; T005 measured the whole-frame time). The human answered "Add a fix task" and "Leave it as a gap"; T005a records both and the human's self-demo ("I checked, it works", including a point light on the leaves), adds T005b (grass shadows) before T006, and T006 is pending again. Sole PR [#253](https://github.com/etherhum/aurore-engine/pull/253).

**0038:T005 delivery recovered (2026-12-11):** sole PR#252 reviewed `b1dae92390fa4fd9b09d307f3b8de10dbef7c5e0` MERGED at `d2877882a1940f4d6c3bdc4acb205f95db2a9819` (second parent equals the reviewed head); workflow `CI` run `48822659008` success including `quality-gate`; remote and owned local branch deleted (`scripts/verify_delivery.ps1 -Pr 252`). Folded on feature/0038-grass-shadow-decision.

**0038:T005 local acceptance (2026-12-11):** the real-editor acceptance of the vegetation (plan V-GUI matrix 1-7) on the RX 7900 XTX with validation on: the vegetation scene with cut-out, shadowed plants and grass in the fog, rules placement, sun and wind changes, Play/Pause/Step/Stop among the plants, sculpt/regenerate/paint with byte-identical saves after undo, the editor regression list and the HDR path; whole-frame time 7.315 ms with the vegetation against 6.079 ms without (Debug; no GPU timestamps); log 627 lines, 0 validation/error lines; ledger T005 Evidence. Sole PR [#252](https://github.com/etherhum/aurore-engine/pull/252).

**0038:T004b delivery recovered (2026-12-11):** sole PR#251 reviewed `388ec33cfe964e51d215494be42ff45c4141ce7c` MERGED at `3cb7f6db0ad47501a670358313ffc097c4466230` (second parent equals the reviewed head); workflow `CI` run `48815303018` success including `quality-gate`; remote and owned local branch deleted (`scripts/verify_delivery.ps1 -Pr 251`). Folded on feature/0038-vegetation-proof.

**0038:T004b local acceptance (2026-12-11):** the vegetation content and scene (ADR-0037 section 9): five Poly Haven CC0 plant models with their licence record, seven project materials with merged RGBA foliage textures and the generated `vegetation_scene.json` (14 plant types, about 2,200 plants, 13 trees, the grass) passed the msvc-debug build, `ctest` (1242), Format and Tidy, and the live editor smoke on a temp Sandbox copy (cut-out plants and trees with shadows and the grass under the sky and fog, Play with 61 tree trunk bodies at 8.3 ms mean in Debug, exact Stop restore, clean validation log); human approvals for the downloads, the merged textures and the tree's glTF edit recorded in the ledger T004b. Sole PR [#251](https://github.com/etherhum/aurore-engine/pull/251).

**0038:T004a delivery recovered (2026-12-11):** sole PR#250 reviewed `6b6d9a9441e37afb066fb025e7c3e44af79f2644` MERGED at `c0b45706faee99d0c2ed0d3add270e571ff75b9a` (second parent equals the reviewed head); workflow `CI` run `48787568210` success including `quality-gate`; remote and owned local branch deleted (`scripts/verify_delivery.ps1 -Pr 250`). Folded on feature/0038-vegetation-content.

**0038:T004a local acceptance (2026-12-11):** tree trunk collision in Play (ADR-0037 section 6) passed the msvc-debug build, `ctest` (1236), Format, clang-analysis and Tidy (264 files), and the live editor smoke on a temp Sandbox copy (the character stopped by a pillar tree's trunk at the expected distance and walking through a bush, "Play: 2 tree trunk bodies from the vegetation", exact Stop restore, save/Play/Stop/save byte-identical, clean validation log); ledger T004a Evidence. Sole PR [#250](https://github.com/etherhum/aurore-engine/pull/250).

**0038:T004 delivery recovered (2026-12-11):** sole PR#249 reviewed `0472d6339422480d710cd677a6aea1eed71cc159` MERGED at `30088e2b89a5f9663044d95df9e856d9f39a5843` (second parent equals the reviewed head); workflow `CI` run `48780629785` success including `quality-gate`; remote and owned local branch deleted (`scripts/verify_delivery.ps1 -Pr 249`). Folded on feature/0038-tree-collision.

**0038:T004 local acceptance (2026-12-11):** the vegetation authoring (ADR-0037 sections 4, 5 and 7) passed the msvc-debug build, `ctest` (1230), Format, clang-analysis and Tidy (263 files), and the live editor smoke on a temp Sandbox copy (Create > Vegetation, a plant type from a placed model, Scatter by rules, Add/Erase strokes, undo/redo, a Raise stroke re-snapping the plants on its undo entry, save/load/save byte-identical, Play refusal and exact Stop restore, clean validation log); ledger T004 Evidence. Sole PR [#249](https://github.com/etherhum/aurore-engine/pull/249).

**0038:T003b delivery recovered (2026-12-11):** sole PR#248 reviewed `35dc18de20927738832eb12f95849665ef7b748a` MERGED at `5cd4c7bc7ac652360d7e917f7cae7dc8b6bfa456` (second parent equals the reviewed head); workflow `CI` run `48751945539` success including `quality-gate`; remote and owned local branch deleted (`scripts/verify_delivery.ps1 -Pr 248`). Folded on feature/0038-vegetation-authoring.

**0038:T003a delivery recovered (2026-12-11):** sole PR#247 reviewed `364d33c3a2e3d70cf1c4da1514e64c5d187a29d4` MERGED at `cd86bb12d362deb872720891fa3b41b2a0ed5d0a` (second parent equals the reviewed head); workflow `CI` run `48733092996` success including `quality-gate`; remote and owned local branch deleted (`scripts/verify_delivery.ps1 -Pr 247`). Folded on feature/0038-vegetation-grass.

**0038:T003 delivery recovered (2026-12-10):** sole PR#246 reviewed `8e601606dcedff9a078defe43dcfab2cd9948dd9` MERGED at `3850fe150a603921e92543ca27ff99a132920ccb` (second parent equals the reviewed head); workflow `CI` run `48647063712` success including `quality-gate`; remote and owned local branch deleted (`scripts/verify_delivery.ps1 -Pr 246`). Folded on feature/0038-vegetation-wind.

**0038:T003 local acceptance (2026-12-10):** the GPU culling and indirect drawing of the stored plants (ADR-0037 sections 3 and 8) passed `ctest` (1188), Format, clang-analysis and Tidy, and the live editor smoke with 6000 generated plants (cut-out leaves, shadows, draw-distance fade, clean validation log); ledger T003 Evidence. Sole PR [#246](https://github.com/etherhum/aurore-engine/pull/246).

**0038:T002a delivery recovered (2026-12-10):** sole PR#245 reviewed `b6584932011d0ae36e6dbe2e720534af1c50cc08` MERGED at `1bf5244e18d1d2f5823830d693d583b22301360f` (second parent equals the reviewed head); workflow `CI` run `48637870084` success including `quality-gate`; remote and owned local branch deleted (`scripts/verify_delivery.ps1 -Pr 245`). Folded on feature/0038-vegetation-gpu.

**0038:T002 delivery recovered (2026-12-10):** sole PR#244 reviewed `772073f7910cf1d416c321e2cc482283be84d2b9` MERGED at `dcd79d39d3cdd2fbab200f7bb3309d6ece629a19` (second parent equals the reviewed head); workflow `CI` run `48633381032` success including `quality-gate`; remote and owned local branch deleted (`scripts/verify_delivery.ps1 -Pr 244`). Folded on feature/0038-vegetation-scatter.

**0038:T001 delivery recovered (2026-12-10):** sole PR#243 reviewed `0e324639a91f9791874f427dfd59f37848eaf44d` MERGED at `2808f91a02771c153ea01865a561e57382ad6649` (second parent equals the reviewed head); workflow `CI` run `48605102672` success including `quality-gate`; remote and owned local branch deleted (`scripts/verify_delivery.ps1 -Pr 243`). Folded on feature/0038-vegetation-data.

**0038:T000 delivery recovered (2026-12-09):** sole PR#242 reviewed `643dadc08748b9745eb4d6905235ad264fbfc355` MERGED at `ddc06b2f89d0274740cd8f7979fcb4bf01e9dfe4` (second parent equals the reviewed head); workflow `CI` run `48404493810` success including `quality-gate`; remote and owned local branch deleted (`scripts/verify_delivery.ps1 -Pr 242`). Folded on feature/0038-alpha-foliage.

**0038:T000 local acceptance (2026-12-09):** documentation only; V-DOC consistent and ready, links checked, ADR-0037 reviewed against the answers (ledger T000 Evidence). Sole PR [#242](https://github.com/etherhum/aurore-engine/pull/242).

**0038:T000 decisions (2026-12-09):** the human answered the vegetation decision forms: "Cards + procedural grass", "GPU-driven (Recommended)", "Crysis bending, one shared wind", "Stored instances", "Rules seed + brushes (Recommended)", "Trees + grass bending", "v5 + .veg sidecar (Recommended)", "Small set + measured (Recommended)"; recorded as [ADR-0037](docs/decisions/ADR-0037-vegetation-gpu-driven-foliage.md) (ACCEPTED; amends ADR-0009, ADR-0021 and ADR-0034); T001-T004 re-split into T001, T002, T002a, T003, T003a, T003b, T004, T004a, T004b. M34's status paragraphs archived.

**0037:T005 delivery recovered (2026-12-09):** sole PR#241 reviewed `a8147291adc8dde502e3152f8316edd753d4caf3` MERGED at `f569237f12f69fa976d0dfe9f9b96af113aea338` (second parent equals the reviewed head); workflow `CI` run `48402081354` success including `quality-gate`; remote and owned local branch deleted (`scripts/verify_delivery.ps1 -Pr 241`). M34 and F3701 COMPLETE; folded on feature/0038-vegetation-decision.

Older dated paragraphs (2026-10-06 to 2026-12-09, through M34) are archived verbatim in [docs/history/project-status-2026.md](docs/history/project-status-2026.md).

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

**Only allowed action:** `/next` — finish 0039:T001's publication through its sole PR [#257](https://github.com/etherhum/aurore-engine/pull/257); after its verified delivery, 0040:T000 (workflow v2 texts, human approval gate) starts M39.
