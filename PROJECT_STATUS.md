# Aurore Engine - Project Status

Last updated: 2026-12-06

This dashboard owns the selected execution checkpoint, not a duplicate task
ledger or history. `MILESTONES.md`'s execution index owns milestone closure;
feature `tasks.md` owns task state/evidence. Earlier dashboard history is
preserved in Git and referenced feature/milestone records.

## Execution checkpoint

- Milestone: M32
- Feature: 0035-physical-sky
- Task: 0035:T005
- Phase: publication
- Branch: feature/0035-sky-convergence
- Integration base: 700aad5954c3d2bb6f2495fee03d9ef180e84328
- Checkpoint: HEAD
- Blocked by: none
- Resume: Run `/next`. 0035:T005 is `[v]` (M32's convergence and the DRAFT M33 bundle `0036-volumetric-fog`) in its sole PR#218 on feature/0035-sky-convergence; finish its publication (Ready, current-head CI, exact-head merge, cleanup), then fold T005 `[x]`, M32 COMPLETE and F3501 on the 0036:T000 branch.

**0035:T005 local acceptance (2026-12-06):** documentation only. M32 convergence recorded (R1-R8 against code, spec, plan, tasks and ADR-0033, which gained an "As built" section; DoD as applicable; no stray TODO in the 91 changed files); the human ran the self-demo and confirmed R7 ("I checked, it works"); the DRAFT M33 bundle `.specify/specs/0036-volumetric-fog/` (spec R1-R8, plan, research, tasks T000-T005, T000 the research and human approval gate including the deferred HDR target) and the rollups prepared; M31 dashboard paragraphs archived. Sole PR [#218](https://github.com/etherhum/aurore-engine/pull/218).
**0035:T004 delivery recovered (2026-12-06):** sole PR#217 reviewed `e49fc0ae99a1c745ed03b8729bdaab8a3bc46c45` MERGED at `700aad5954c3d2bb6f2495fee03d9ef180e84328` (second parent equals the reviewed head); workflow `CI` run `47676065628` success including `quality-gate`; remote and owned local branch deleted by the merge (`scripts/verify_delivery.ps1 -Pr 217`). T004 `[x]` folded on the 0035:T005 branch.
**0035:T004 local acceptance (2026-12-06):** the V-GUI matrix on the real editor (RX 7900 XTX, validation on, temp Sandbox copy, driven through computer use): `sky_scene.json` with the sun swept from -80 to -4 degrees and toward the camera (sky, disc, light colour, shadows and ambient changing together, one sky build per change), haze at aerosol 300 and 2000, Undo, save/reload, Play/Stop restoring EV100 exactly, the starter scene's HDR path unchanged, a version 1 starter scene migrated and identical, and the editor regression (pick, gizmo, undo/redo, framing, resize, minimize/restore, import, previews); 615-line log clean through "Editor exiting cleanly"; msvc-debug 1020/1020. No measurement approved or recorded. Sole PR [#217](https://github.com/etherhum/aurore-engine/pull/217).
**0035:T003 delivery recovered (2026-12-06):** sole PR#216 reviewed `a95cbc31224028fecb068d2d554655133f1885d8` MERGED at `bf6b52958a4c252aa9a1834fd9efceb4a32cdbd3` (second parent equals the reviewed head); workflow `CI` run `47673760980` success including `quality-gate`; remote and owned local branch deleted by the merge (`scripts/verify_delivery.ps1 -Pr 216`). T003 `[x]` folded on the 0035:T004 branch, with a clerical correction: the white Viewport cubes noted below were a desktop-wide colour change seen by the screen capture (wallpaper and title-bar pixels shifted the same way), not a rendering defect.
**0035:T003 local acceptance (2026-12-06):** the Scene panel's "Sky and exposure" section (EV100, computed-sky switch, aerosol density, ground albedo) through ImGui-free authoring with clamping and new exposure/sky undo entries sharing the environment drag bracket; the generated `projects/Sandbox/Assets/Scenes/sky_scene.json` (starter layout, computed sky, 100,000 lux sun, no HDR image) reproducible byte for byte; msvc-debug 1020/1020, Format and Tidy; live editor smoke driven through computer use: the sky scene, authoring, undo/redo, save/load and Play/Stop restore, 0 problem lines. Observed outside the task: the flat Viewport tab draws the startup cubes white in both this build and an unchanged main build configured the same way. Sole PR [#216](https://github.com/etherhum/aurore-engine/pull/216).
**0035:T002b delivery recovered (2026-12-06):** sole PR#215 reviewed `c261abf2c4752cda47200c618cf5e9b7cec8e8ef` MERGED at `82f4b50b5e1e7e49c889c0ef08e4f208bbe44464` (second parent equals the reviewed head); workflow `CI` run `47666959732` success including `quality-gate`; remote and owned local branch deleted by the merge (`scripts/verify_delivery.ps1 -Pr 215`). T002b `[x]` folded on the 0035:T003 branch.
**0035:T002b local acceptance (2026-12-06):** the sky environment rebuilt on a sun or settings change from the previous frame's sky view (128 px source cube without the disc, the M22 prefilter chain, the GPU diffuse projection into a storage buffer copied into the record by `Device::bind_environment_diffuse`), replacing the image environment when the scene has a sky; msvc-debug 1011/1011, Format and Tidy; `samples/atmosphere_check` on the RX 7900 XTX with validation on: the GPU projection within 3.05e-6 relative of the CPU oracle, the CPU coefficients restored after unbinding, a bluish sky-lit ambient; live editor smoke driven through computer use: bright neutral ambient at a high sun, warm dim ambient at a low sun, the starter scene unchanged, 0 problem lines; an independent review's findings fixed. Sole PR [#215](https://github.com/etherhum/aurore-engine/pull/215).
**0035:T002a delivery recovered (2026-12-06):** sole PR#214 reviewed `53e75bf06ed90c79a128765eb79195c2a90b94bc` MERGED at `17f3c8cb9050be86656aab2caf2f1671235e49da` (second parent equals the reviewed head); workflow `CI` run `47650912919` success including `quality-gate`; remote and owned local branch deleted by the merge (`scripts/verify_delivery.ps1 -Pr 214`). T002a `[x]` folded on the 0035:T002b branch.
**0035:T002b approval (2026-12-06):** the environment record has no GPU write path, so ADR-0033 section 4's GPU diffuse projection could not reach it; the human chose "GPU copy into the record" (over a synchronous readback and a CPU projection): `Device::bind_environment_diffuse` (ADR-0033 section 2 amendment).
**0035:T002 delivery recovered (2026-12-06):** sole PR#213 reviewed `85d7aff23b6a3baf23b37e21da271e5871ca9a18` MERGED at `2aa0bf8414b60345e8736f9d34f9e2b03232bd8a` (second parent equals the reviewed head); workflow `CI` run `47647712228` success including `quality-gate`; remote and owned local branch deleted by the merge (`scripts/verify_delivery.ps1 -Pr 213`). T002 `[x]` folded on the 0035:T002a branch.
**0035:T002a local acceptance (2026-12-06):** the 32^3 aerial-perspective volume (slices quadratic over 32 km) written every frame with a sky through the compute set, bound at set 0 binding 13 and applied by the lit shader before exposure once a frame has written it (a per-frame record flag, no push-constant change); msvc-debug 999/999, Format and Tidy; `samples/atmosphere_check` on the RX 7900 XTX with validation on: the GPU volume within 5.1e-3 relative of the CPU reference; live editor smoke driven through computer use: progressive haze with distance at high aerosol densities, sunset colours, the starter scene unchanged, 0 problem lines. At courtyard scale Earth aerosol shows no visible haze (noted for T003/T004).
**0035:T001b delivery recovered (2026-12-06):** sole PR#212 reviewed `040b9d87efde565d60c33082d06f4e0a87cca45c` MERGED at `90cf6e601bd74849e0004f6939afdee6c6de96bb` (second parent equals the reviewed head); workflow `CI` run `47637615421` success including `quality-gate`; remote branch deleted, the owned local branch removed during recovery (`scripts/verify_delivery.ps1 -Pr 212`). T001b `[x]` folded on the 0035:T002 branch.
**0035:T002 local acceptance (2026-12-06):** the per-frame 192 x 108 sky-view pass (set 0 lookups read in ComputeShaderReadOnly, output bound at binding 12), the sky background with the sun disc replacing the environment background when the scene has a `sky` (exposure and ACES as before), the sun's transmittance from the camera (CPU, the lookup's march) applied to the uploaded sun colour with the record's sun and camera rows, the editor fed from the scene's `sky` entry; msvc-debug 995/995 after an independent review's fixes (new sky-view mapping, camera, transmittance, coupling, background and binding cases), Format and Tidy (changed units); live editor smoke on the RX 7900 XTX with validation on: a starter-scene copy with a `sky` entry, the sun rotated from high to below the horizon, then the starter scene, the human's observation "All as expected", clean exit with 0 validation lines. Sole PR [#213](https://github.com/etherhum/aurore-engine/pull/213).
**0035:T001a delivery recovered (2026-12-06):** sole PR#211 reviewed `f12685a9412c5b6da70c3a10fe1b78663a451f88` MERGED at `ee86acfe77668980d9f293db22b0e2b7bbc295f3` (second parent equals the reviewed head); workflow `CI` run `47580648394` success including `quality-gate`; branch cleaned up (`scripts/verify_delivery.ps1 -Pr 211`). T001a `[x]` folded on the 0035:T001b branch.
**0035:T001b local acceptance (2026-12-06):** physical light units (lux, candela, cd/m2) with the scene's manual EV100 applied before ACES through `EnvironmentParams::ev100_offset` (no push-constant change), scene format version 2 (`Scene::load` migrates version 1 in memory through a pure tested function: intensities times K = 1.2 * 2^15 and EV100 15) with the `exposure` and `sky` root entries, both repository scenes regenerated as version 2; msvc-debug 986/986, Format and Tidy (changed units); live editor smoke on the RX 7900 XTX with validation on: the version 2 starter scene, a migrated version 1 copy and the course loaded, the human saw no difference ("Both look as before"), clean exit with 0 validation lines; an independent review's findings fixed (EV100 range, stray `sky` key, defaults). Sole PR [#212](https://github.com/etherhum/aurore-engine/pull/212).
**0035:T001 delivery recovered (2026-12-05):** sole PR#210 reviewed `6c452b00fdc6566b529648f5874e2b2006be7625` MERGED at `1d3827da5e80fdf9d8e099c0fc9131db12419252` (second parent equals the reviewed head); workflow `CI` run `47576692622` success including `quality-gate`; branch cleaned up (`scripts/verify_delivery.ps1 -Pr 210`). T001 `[x]` folded on the 0035:T001a branch.
**0035:T001a local acceptance (2026-12-06):** `lighting::AtmosphereParams` (144 B) at set 0 binding 14 (`Device::update_atmosphere`), the CPU reference integrator and the transmittance (256 x 64) and multiple-scattering (32 x 32) passes recorded in-frame by the scene renderer only when the medium changes (none without a sky); msvc-debug 976/976 (22 new cases against analytic limits, frame logic and layouts), Format and Tidy (changed units); `samples/atmosphere_check` on the RX 7900 XTX with validation on: GPU lookups within 1.6e-3 (transmittance) and 5.8e-3 (multiple scattering) relative of the CPU reference over two settings, 0 validation lines; editor and `volume_demo` smokes clean; an independent review's findings fixed. Sole PR [#211](https://github.com/etherhum/aurore-engine/pull/211).

**0035:T000 delivery recovered (2026-12-05):** sole PR#209 reviewed `f5fb3dfefa16bc3dde88bf6bc4fd35e390aedbba` MERGED at `87d2c7885bdfadc9c986f372d3424e6209d70f13` (second parent equals the reviewed head); workflow `CI` run `47573608864` success including `quality-gate`; branch cleaned up (`scripts/verify_delivery.ps1 -Pr 209`). T000 `[x]` folded on the 0035:T001 branch.
**0035:T001 local acceptance (2026-12-05):** the approved RHI capabilities (ADR-0033 section 2): 3D images through `SampledImageDesc::depth`, compute set 1 volume and storage-buffer slots, in-frame `CommandList::bind_compute_resources`, `Device::bind_atmosphere` at set 0 bindings 10-13 with placeholders, the job buffer output, the fakes, 9 new `test_rhi_volumes` cases and the `samples/volume_demo` smoke; msvc-debug 954/954, Format and Tidy (changed units); `volume_demo --frames 300` with validation on (RX 7900 XTX) clean; the editor's HDR environment build re-checked live on the starter scene with a clean log through exit (the human saw the sky in the Renderer view). Sole PR [#210](https://github.com/etherhum/aurore-engine/pull/210).

**0035:T000 local acceptance (2026-12-05):** documentation only. Main re-verified the scene renderer, lit/background/tone-mapping shaders, environment builder and scene entry, light units and the RHI image/compute contracts at main `db825a2` and read Hillaire's (MIT) and Bruneton's (BSD-3) reference repositories through a web-fetch agent; the human answered the decision forms and the design is [ADR-0033](docs/decisions/ADR-0033-physical-sky-atmosphere.md) (ACCEPTED, amends ADR-0009 and ADR-0023): Hillaire 2020 lookup tables on the GPU with RHI additions (3D images, in-frame compute image writes, device-global atmosphere bindings, compute-job buffer output), physical light units with a manual EV100 and scene format version 2 with a look-preserving migration (the conversion rule delegated by the human, resolved as the offered recommendation), a froxel aerial-perspective volume, the environment rebuilt from the sky on change, a `sky` entry with the sun as the first directional light, a new generated sky scene with the starter scene kept on its HDR image, no measurement, the HDR target deferred to M33; T001-T003 re-split into T001, T001a, T001b, T002, T002a, T002b, T003. Sole PR [#209](https://github.com/etherhum/aurore-engine/pull/209).

Older dated paragraphs (2026-10-06 to 2026-12-04, through M28) are archived verbatim in [docs/history/project-status-2026.md](docs/history/project-status-2026.md).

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

**Only allowed action:** `/next` — finish 0035:T005's publication through PR#218 (Ready, current-head CI, exact-head merge, cleanup); only after its verified delivery fold T005 `[x]`, M32 COMPLETE and F3501 on the 0036:T000 branch and select 0036:T000, M33's research and human approval gate.
