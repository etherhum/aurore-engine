# PROJECT_STATUS history (archived 2026-12-03)

Verbatim dated paragraphs moved out of `PROJECT_STATUS.md` (human-approved
audit plan D, 2026-12-03) so the dashboard stays small for agents. Nothing
here is current state: the checkpoint, scope summary and next action live in
`PROJECT_STATUS.md`; task state and evidence stay in the feature ledgers.

## Execution checkpoint history (2026-12-03, M24 and MAINT-0028; archived 2026-12-04 by 0029:T005)

**0026:T005 delivery recovered (2026-12-03):** sole PR#166 reviewed `97c0ee607e37991ae78970c27e294972acb216d1` MERGED at `08387190e0501479cdaff4be923092ee27269947` (second parent equals the reviewed head); workflow `CI` run `47165122905` success including `quality-gate`; branch absent locally and on the remote. T005 is `[x]` and M24 is COMPLETE (F2601/F2602 checked).

**0026:T005 local acceptance (2026-12-03):** M24 is converged (the T005 evidence in the ledger, ADR-0025 "Convergence notes"): R1-R8 map to code, tests (782/782 on msvc-debug) and the T004 live record; no stale caller or scaffold; the DoD is recorded; the frame-cost measurement was skipped by the human (TD-0007 updated). The handoff prepared one DRAFT bundle as documentation only: `.specify/specs/0029-editor-play-stop/` (M26, spec R1-R8, plan, research, tasks T000-T005; T000 is a research and human architecture approval gate, nothing approved).

**0026:T004 delivery recovered (2026-12-03):** sole PR#165 reviewed `101db9285f7d1817aeed8dc23815639e3c78d28d` MERGED at `17db530f0af7dc1756ed9487afe49433709c8fb4` (second parent equals the reviewed head); workflow `CI` run `47163387246` success including `quality-gate`; branch absent locally and on the remote. T004 is `[x]`.

**0026:T004 local acceptance (2026-12-03):** full live matrix V-GUI 1-6 on the RX 7900 XTX with validation on and clean logs: authoring (one-step drag undo, clamp, shape change, fit, motion, removals), outlines and eligibility reasons, duplicate/save/quit/relaunch/load round trip, regression (pick, frame, zoom, orbit, light, material, import, environment drop, gizmo, browser placement, minimize/restore, physics_demo), a 1000-body scene load; the frame-cost measurement was skipped by the human. 782/782 msvc-debug tests. Details: the T004 ledger entry.

**0026:T003a delivery recovered (2026-12-03):** sole PR#164 reviewed `341476380980aebb1beb6fe0f570b7111eebc698` MERGED at `d6a3a7299ec1339a7ca113e8e590a512da0a63bf` (second parent equals the reviewed head); workflow `CI` run `47157270370` success including `quality-gate`; branch absent locally and on the remote. T003a is `[x]`.

**0026:T003a local acceptance (2026-12-03):** collider outlines in the viewport (ImGui draw list, no renderer change): the selected entity always and every collider with the session-only View > Show All Colliders, green when eligible and amber otherwise, pose from the world matrix with the scale ignored. 782/782 msvc-debug tests (8 new geometry/projection/clipping cases), Format clean, and live V-GUI 2 on the RX 7900 XTX with validation on and a clean log (no outline without a collider, fit, rotate, scale ignored, move, load, toggle, outline not pickable). Details: the T003a ledger entry.

**0026:T003 delivery recovered (2026-12-03):** sole PR#162 reviewed `d0c8557ef1563a8df0a58f519b74b5e53264adfd` MERGED at `bef17c951b31409f72ab61e8766db561d1ec899c` (second parent equals the reviewed head); workflow `CI` run `47144768757` success including `quality-gate`; branch absent locally and on the remote. T003 is `[x]`.

**0026:T002a delivery recovered (2026-12-03):** sole PR#161 reviewed `1d03add1ddec7dc5c073df4ae228017fce3d9d76` MERGED at `dd01f18c2a8fb1bc063747d189c9b7226ca0aa55` (second parent equals the reviewed head); workflow `CI` run `47140796655` success with all jobs including `quality-gate`; branch absent locally and on the remote. T002a is `[x]`.

**0026:T003 local acceptance (2026-12-03):** the Inspector gains "Rigid Body" and "Collider" sections, an "Add Component" menu, a shape selector, "Fit to Mesh", Remove buttons and the eligibility reason; every edit is one `PhysicsEdit` undo step (a drag is one). 774/774 msvc-debug tests (14 new), Format clean, and live editor scenarios V-GUI 1, 3 and 4 on the RX 7900 XTX with validation on and clean logs. No overlay yet (T003a). Details: the T003 ledger entry.

**0026:T002 delivery recovered (2026-12-03):** sole PR#152 reviewed `64ebb397db0d5e329fbb9aba1ada6d105f486ca5` MERGED at `a37e8bc5b031937b6e7e7c3803d75df0c7ad197c` (second parent equals the reviewed head); workflow `CI` run `47095407549` (event pull_request, reviewed head) success with all 11 jobs including `quality-gate`; branch `feature/0026-physics-data-model` absent locally and on the remote. T002 is `[x]`.

**0026:T002a local acceptance (2026-12-03):** the ADR-0025 scene format is implemented: `"RigidBody"` and `"Collider"` are the sixth and seventh component-registry entries with a tolerant loader (one warning, the entity loads without the component), exact floats and scene version 1; Duplicate, delete-undo and redo keep them through the existing snapshots (the test that pinned the opposite is replaced). 760/760 msvc-debug tests (11 new cases, including a scene file loaded through `Scene::load` that drives `PhysicsSync` to the expected bodies and falling objects), Format clean, `clang-asan` affected cases 126/126, and a real editor Load/Save/Load of a hand-written physics scene on the RX 7900 XTX with validation on (one expected warning for the malformed collider, values preserved exactly, clean exit). No Inspector or overlay yet (T003, T003a). Details: the T002a ledger entry.

**0026:T001 delivery recovered (2026-12-03):** sole PR#151 reviewed `020f3d6c92ce33c29d1815f515137dde948f4e8a` MERGED at `c33a2bb082f3e8a60130ef3151f6f5cc3d91aa6b` (second parent equals the reviewed head); workflow `CI` run `47093134431` (event pull_request, reviewed head) success with `change-scope`, `project-state` and `quality-gate` success (engine jobs skipped, documentation-only); branch `feature/0026-collision-authoring-research` absent locally and on the remote. T001 is `[x]`.

**0026:T002 local acceptance (2026-12-03):** the ADR-0025 physics data model is implemented: `physics::Shape`/`BodyDesc{ shape, shape_offset }` with the Jolt translated shape, `ecs::Collider{ center, shape }` replacing `BoxCollider`/`SphereCollider`, `aurore::scene` `classify_physics_body` with seven reasons and messages, and `PhysicsSync` delegating to it. 749/749 msvc-debug tests (8 new cases: eligibility, shape offset in the backend, collider centre in the sync), Format clean, `clang-asan` physics tests 39/39, `physics_demo` launched on the RX 7900 XTX with validation on for 12 s with a clean log. No serialization, Inspector or overlay yet (T002a, T003, T003a). Details and commands: the T002 ledger entry.

**0026:T000 delivery recovered (2026-12-03):** sole PR#150 reviewed `81bc0f4d2eebc0bcdcd4bfbe7d71a3506440fb93` MERGED at `91aabedb8a72d28c60a7a43221283ffb7cd3d658` (second parent equals the reviewed head); workflow `CI` run `47074414535` (event pull_request, reviewed head) success; branch `chore/playable-character-priority` absent locally and on the remote. T000 is `[x]`.

**0026:T001 local acceptance (2026-12-03):** documentation only. Main re-verified the source and two read-only scouts read the Unity 6000.6, Unreal 5.9, Godot 4.7 and Jolt 5.6.0 references (research.md "T001 research record"); five decisions were put to the human and the exact answers are in the T001 ledger receipt. [ADR-0025](docs/decisions/ADR-0025-collision-authoring.md) is ACCEPTED: one `ecs::Collider{ center, physics::Shape }` (box, sphere; capsule with M28) replacing `BoxCollider`/`SphereCollider`, `BodyDesc{ shape, shape_offset }`, scene entries `RigidBody` and `Collider` at schema version 1 with a tolerant loader (an older binary drops them on re-save), Duplicate keeps them, the ADR-0013 eligibility rule kept with one shared classifier in `engine/scene`, the Inspector sections with one `PhysicsEdit` history entry and a mesh-bounds fit on Add, and an ImGui outline overlay (selected always plus a session-only "Show all colliders"). Decision 1 was answered twice in free text ("Chose the best for long term even at high costs"; "I meant just chose the solution that could be used by a AAA engine unreal rockstar etc style"); Main resolved it as the merged component and recorded it as Main's resolution, not a human selection, with the AAA multi-shape body left as a separately approved next step. No code changed; validation is V-DOC.

**0028:T000 delivery recovered (2026-12-03):** sole PR#149 reviewed `901ca58dec0093e6af94a2fbe84f34ef477b9f37` MERGED at `a92e5b13a2f40fc6ec80fe4fd83a078983759b0a` (second parent equals the reviewed head); full run `46667377455` (event pull_request, reviewed head) all 11 jobs success including `quality-gate`; branch `feature/0028-environment-import` absent locally and on the remote. T000 is `[x]`, MAINT-0028 is COMPLETE and KI-0020 is resolved.

**0026:T000 local acceptance (2026-12-03):** on the human's priority ("Alright, i think the priority for now should be to have this playable character and do the rest after") the roadmap order is amended by ADR-0024: the playable-character block M24 (collision authoring), M26 (editor Play/Stop), M27 (input), M28 (character controller), M29 (camera) and M30 (the walking skeleton) comes first, M31 (polish) after, and M23 (spotlights) and M25 (reference-scene capstone) are deferred to after M30 with their scope unchanged. ROADMAP, MILESTONES (M24 IN_PROGRESS, M26-M31 reserved), FEATURES, the architecture overview and ADR-0016's header were updated, the 0025 bundle carries a deferral note, and the real 0026 bundle (spec R1-R8, plan with the T001 decision packet, research with the physics/input/camera/play-mode facts of main `a92e5b1`, tasks T000-T005) was prepared. No design is approved and no engine or editor code changed.

## Execution checkpoint history (2026-10-16 to 2026-12-01)

**0024:T007 delivery recovered (2026-12-01):** sole PR#148 reviewed `fba696888e1f5f9630b5e088c4f7644ae852db15` MERGED at `af92802cea6a2a3d3ebde7cbb2be6aa54d291456` (second parent equals the reviewed head); full run `46658491891` (event pull_request, reviewed head) all 11 jobs success including `quality-gate`; branch `feature/0024-convergence` absent locally and on the remote. T007 is `[x]`, M22 is COMPLETE and F2401/F2402 are checked.

**0028:T000 local acceptance (2026-12-01):** File > Import Environment... is implemented and verified: `editor::import_environment` (copy to `Assets/Environments/`, registration through the unchanged `import_project_environment`, rollback on failure, no scene or history effect), the menu command and its wiring; 741/741 msvc-debug tests (8 new import cases and the menu cases), Format clean, the real editor with validation on (a good outside file copied and registered, an in-project file registered in place with a stable id, a duplicate outside import refused, three bad files refused with nothing written, the new assets listed in the Assets window and the Scene combo at once, assigned, saved, relaunched and reloaded) with clean logs apart from the deliberate refusals; an independent review's P2/P3 findings fixed. KI-0020 is RESOLVED. MAINT-0028 closes when PR#149 is verified MERGED.

**0024:T006 delivery recovered (2026-12-01):** sole PR#147 reviewed `225ecb2eae0a044c65828ef2db46b72cc12ac3e6` MERGED at `646db0404c312a8002b086ec9a21e1c4a46f325f` (second parent equals the reviewed head); documentary run `46630587453` (event pull_request, reviewed head) succeeded including `quality-gate`; branch `feature/0024-skylight-acceptance` absent locally and on the remote. T006 is `[x]` in the ledger.

**0024:T007 local acceptance (2026-12-01):** M22 is converged (ADR-0023 "Convergence notes", the T007 evidence in the ledger): all of R1-R9 map to code and tests (733/733 on msvc-debug), the live record of T006 and the measurements in `docs/performance/environment-baseline.md`; the DoD is recorded; the review found stale comments and docs (fixed), latent items (TD-0011) and the import gap (KI-0020, scheduled by the human as MAINT-0028 before M23). The handoff prepared two DRAFT bundles as documentation only: `.specify/specs/0025-spotlights/` (M23, first task a research and human architecture approval gate, nothing approved, depends on MAINT-0028) and `.specify/specs/0028-environment-import/` (one task). Human demo: see the T007 evidence. M22 closes when PR#148 is verified MERGED.

**0024:T005 delivery recovered (2026-12-01):** sole PR#146 reviewed `a26c3769c9c4d2898e81b64f4cca53bd30c34696` MERGED at `e6e3cde4bc33ed80003e65cc91adbb43e05b4637` (second parent equals the reviewed head); full run `46438604327` (event pull_request, reviewed head) all 11 jobs success after a re-run of the failed `clang-tidy` and `clang-asan` jobs (runner communication loss, no failing step); branch `feature/0024-visible-environment` absent locally and on the remote. T005 is `[x]` in the ledger.

**0024:T006 local acceptance (2026-12-01):** the real-editor HDR skylight acceptance is recorded in the task ledger: 733/733 tests; V-GUI 1-6 on the RX 7900 XTX with validation on (the load and bad-file diagnostics, diffuse lighting from an environment with the sun off and its yaw and intensity, mirror and rough metals and dielectrics, a saved scene reloading the same environment after a relaunch, the Renderer-only background that deselects when clicked, undo, picking, gizmo, duplicate, placement, Import Mesh, resize and minimize/restore, the lit samples) with clean logs apart from the deliberate diagnostics; measurements in `docs/performance/environment-baseline.md` (about 0.001 ms per lit frame and +4.25 MiB GPU for an environment, a flat allocator total over 60 environment switches and 20 minimize/restore cycles, no texture or material slot used). The human waived the thumbnail-cost timing and the repeat of the GPU-versus-reference comparison, and sent KI-0020 (no editor command registers a new `.hdr`) to T007. No product code changed in this task.

**0024:T004 delivery recovered (2026-11-30):** sole PR#145 reviewed `e56eff4ee00dc32a6fc58096384ada63288b138b` MERGED at `56df5b10533871845a60113db1d21a0a642b37df` (second parent equals the reviewed head); full run `46421971670` (event pull_request, reviewed head) success; branch `feature/0024-environment-authoring` absent locally and on the remote. T004 is `[x]` in the ledger.

**0024:T005 local acceptance (2026-11-30):** the optional visible environment is implemented and verified (ADR-0023 "As built by 0024:T005"): a full-screen background pipeline drawn first by `SceneRenderer::draw` when `EnvironmentFrame::background` is set, in the Renderer tab only (`editor::background_for_view`), with the scene's yaw and intensity, the shared ACES (`shaders/tone_mapping.slang`, the lit shader's SPIR-V byte-identical), no depth test or write and the null entity id so a click on it deselects; a preview never creates, binds, uploads or draws it. msvc-debug 733/733 cases (new: the ray basis, the draw order and gating, the slot budget, the shader reflection and the view gate), Format clean, the real editor with validation on (checkbox off/on, yaw 0/180, pick, Viewport tab flat, resize, minimize/restore) with clean logs after two defects found live and fixed (a `DrawParameters` validation error and an id the pick rule refused) and an independent-review P1 fixed (the sky also drew in the Viewport tab). The clang sanitizer and Tidy presets were not run locally (see the task's Evidence) and run in the full protected CI.

**0024:T004 local acceptance (2026-11-30):** the scene environment is authored and persisted (ADR-0023 "As built by 0024:T004", ADR-0009 amendment): `scene::EnvironmentSettings` held by `Scene` and saved as the optional root key `environment` (version 1, a malformed value cleared with one warning, an unresolved asset kept and re-saved), the `EnvironmentEdit` history entry (one undo step per edit, drags coalesced), `EnvironmentState` (resolve, GPU build on assignment, load and undo/redo, one warning per failed asset), the Scene window's Environment section and the viewport drop. msvc-debug 728/728 (18 new cases), clang-asan on the environment, scene and editor cases, Format and clang-tidy clean, and live on the RX 7900 XTX with validation on: assign, typed intensity and yaw, three undo and three redo steps, Save, relaunch and Load restoring the same lighting, a stale asset id kept with one warning per load and re-saved, and a drop from the Assets window. An independent review found no P0/P1 (the P3 items fixed or recorded). No background pass or exposure control (T005). PR#145 is the sole owned PR; T004 is `[v]` awaiting delivery.

**0024:T003a delivery recovered (2026-11-30):** sole PR#144 reviewed `1949a07a6926027c65ce3cfb952525a82878a7b0` MERGED at `278434ab528cf3c2accd27fe7df0b360a4c8c69f` (second parent equals the reviewed head); full run `46399830321` (event pull_request, reviewed head) all 11 jobs success including `quality-gate`, no re-run; a draft-event run `46399770124` on the same head was skipped; branch `feature/0024-environment-shader` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). The first run `46397061320` on the earlier head failed in the five clang jobs (`FrameInput::environment` without a default initializer under `-Wmissing-designated-field-initializers`), was fixed on a draft head and re-run. Observed completion is folded on this ordinary 0024:T004 branch.

**0024:T003a local acceptance (2026-11-30):** the lit shader and the renderer inputs are implemented and verified (ADR-0023 "As built by 0024:T003a"): `textured_mesh.frag.slang` lights with the device-global environment (diffuse SH, prefiltered specular with the split-sum lookup, occlusion on both terms) only when `has_environment`, `FrameInput::environment` and `upload_environment` bind and upload it every frame (the null pair and a zeroed record when there is none), the preview renderer never writes it. msvc-debug 710/710 (7 new cases), clang-asan on the environment cases, Format and clang-tidy clean, the four lit samples run clean on the RX 7900 XTX with validation on, and live editor captures through a throwaway harness patch show a diffuse object, smooth and rough dielectrics and metals lit by the sky and changing with intensity and yaw, previews unchanged, and the no-environment view pixel-identical to before the change. An independent review found no P0/P1 (one P3 fixed). The authoring workflow is 0024:T004, so the live matrix was driven by environment variables in an uncommitted patch. PR#144 is the sole owned PR; T003a is `[v]` awaiting delivery.

**0024:T003 delivery recovered (2026-11-30):** sole PR#143 reviewed `e29800ebab4d681cf1eee9992b12b3861aabaec9` MERGED at `69a01272016a4dc6c42deed4a12c6e147f06870c` (second parent equals the reviewed head); full run `46387551907` (event pull_request, reviewed head) all 11 jobs success including `quality-gate` on attempt 2 (attempt 1's `clang-ubsan` failed at a `textured_mesh_demo.exe` link on a Windows file lock, a runner flake, and only the failed jobs were re-run on the same head; a draft-event run `46387494557` on the same head was skipped); branch `feature/0024-environment-build` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0024:T003a branch.

**0024:T003 local acceptance (2026-11-30):** the GPU environment build is implemented and verified (ADR-0023 "As built by 0024:T003"): `lighting::environment` (half conversion, equirect mapping, diffuse SH, `EnvironmentParams`, RAII `EnvironmentMap`), `scene_renderer::EnvironmentBuilder` with four compute shaders (equirect to cube, 2 x 2 downsample, GGX prefilter with 512 samples, BRDF lookup with 1024), a CPU reference in `tests/`, TD-0010 (no disk cache). msvc-debug 703/703 (26 new cases), clang-asan on the new cases, Format and clang-tidy clean, and on the RX 7900 XTX with validation on the GPU chain and lookup matched the CPU reference within 0.3% (stated tolerances held) on a generated and on the Poly Haven environment, with clean lifecycle rounds (bind, minimize, resize, destroy-while-bound). Measured in Debug: 15 blocking jobs in 6 to 7 ms (9.5 ms with the lookup), about 54 ms of CPU projection. An independent review found no P0-P2 (P3 items fixed or recorded). Nothing is bound or drawn yet (T003a). PR#143 was the sole owned PR (delivered, see above).

**0024:T002 local acceptance (2026-11-28):** the environment asset kind is implemented and verified (ADR-0023 "As built by 0024:T002"): `AssetKind::Environment`, `decode_hdr_image` over stb's float loader with its own header and RLE validation (stb zero-fills truncated data silently) and a cause for every refusal of section 1, the 65504 clamp helper, one resident float environment, `import_project_environment`, the browser's fourth kind with a CPU-tone-mapped thumbnail and the committed Poly Haven `kloppenheim_06_puresky_1k.hdr` with its CC0 record. msvc-debug and clang-asan 677/677 (16 new cases), Format and clang-tidy clean, and live V-GUI scenario 1 on the real editor with validation on (the sample lists with its sky thumbnail, a truncated file shows the red placeholder with exactly one diagnostic, clean exit). An independent review found no P0/P1 (one P2, a NUL byte in a header line, and the P3 items fixed). Flagged for the human: widths of 8 or more must be new-style RLE, no editor menu imports an environment yet, and an environment drop is accepted but only reports that T004 wires it. PR#142 is the sole owned PR; T002 is `[v]` awaiting delivery.

**0024:T001a delivery recovered (2026-11-28):** sole PR#141 reviewed `8b39f3eada319e49eaeafcdef320d5a46bfad4e5` MERGED at `59531b55414a7c248103a4af2530cd7b4df9cf03` (second parent equals the reviewed head); full run `46168272940` (event pull_request, reviewed head) all 11 jobs success including `quality-gate` on attempt 2 (attempt 1's `clang-asan` failed at a `pbr_demo.exe` link on a Windows file lock, a runner flake, and only the failed jobs were re-run on the same head; a draft-event run `46168259208` on the same head was skipped); branch `feature/0024-compute-rhi` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0024:T002 branch.

**0024:T001a local acceptance (2026-11-28):** the compute side of the RHI is implemented and verified (ADR-0023 "As built by 0024:T001a"): a blocking `Device::run_compute_job` over a dedicated second descriptor set (no new device feature), `CommandList::transition_image` with a subresource range, `ResourceState::ComputeShaderReadOnly`, the shared `compute_job_desc_error`, every compute pipeline layout now {set 0, set 1}. msvc-debug and clang-asan 661/661 (7 new CPU cases), Format and clang-tidy clean, a throwaway real-GPU harness with validation on (27 of 27 checks: pattern, two downsample jobs through the 2D-array slot, cube-slot samples, a 400-job soak, refusals, a throwing callback, nested job/frame refusal; every texel read back equals the analytic value, validation silent) and `lighting_demo` plus the editor run clean. An independent review found no P0/P1 (one P2 and four P3 fixed). A narrowing is flagged for the human in the ADR: a job slot covers every layer of its image and a chain is one job per level. PR#141 is the sole owned PR; T001a is `[v]` awaiting delivery.

**0024:T001 delivery recovered (2026-11-28):** sole PR#140 reviewed `0763921a0f832b68090585dde51bc7e54d7df94c` MERGED at `40246659aab9ddb6e1d075cbba98fec7fac57af4` (second parent equals the reviewed head); full run `46160436819` (event pull_request, reviewed head) all 11 jobs success including `quality-gate` (a draft-event run `46160426663` on the same head was skipped); branch `feature/0024-sampled-image-rhi` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0024:T001a branch.

**0024:T001 local acceptance (2026-11-28):** the sampled-image RHI path is implemented and verified (ADR-0023 "As built by 0024:T001"): `Format::R16G16B16A16_SFLOAT`, `Device::create_sampled_image` (cube/array/2D, mips, per-mip views, no bindless slot), `bind_environment`/`update_environment`, set-0 bindings 7-9 with 1 x 1 placeholders and a zeroed 176 B params buffer, a clamp-to-edge environment sampler and a frame-safe queued binding. msvc-debug and clang-asan 654/654 (14 new CPU cases), Format and clang-tidy clean on the changed files, and a throwaway real-GPU smoke (a shader reading bindings 7-9 and probes read back: 448 PASS, 0 failures, a 400-frame bind/destroy soak, clean Vulkan validation) plus the five samples and the editor run clean. An independent review (0 P0/P1, 3 P2, all dispositioned) is recorded in the T001 ledger entry. PR#140 is the sole owned draft; T001 stays `[v]` until it is verified MERGED. Evidence: the 0024 tasks ledger (T001).

**0024:T000 delivery recovered (2026-11-28):** sole PR#139 reviewed `b943854a86ec8757f5f60d88b841b9576377fbc4` MERGED at `1f9aab3ce66901065728bdf8ef735432683e2061` (second parent equals the reviewed head); documentary run `46156159264` (event pull_request, reviewed head) project-state, change-scope and quality-gate success with clang-format, matrix.preset and clang-tidy skipped as non-applicable to a documentation-only delta (a draft-event run `46156149488` on the same head was skipped); branch `feature/0024-hdr-skylight-design` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0024:T001 branch.

**0024:T000 local acceptance (2026-11-28):** the HDR skylight architecture is decided and recorded (documentation only; nothing was built or run): a decision packet over ten areas with the facts re-verified on main `2c6ac94` by two read-only scouts, the human's eleven answers in two forms (ten selected the recommendation; D3 selected GPU compute against it and its consequence, the compute-side RHI and a blocking one-shot job, was put to the human as D3b/D3c), [ADR-0023](docs/decisions/ADR-0023-hdr-skylight.md) with dated amendments in ADR-0003, ADR-0009, ADR-0019, ADR-0020 and ADR-0022, the receipt, the T001/T001a and T003/T003a re-split, and an independent review (2 P1, 6 P2, 6 P3, all fixed). V-DOC: 49 and 56 fixtures, the checker consistent and ready, no broken local links. PR#139 is the sole owned draft; T000 stays `[v]` until it is verified MERGED. Evidence: the 0024 tasks ledger (T000 and the receipt).

**0023:T006 delivery recovered (2026-11-28):** sole PR#138 reviewed `591029cd2eaa36290ccff4a3d18a47914acfacb9` MERGED at `2c6ac946eeccd4f188dcf075db4a6a76c92a385a` (second parent equals the reviewed head); full run `42608656024` (event pull_request, reviewed head) all 11 jobs success including `quality-gate` (a draft-event run `42608602252` on the same head was skipped); branch `feature/0023-m21-convergence` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). M21 is COMPLETE (F2301/F2302 checked); observed completion is folded on this ordinary 0024:T000 branch.

**0023:T002 delivery recovered (2026-11-06):** sole PR#133 reviewed `01d7b03f1068b15a452c0b5c6925e055f2df3bc9` MERGED at `a73df1a416070b4fdc432a5a0274008fb8e35b19` (second parent equals the reviewed head); full run `42227343678` (event pull_request, reviewed head) all 11 jobs success including `quality-gate` (a draft-event run `42227337389` on the same head was skipped); branch `feature/0023-preview-loading` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0023:T003 branch.

**0023:T005a delivery recovered (2026-11-09):** sole PR#137 reviewed `10ee5ddacea7652e4efde5a69e6aec9511344ee3` MERGED at `9ca0972da7a5380bc4bedfd01c93ce9b67420aa3` (second parent equals the reviewed head); full run `42604058913` (event pull_request, reviewed head) all 11 jobs success including `quality-gate` (two earlier runs on the same head, `42600694681` and `42603822847`, were cancelled by later pull_request events of the same PR through the workflow's concurrency group; draft-event runs were skipped); branch `feature/0023-preview-slot-reserve` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0023:T006 branch.

**0023:T006 local acceptance (2026-11-09):** the M21 convergence is recorded (an independent reviewer plus four scouts: no P0/P1, two P2 and P3 items): the `AssetPreview` policy is extracted into the device-free `PreviewState` with 10 new CPU cases (the human's choice), the reserve of T005a answers the budget finding, four P3 defects are fixed in code (table row height, UTF-8 pane path, the hover exception only for the asset payload, the in-air drop distance captured with the frame), stale documents are corrected, the remaining latent items are TD-0009, and the documentation-only M22 bundle `.specify/specs/0024-hdr-skylight/` (spec, plan, research, tasks T000-T007) is prepared with nothing approved. msvc-debug 640/640, clang-format, a live editor run with validation on and the four lit samples are clean; the DoD record and the human demo are in the T006 ledger entry. PR#138 was the sole owned draft; it is MERGED and M21 is COMPLETE (see the 0023:T006 delivery paragraph above).

**0023:T005 delivery recovered (2026-11-09):** sole PR#136 reviewed `dd7d9a972607ba87c233c1e9a57ecc3759cfda29` MERGED at `42f1c75a75453ffb15d7ec3ab94bba6accb40d68` (second parent equals the reviewed head); run `42596970967` (event pull_request, reviewed head) change-scope, project-state and quality-gate success with clang-format, matrix.preset and clang-tidy skipped as non-applicable to a documentation-only delta (a draft-event run `42596962394` on the same head was skipped); branch `feature/0023-live-acceptance` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0023:T005a branch.

**0023:T005a local acceptance (2026-11-09):** the preview slot reserve is implemented (msvc-debug 630/630 including the new boundary cases, clang-format, clang-tidy on the changed engine files, and the live cap scenarios on the real editor with validation on: a 246-material scene keeps 8 free material slots while the previews of 54 other materials are refused with one warning each and no device `[critical]` line, a 300-material scene's previews no longer add device `[critical]` lines, the Sandbox previews are unchanged and the four lit samples run clean). It answers the M21 convergence finding F2 after the human's decision on 2026-11-09 (a reserve, design approved: two additive `Device` free-slot queries, reserve 32 texture and 8 material slots). The convergence record (T006) follows. PR#137 is the sole owned draft; the ledger records the evidence.

**0023:T004 delivery recovered (2026-11-09):** sole PR#135 reviewed `5f59e552de7b0d0c07097bf140394b7870034744` MERGED at `4ea3b01b48ca2071c64b8b48af9aa394db601ed9` (second parent equals the reviewed head); full run `42257507726` (event pull_request, reviewed head) all 11 jobs success including `quality-gate` (a draft-event run `42257495509` on the same head was skipped); branch `feature/0023-drag-drop-placement` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0023:T005 branch.

**0023:T005 local acceptance (2026-11-09):** the live matrix ran on the real editor (RX 7900 XTX, validation on, 100% display scale) with no product code change: browse and search over the Sandbox, an empty, a textures-only and a 1440-asset project; previews with the scene image identical in 0 of 800,000 compared pixels with and without preview activity; placement in both tabs and persistence; picking, framing, gizmos, duplicate, undo/redo, orbit/pan/zoom, import, material authoring, lights and shadows, resize and three minimize/restore cycles per tab; the four lit samples; sweeps past the 256-entry cache and a deliberate 256-material cap hit with one warning per asset and no crash. The measurements are recorded in `docs/performance/asset-browser-baseline.md`. Display scale beyond 100% and an isolated per-asset preview cost (an indicative per-preview-frame figure instead) were accepted as not exercised by the human on 2026-11-09; an independent review of the record found and had fixed 2 P0 and 5 P1 claims. PR#136 is the sole owned draft; the ledger records the evidence.

**0023:T003 delivery recovered (2026-11-06):** sole PR#134 reviewed `e18fe7c0f418cf3ca08a98e12b5b45107d851650` MERGED at `c3e6d61731cc44b91c7e89a7238b7d34c84fbbbd` (second parent equals the reviewed head); full run `42236937057` (event pull_request, reviewed head) all 11 jobs success including `quality-gate` (a draft-event run `42236922478` on the same head was skipped); branch `feature/0023-preview-renderer` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0023:T004 branch.

**0023:T004 local acceptance (2026-11-06):** the drag/drop placement is implemented (msvc-debug 628/628 with 13 new cases in `tests/test_editor_placement.cpp`, clang-format applied, clang-tidy on the changed translation units without a blocking-category finding, an independent review with no P0/P1 whose P2 and P3 are fixed, and the live V-GUI scenarios 3 and 4 on the real editor with validation on: hover marker and placement at the rule's position in both tabs, undo/redo, the orbit-distance branch, a material dropped on an entity and refused on the background, a texture not accepted, the Hierarchy reparent unchanged, a missing source placing nothing with one error, and save/quit/relaunch/load reproducing the placements, every run ending with a clean shutdown and no Vulkan validation message). No RHI, engine, shader, sidecar, scene-schema or dependency change. V-GUI 5 and 6 (the full regression matrix and the measurements) belong to T005. PR#135 is the sole owned draft; the ledger records the evidence.

**0023:T003 local acceptance (2026-11-06):** the preview renderer, thumbnail cache and the previews of the Assets window are implemented (msvc-debug and clang-asan 615/615 with 40 new cases, clang-format and clang-tidy clean on the changed translation units, the three lit samples clean on real validation-enabled hardware, an independent review with no P0/P1 whose P2 is fixed, and the live V-GUI 2 and 5 scenarios on the real editor with validation on: rendered thumbnails and the preview pane for materials, meshes and textures, invalidation on a material edit, a 303-asset project scrolled past the 256-entry cache, red placeholders with one warning each for broken assets and their retry after Refresh, three minimize/restore cycles and resizes, clean shutdown logs). No RHI, sidecar, scene-schema or dependency change (ADR-0022 "As built by 0023:T003"). Drag/drop placement is T004; the measurements are T005. Evidence: the 0023 tasks ledger (T003).

**0023:T001 delivery recovered (2026-11-06):** sole PR#132 reviewed `37dfc5ca4fea166a102cd20986f82c07e0d39690` MERGED at `06710f8d7c409d500cf3b1382b9ae67d81eb4ffd` (second parent equals the reviewed head); full run `42220698815` (event pull_request, reviewed head) all 11 jobs success including `quality-gate` (a draft-event run `42220681725` on the same head was skipped); branch `feature/0023-browser-panel` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0023:T002 branch.

**0023:T002 local acceptance (2026-11-06):** `AssetManager::begin_preview()`/`begin_preview_frame()`, the move-only `PreviewScope` (`texture`, `material`, `mesh`; Ready/Deferred/Failed) and the shared `load_texture`/`load_model`/`load_material` helpers of the resident resolve paths are implemented (msvc-debug and clang-asan 575/575 with 15 new cases, clang-format and clang-tidy clean on the changed translation units, an independent review with no P0-P2, and a throwaway real-GPU smoke on the RX 7900 XTX with validation on: 3000 frames of one transient asset load each, 3661 transient texture creations through the 1024-slot table, nothing left resident, no warning or validation message, clean teardown). No RHI, sidecar, scene, renderer or editor change; the cap accounting during the deferral stays the device's (ADR-0022 "As built by 0023:T002"). The thumbnail renderer that uses the scope is T003. Evidence: the 0023 tasks ledger (T002).

**0023:T000 delivery recovered (2026-11-06):** sole PR#131 reviewed `2532d0cd626eba478778840f4bb2ef1e8b8380bb` MERGED at `3c19ef1c392fb246a939959f02e7a12a51951159` (second parent equals the reviewed head); run `42209915582` (event pull_request, reviewed head) change-scope, project-state and quality-gate success with clang-tidy, matrix.preset and clang-format skipped as non-applicable to a documentation-only delta (a draft-event run `42209903382` on the same head was skipped); branch `feature/0023-browser-architecture` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0023:T001 branch.

**0023:T001 local acceptance (2026-11-06):** `AssetCatalog::revision()`, the cached path-sorted `entries()` and `replace`, `AssetManager::rescan_project()` (never throws, keeps the old catalog on failure, keeps everything resident), the ImGui-free `editor/asset_browser.*` (file-stem names, ASCII case-insensitive AND-token path search, kind filter, selection cleared when its id leaves the catalog) and the "Assets" panel with its bottom dock strip and View > Assets toggle are implemented (msvc-debug 560/560 with 11 new cases plus the extended menu cases, Format 259 files, clang-tidy exit 0 on the changed translation units, an independent review with no P0-P2 whose P3 is fixed, and the live V-GUI scenario 1 on the real editor with validation on: the 23-asset Sandbox copy, search and kind filters, selection, an externally added asset appearing after Refresh, View > Assets hide/show, a generated 600-asset project, an empty and a textures-only project, an existing `imgui.ini` leaving the window floating, clean logs). No previews and no placement yet (T003, T004). Evidence: the 0023 tasks ledger (T001).

**0023:T000 local acceptance (2026-11-06):** documentation only, nothing built or run. Research by Main and four read-only scouts (assets/editor source, renderer/RHI source, Unity/Unreal/Godot references, ImGui/Vulkan/GLM references; URLs and access date in the 0023 research file, with the corrections to the 2026-11-05 facts) and a decision packet of seven grouped areas were presented; the human answered seven grouped questions and two clarifications: the recommended option for preview rendering (a second preview-only `SceneRenderer` with a fixed light rig selected by an instance flag, no RHI change), transient preview loads, the in-memory 256-entry thumbnail LRU (disk cache deferred, TD-0008), the ground-plane-else-orbit-distance placement at the scene root, the `AURORE_ASSET` payload with mesh and material-on-entity drops and the bottom Assets dock with the T002/T003 swap; the catalog answer first selected names/tags in sidecars and, after the plain-language explanation of what Unity, Unreal and Godot do, was revised to the recommended editor model with an additive catalog revision/cached view/rescan and no sidecar change. ADR-0022 (with additive amendments in ADR-0019/0020/0021), the 0023 spec/plan/tasks/research, KI-0010, TD-0008 and the rollups are updated. Evidence: the 0023 tasks ledger (T000 and the receipt).

**0022:T007 delivery recovered (2026-11-06):** sole PR#130 reviewed `a4a552cf2e88890c76345964b7166e925294f32d` MERGED at `7516dc4fffd40b69042b36256dec528e85eec473` (second parent equals the reviewed head); full run `42062427167` (event pull_request, reviewed head) all 11 jobs success including `quality-gate` (a draft-event run `42062378136` on the same head was skipped); branch `feature/0022-m20-convergence` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). M20 is COMPLETE and F2201-F2203 are checked.

**0022:T007 local acceptance (2026-11-05):** an independent convergence review of M20 (code vs spec vs plan vs tasks vs ADR vs DoD) found no P0/P1 and three P2, fixed here with evidence: undoing an edit on an unresolvable texture slot no longer clears the history (regression tests), base-colour alpha no longer reaches the viewport target (live check with alpha 40/255 in both tabs), and a throwing `create_texture_image` no longer leaks its Vulkan objects (scope guard); stale comments, ADR-0020/0021 text, KI-0004/0008/0009/0010/0018/0019, TD-0005 and TD-0007 corrected; the P3 items are recorded and accepted. msvc-debug and clang-asan 549/549, Format 254 files, clang-tidy exit 0 on the changed translation units. DoD for M20: met, benchmark duty partial by design (Debug, throwaway patch, TD-0007). The real M21 bundle `.specify/specs/0023-asset-browser-placement/` (spec, plan, research, tasks T000-T006; DRAFT, nothing approved, T000 is research plus the human architecture approval) is prepared. Evidence: the 0022 tasks ledger (T007).

**0022:T006 delivery recovered (2026-11-05):** sole PR#129 reviewed `2fac7f6e40a079de3098a311a6f674894444f0ee` MERGED at `7821a61a8af9df53ac63fd173e6470fa9333ffdb` (second parent equals the reviewed head); run `42029286955` (event pull_request, reviewed head) change-scope, project-state and quality-gate success with clang-tidy, matrix.preset and clang-format skipped as non-applicable to a documentation-only delta (a draft-event run `42029250826` on the same head was skipped); branch `feature/0022-live-acceptance` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0022:T007 branch.

**0022:T006 local acceptance (2026-11-05):** V-CODE (msvc-debug configure/build/ctest 547/547 on main `d366bcd`) and the complete V-GUI 1-6 matrix ran on the real editor on the RX 7900 XTX with validation on (20 editor sessions, five samples): five-map Rock051 and WoodFloor043 shading with each fallback, relief responding to the sun, mirrored cube and mirrored imported hierarchy, the unlit Viewport tab, colour versus data role, assignment/clear/undo/redo, New Material, rename/duplicate/delete carrying the reference, save/quit/relaunch/load with identical results, an older scene, unresolved and malformed references and an unresolved texture (one warning each), picking/orbit/zoom/framing/gizmo/duplicate/undo/redo/lights/resize/three minimize cycles in each tab (import, rename, delete and the sun's shadow in the Renderer tab), the 256-material and 1024-texture caps failing with diagnostics, the three lit samples; measurements in `docs/performance/textured-material-baseline.md`. No source change and no defect found; stderr empty everywhere and no product validation message (the measurement sessions of the throwaway timestamp patch log its own leaked query pool). Two plan elements carry human dispositions of 2026-11-05: the minified-texture shimmer is recorded by an indicative measurement, and only a 100% display scale was exercised (not exercised at other scales). Evidence and the requirement mapping: the 0022 tasks ledger (T006). T007 (convergence and the M21 handoff) is next.

**0022:T005 delivery recovered (2026-11-05):** sole PR#128 reviewed `f1f377f8c3ca6bd4e5a1862f0f9f5026e24a9a10` MERGED at `d366bcd57e59e696f4e369ccd97f4e13b053a6f7` (second parent equals the reviewed head); full run `41818876943` (event pull_request, reviewed head) all 11 jobs success including `quality-gate` (a draft-event run `41818850029` was skipped; the earlier run `41815759038` on head `3889218` failed only `clang-asan` and was fixed before the reviewed head); branch `feature/0022-material-authoring` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0022:T006 branch.

**0022:T005 local acceptance (2026-11-04):** the Inspector Material entry, `MaterialAssignmentEdit`/`MaterialEdit` with the `MaterialApplier`, `AssetManager::import_project_texture`, the ImGui-free authoring operations and saving of dirty materials are implemented (msvc-debug and clang-asan 547/547, Format 254 files, clang-analysis build and clang-tidy exit 0 on 147 files, an independent review with no P0/P1, and real-editor scenarios with validation on: assign/undo/redo, one undo step per slider drag, New Material, a texture from outside the project through the OS dialog, duplicate, save, quit and relaunch with the same result, clean logs). The full V-GUI matrix and measurements remain T006. Evidence: the 0022 tasks ledger (T005).

**0022:T004 delivery recovered (2026-11-04):** sole PR#127 reviewed `a5260424f4d9df537d63b4d5156024ba85d950fe` MERGED at `1ff8a25521cb1c5672d910e6e1dc7f3d674a8d87` (second parent equals the reviewed head); full run `41806046770` (event pull_request, reviewed head) all 11 jobs success including `quality-gate` (a draft-event run `41806025122` was skipped); branch `feature/0022-material-ref` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0022:T005 branch.

**0022:T004 local acceptance (2026-11-04):** `ecs::MaterialRef` and its tolerant fifth registry entry, the removal of `MeshRenderer::material` (every writer and reader, the `aurore_ecs` materials link, the obsolete observer test), scene-load resolution of each distinct material id with one warning per unresolved id, and per-entity draw selection (default material with `DemoColor`, resident material with a white instance colour, the editor-owned magenta error material for an unresolved reference) are implemented (msvc-debug 519/519, Format 250 files, clang-analysis build and clang-tidy exit 0 on 145 files, an independent review with no P0/P1, and a real-editor smoke with validation on: rock material textured, unresolved reference magenta and kept through save, malformed reference dropped with one warning, clean exit; `pbr_demo` and `scene_demo` smoke clean). The V-GUI matrix, the Inspector and history entries remain T005/T006. Evidence: the 0022 tasks ledger (T004).

**0022:T003a delivery recovered (2026-11-04):** sole PR#126 reviewed `af8acbfd1190dd3e9745cfef63ce2f2cf4b8dd95` MERGED at `b204db7df411d8585aecf059c84dce7ec5664a22` (second parent equals the reviewed head); full run `41684324670` (event pull_request, reviewed head) all 11 jobs success including `quality-gate` (an earlier run `41680185396` on the same head failed `clang-asan` at the Build step with a `physics_demo.exe` link failure; a draft-event run `41684305888` was skipped); branch `feature/0022-gpu-material-layout` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0022:T004 branch.

**0022:T003a local acceptance (2026-11-03):** `MaterialParams` at 64 B with the five map indices, `normal_scale`, `occlusion_strength` and a reserved `flags`, its Slang mirror (a reflection-offset test over all 13 fields in both vertex-layout permutations; a mutation of the Slang struct fails it), `AssetManager` filling every field, the fragment shader's five runtime-branched slots with neutral fallbacks (no new pipeline, permutation or push-constant change) and `Device::update_material` queued and copied by the GPU at the next frame start are implemented (msvc-debug and clang-debug 509/509, Format 251 files, clang-tidy exit 0 on the changed translation units and touched tests, an independent review with no P0/P1 whose P2 (a queued record outliving `destroy_material`) and P3 (the normal map sampled in non-uniform control flow) were fixed). On the RX 7900 XTX with validation on and a throwaway assignment (removed): the Khronos `NormalTangentTest` as a five-map material shows the normal-mapped tile shaded like the geometric one beside it, plain and mirrored; the ambientCG rock, wood and steel materials render with relief, roughness, metallic and occlusion; each unset map falls back to its neutral value; a data map used as colour is a visible difference; the Viewport tab shows base colour only; a rewrite of the material every frame ran clean; the three samples and the editor ran with clean logs and `pbr_demo` is pixel-identical to its pre-change frame. Local ASan/UBSan were not run (the `clang-asan` executable does not start on this machine; the full CI matrix runs them). Nothing is measured. Evidence: the 0022 tasks T003a record, the ADR-0021 "As built by 0022:T003a" note and KI-0019.

**0022:T003 delivery recovered (2026-11-03):** sole PR#125 reviewed `ffec272fb9388d7dd0d4dab77ab7e2e02d0986ad` MERGED at `37038e4abdd87c9e94ee647e2285398c81c21329` (second parent equals the reviewed head); full run `41667996602` (event pull_request, reviewed head) all 11 jobs success including `quality-gate` (a draft-event run `41667978627` was skipped); branch `feature/0022-tangent-basis` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0022:T003a branch.

**0022:T003 local acceptance (2026-11-03):** the `mikktspace` vcpkg dependency (notice in `docs/setup/third-party-notices.md`), MikkTSpace tangent generation at glTF import (glTF convention, `v` flipped, re-welded without splitting consistent vertices, no basis for an isolated degenerate face) or a usable supplied `TANGENT`, `MeshAttributeVertex` at 36 B and every producer/consumer (scene renderer location 10, built-in cube, light markers, `lighting_demo`), and the instanced vertex shader's world tangent with the handedness corrected by `sign(det)` are implemented; the fragment shader, the world-space permutation and the shadow pipeline are untouched (msvc-debug and clang-debug 504/504, 25 new cases, Format 251 files, clang-tidy exit 0 on the changed translation units and touched tests, two mutation checks caught, an independent review with no P0/P1 whose one P2 (an arbitrary tangent on an isolated degenerate face) and three P3 were fixed). The three lit samples and the editor ran with validation on and clean logs; a throwaway visualisation on the real GPU showed the tangent of `NormalTangentTest` flipping under a mirrored node while the bitangent stays put. Local ASan/UBSan were not run (the `clang-asan` executable does not start on this machine; the full CI matrix runs them). Nothing is measured. Evidence: the 0022 tasks T003 record, the ADR-0021 "As built by 0022:T003" note and the ADR-0020 amendment.

**0022:T002 delivery recovered (2026-11-03):** sole PR#124 reviewed `c1851e0ef1acce31d0aeaebe9ea402040ea8397e` MERGED at `0b564fcdb022ecff05f2cde89892b3b5bdc89ad6` (second parent equals the reviewed head); full run `41656706984` (event pull_request, reviewed head) all 11 jobs success including `quality-gate` (an earlier run `41652067764` on head `d5573bd` failed `clang-tidy` on one test-file finding that was fixed before this head; a draft-event run `41656685028` was skipped); branch `feature/0022-material-assets` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0022:T003 branch.

**0022:T002 local acceptance (2026-11-03):** the optional sidecar `kind` (absent = mesh, `sphere.glb.meta.json` byte-identical), `ResolveStatus::WrongKind`, the catalog enumeration, PNG/JPEG texture decode through stb (signature, 8192 limit and truncated-JPEG checks), the `*.material.json` format 1, `AssetManager` resident textures keyed by (id, role) and resident materials with atomic `update_material`, dirty tracking, `save_material` and `create_material_asset`, the 1024/256 cap failures and the licensed ambientCG/Khronos content (23 sidecars, provenance in `projects/Sandbox/Assets/README.md`) are implemented in `engine/assets` with no scene, shader, renderer or editor change (msvc-debug and clang-debug 479/479, 39 new cases, Format 247 files, clang-tidy exit 0 on the five changed translation units, two mutation checks caught, an independent review with no P0-P2 whose P3 findings were fixed, one of them a real truncated-JPEG defect). A throwaway real-GPU smoke on the pre-review commit resolved the three materials, edited/saved/created a material and loaded a 2048x2048 PNG with Vulkan validation on and a clean log; the editor opens the Sandbox project with 23 catalog entries and no diagnostic. Local ASan/UBSan were not run (the `clang-asan` test executable does not start on this machine, an environment problem; the full CI matrix runs them). Nothing is measured and no GUI behavior changed. Evidence: the 0022 tasks T002 record and the ADR-0021 "As built by 0022:T002" note.

**0022:T001 delivery recovered (2026-11-03):** sole PR#123 reviewed `61408807e835824d02038149031b41aa5c7a4143` MERGED at `e386e7eede5d4b6760bd5e7050a88e38d90fc395` (second parent equals the reviewed head); full run `41621791323` (event pull_request, reviewed head) all 11 jobs success including `quality-gate` (an earlier run `41618393717` on the same head failed in msvc-debug on the runner's `C1090` PDB error and was superseded by a draft/ready cycle without source change; draft-event runs `41618361658` and `41621776801` were skipped); branch `feature/0022-rhi-texture-path` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0022:T002 branch.

**0022:T001 local acceptance (2026-11-03):** `Device::create_texture(TextureDesc, pixels)` (sRGB/UNORM RGBA8, optional blit mip chain), bounded texture/material slot allocators with diagnostics, the shared sampler with an unbounded LOD range and 16x anisotropy, the staging flush and a mip-aware barrier helper are implemented on the Vulkan backend and the three fakes (msvc-debug and clang-debug 440/440, Format 238 files, an independent review with no P0-P2). A throwaway real-GPU smoke on the RX 7900 XTX with validation on read back mip means of 188 (sRGB role) versus 128 (UNORM role), exhausted the 1024-texture and 256-material caps with clean diagnostics and showed a minified 1-pixel checker smooth with mips (adjacent-pixel difference 0.29) versus aliased without (1.42); the three lit samples and the editor ran with validation on and exited cleanly. KI-0019's caps, flush and sampler items are resolved (material-write synchronization stays with T003a). Nothing renders differently except anisotropic filtering of oblique surfaces; no asset, shader, scene or editor file changed.

**0022:T000 delivery recovered (2026-11-03):** sole PR#122 reviewed `9cd87a2c2f828c9f82aa80edd24b6a135c07c31a` MERGED at `2a6a603a0a04b51bbf7486d3b4fc81aa698725b1` (second parent equals the reviewed head); run `41611546348` (event pull_request, reviewed head) change-scope, project-state and quality-gate success with matrix.preset, clang-format and clang-tidy skipped as non-applicable to a documentation-only delta (a draft-event run `41611518459` on the same head was skipped); branch `feature/0022-material-architecture` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0022:T001 branch.

**0022:T000 local acceptance (2026-11-03):** research by Main and seven read-only scouts (official glTF/Vulkan/stb/MikkTSpace/Unity/Unreal/Godot references with URLs and access date, the current RHI/assets/renderer/scene/editor source re-verified with the corrections listed in the 0022 research file, the licensed-content survey) and a decision packet of ten areas were presented; the human answered six grouped questions (in French) and selected the recommended option each time: sidecar identity with an optional `kind` and the colour-space role on the material slot, an additive `Device::create_texture` with a 64 B `MaterialParams`, import-time MikkTSpace tangents with a 36 B attribute (new vcpkg dependency `mikktspace`), an additive `MaterialRef` component replacing the runtime `MeshRenderer::material` pointer, all remaining recommendations (no glTF material import in M20, no-unload caches, Inspector authoring with undo and save-with-scene, T003/T003a split), and three ambientCG 1K JPG sets plus `NormalTangentTest` (about 9.4 MiB). Recorded in [ADR-0021](docs/decisions/ADR-0021-textured-pbr-material-assets.md), the 0022 research, plan, spec and tasks (the receipt) and dated amendments of ADR-0003/0009/0011/0018/0019/0020. Nothing is implemented: the editor still shades every mesh with one session-only material and `DemoColor`. Documentation only; V-DOC results are in the T000 ledger entry.

**0021:T007 delivery recovered (2026-11-03):** sole PR#121 reviewed `818e1f1bbcfcfe3703452a1ef8da1ab2c789ebf1` MERGED at `acddab5298d30e0b1b5474b2f6c91bfab34208e7` (second parent equals the reviewed head); run `41457896572` (event pull_request, reviewed head) conclusion success (a draft-event run `41457770860` on the same head was skipped); branch `feature/0021-m19-convergence` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). M19 is COMPLETE and F2101/F2102 are checked; observed completion is folded on this ordinary 0022:T000 branch.

**0021:T007 local acceptance (2026-11-02):** an independent convergence review (code vs spec vs plan vs tasks vs ADR vs DoD) found no P0/P1 and no code-level P2; the documentation drift it found is fixed (overview, ROADMAP, rollups, KI-0003/0008/0009, AGENTS.md section 14, a stale source comment), KI-0017 is RESOLVED, the latent low-severity hazards are recorded as KI-0018 and the measurement gaps as TD-0007 with the recorded figures in docs/performance/editor-lit-scene-baseline.md. DoD: met except the benchmark duty, partial by design (GPU time of three scenes, Debug, no frame time or Release figure). The real M20 bundle .specify/specs/0022-textured-pbr-material-assets/ (spec, plan, research, tasks T000-T007; nothing approved, T000 is research plus the human architecture approval) is prepared, documentation only. Demo: the T007 ledger entry gives the exact steps for the real editor. msvc-debug 436/436, Format 238 files.

**0021:T006 delivery recovered (2026-11-02):** sole PR#120 reviewed `3a48a5510aff854fdbc653d2078d0b34c466025f` MERGED at `c1ec4fb2143e23150279aa339042a4652ed0524c` (second parent equals the reviewed head); run `41455170262` change-scope, project-state and quality-gate success with clang-tidy, matrix.preset and clang-format explicitly skipped as non-applicable to a documentation-only delta (a draft-event run `41455155408` on the same head was skipped); branch `feature/0021-live-acceptance` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0021:T007 branch.

**0021:T006 local acceptance (2026-11-02):** the live matrix ran on the clean committed build on the RX 7900 XTX with validation on (four editor sessions with complete, clean logs; the only warnings are the deliberate second-sun and unresolved-mesh ones): lit and unlit tabs with one shared camera and selection, a mirrored node and the 123-sub-mesh `rock.glb` hierarchy lit, light create/edit/rename/duplicate/delete with one undo step per drag and exact redo, shadows on and off, save/quit/relaunch/load giving a byte-identical scene, an old light-less scene and an unresolved mesh beside lights, picking in both tabs including light markers, gizmo, framing, orbit, import, menus, resize and three minimize/restore cycles per tab, and the three lit samples exiting cleanly. msvc-debug 436/436. Measurements were taken with a throwaway timestamp patch (not committed; msvc-debug, validation on): GPU 0.062-0.107 ms in the default scene, 0.64 ms (shadows on) and 0.18 ms (off) for the 145-entity `rock.glb` hierarchy, 0.19 ms (on) and 0.16 ms (off) with 64 lights; figures are recorded, not judged. **Not exercised:** display scales other than 100% (human disposition: accept and note, like 0020:T004), a Release/driven-clock measurement, a live mesh without normals, a pixel before/after of the samples. See the 0021 tasks T006 evidence.

**0021:T005 delivery recovered (2026-11-02):** sole PR#119 reviewed `b27f3340a413b6a081d95d94992bcb893d2a3eee` MERGED at `33b3b63814d46fb4495558a03a2911d8981c85d3` (second parent equals the reviewed head); full run `41447097167` all 11 checks success including `quality-gate` (a draft-event run `41447090679` on the same head was skipped); branch `feature/0021-editor-shadows` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0021:T006 branch.

**0021:T004 delivery recovered (2026-11-02):** sole PR#118 reviewed `e6bb436e3b6a92d1c9ae656cc50c6edc5c38f004` MERGED at `36b94a0332e3728b64a0f8ccd0f5e26668259864` (second parent equals the reviewed head); full run `39961916816` all 11 checks success including `quality-gate` (a draft-event run `39961890213` on the same head was skipped); branch `feature/0021-light-authoring` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0021:T005 branch.

**0021:T005 local acceptance (2026-11-02):** the Renderer tab draws the sun's 4-cascade shadows (the Viewport tab stays unlit and shadowless): `editor::shadows_for_view` feeds `FrameInput::shadows_enabled` (true only in the Renderer view while the first directional light has `cast_shadows`), no renderer/RHI/API/persisted parameter/bias change. The carried `ShadowCascadeData` padding defect (shader stride 96 versus 80, so cascades 1-3 were read from wrong offsets) is fixed with a reflection-offset regression test (mutation caught). msvc-debug and clang-debug 436/436, Format 238 files. Live on the RX 7900 XTX with validation on (V-GUI 3 and 5 duties of T005; the T006 matrix and measurements are not claimed): shadows on and between meshes, removed by `Cast Shadows` off, moving with the Sun, continuous across cascades at about 25 m, none in the Viewport tab, three minimize/restore cycles and a resize without error, editor log clean through `Editor exiting cleanly`; `lighting_demo` ran clean with its `G` shadow toggle working (no before/after pixel claim). An independent review found no issues. See the 0021 tasks T005 evidence.

**0021:T003 delivery recovered (2026-10-23):** sole PR#117 reviewed `74dbf70683bb4f73db7a4445d73ef4ac9e8acf53` MERGED at `92bfdb0f10110da6ee5e3835fcc22450e6c4c5c1` (second parent equals the reviewed head); full run `39953339620` all 11 checks success including `quality-gate` (a draft-event run `39953312636` on the same head was skipped); branch `feature/0021-light-component` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0021:T004 branch.

**0021:T004 local acceptance (2026-10-23):** Light entities feed the scene renderer each frame and the editor authors them: the demo scene has a `Sun`, the Create menu and the Hierarchy buttons make a light as one undoable entry, the Inspector `Light` entry edits it as one undo step per gesture, unlit pickable markers show in both tabs and Frame Selected frames lights (msvc-debug and clang-debug 434/434, Format 238 files; two mutation checks caught). A real-hardware run found a latent defect in the delivered lighting stack: `LightData`'s `float3 _pad` made the shader stride 64 instead of the CPU's 48, so only lights at index 0 and multiples of 3 were read correctly; fixed in the two shaders with a reflection regression test (the same defect in `ShadowCascadeData`, shader stride 96 versus 80, is T005's). Live on the RX 7900 XTX with validation on (V-GUI 1, 2 and 4 of the T004 duties; the T006 matrix is not claimed): create, edit, one undo per drag, duplicate, delete and undo of each, marker picks in both tabs, Frame Selected, the ignored-second-sun warning, save, quit, relaunch and load with identical parameters, an older scene without lights; the three lit samples ran with validation on. See the 0021 tasks T004 evidence.

**0021:T002 delivery recovered (2026-10-23):** sole PR#116 reviewed `48e6a074` MERGED at `d7f072eb` (second parent equals the reviewed head); full run `39456199261` all 11 checks success including `quality-gate` (two earlier runs on the same head failed without source change: `39449735214` on vcpkg HTTP 503 downloads and `39453179436` on an MSVC `C1090` PDB error on the runner; each was superseded by a draft/ready cycle); branch `feature/0021-editor-viewport-tabs` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0021:T003 branch.

**0021:T003 local acceptance (2026-10-23):** `ecs::Light`/`LightType`/`default_light` and the fourth `component_registry()` entry `"Light"` are implemented with tolerant loading (missing keys default per type; one unusable value warns and the entity loads without the component; scene version 1, old files unchanged) and 9 new CPU behavioral cases (msvc-debug and clang-debug 400/400, Format 232 files, a mutation check caught); an independent review found no P0/P1 and its three P3 were fixed. No editor, GUI or GPU path changed: nothing renders differently and the Renderer tab still has no light until T004. Tidy and the sanitizer presets are left to the full CI matrix.

**0021:T001a delivery recovered (2026-10-20):** sole PR#115 reviewed `167ce4a8` MERGED at `88666284` (second parent equals the reviewed head); full run `39441523527` all 11 checks success including `quality-gate` (two earlier runs on the same head, `39436300330` and `39439373329`, failed in vcpkg configure on HTTP 503 before any compile and were superseded by draft/ready cycles without source change); branch `feature/0021-scene-renderer` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0021:T002 branch.

**0021:T002 local acceptance (2026-10-20):** the editor's Viewport and Renderer tabs are drawn by the shared `scene_renderer` (see the 0021 tasks T002 evidence and the ADR-0020 "As built by 0021:T002" note): msvc-debug and clang-debug 391/391 (14 new cases), Format 232 files; live on the RX 7900 XTX with validation on and complete logs inspected (zero validation messages, clean exit): both tabs pick/gizmo/orbit with one shared camera and selection, the mirrored node of `nested_nodes.gltf` is drawn, resize and three minimize/restore cycles per tab are clean, and the sRGB-versus-UNORM output comparison gave the same pixels within 2/255 (sRGB chosen for precision). With no light component the Renderer tab shows ambient only (dark) by design until T004; shadows arrive in T005. Tidy and the sanitizer presets are left to the full CI matrix.

**0021:T001 delivery recovered (2026-10-20):** sole PR#114 reviewed `ac8a31cc` MERGED at `dc701305` (second parent equals the reviewed head); full run `39420558079` all 11 checks success (an earlier run `39418162497` failed three presets in vcpkg configure on HTTP 503 before any compile; a draft/ready cycle without source change gave the passing run); branch `feature/0021-rhi-instancing` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0021:T001a branch.

**0021:T000 delivery recovered (2026-10-20):** sole PR#112 reviewed `59fa94ba` MERGED at `50086ddc` (second parent equals the reviewed head); full run `38916731968` all 11 checks success (AGENTS.md is an instruction file); branch `chore/agents-code-map` absent locally and on the remote. The human-requested documentation PR#113 (Viewport/Renderer tabs amendment) reviewed `5bb1fac5` MERGED at `7b6f84dc`, documentary run `38923620342` change-scope, project-state and quality-gate success (matrix/tidy/format explicitly skipped); branch absent (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0021:T001 branch.

**0021:T001 local acceptance (2026-10-20):** `VertexInputRate`/`VertexInputBinding::input_rate`, `CommandList::bind_vertex_buffers` and the instanced `draw_indexed` parameters are implemented on the Vulkan backend with CPU-tested translation/rejection (3 new cases; msvc-debug and clang-debug 365/365, Format 221 files, Tidy 124 files). A throwaway real-hardware smoke (removed) read per-instance ids back on the RX 7900 XTX with validation on and clean logs; the six samples and the editor ran with validation on and clean logs. Local ASan was not completed (an environment mistake on this machine, recorded in the ledger); the full CI matrix runs it. Nothing renders differently: the editor viewport is still unlit.

**0021:T001a local acceptance (2026-10-20):** the scene renderer module and the shader permutations are implemented, `lighting_demo` runs through the module (mean per-channel difference 0.012/255 against a pre-migration baseline build; heatmap and shadows-off variants correct), and the confirmed CPU-write/GPU-read race on `Device::update_lights`/`update_shadow_cascades` (40/40 repro failures before, 0/40 after on the RX 7900 XTX) is fixed inside the Vulkan backend with no public API change. msvc-debug and clang-debug 377/377, Format 226 files, clang-tidy clean on the changed translation units; a throwaway real-hardware smoke verified entity-id output, mirrored-model culling/winding variants, the instanced shadow pipeline and instance-buffer growth; all six samples and the editor ran with validation on and clean logs. The editor viewport is still unlit (no editor claim); local Release/sanitizer runs are left to the full CI matrix.

**0020:T005 delivery recovered (2026-10-16):** sole PR#111 reviewed `71f9d6ec` MERGED at `af7aabd2` (second parent equals the reviewed head); documentary run `38911159072` change-scope, project-state and quality-gate success with matrix.preset/clang-tidy/clang-format explicitly skipped (not passing tests; a draft-event run `38911099338` on the same head was skipped); branch `feature/0020-convergence` absent locally and on the remote (`gh`/git only, ADR-0015 2026-10-15 amendment). With T005's recorded final convergence/DoD M18 is COMPLETE; observed completion is folded on this 0021:T000 branch.

**PR#112 scope (2026-10-16):** the human asked (in French) not to merge PR#112 yet, to run 0021:T000 and to carry it in the same PR, then merge it. PR#112 therefore holds two independent deliverables: the additive AGENTS.md section 14 (code map and context budget; no workflow change) and 0021:T000. This is an explicit human maintenance batch (AGENTS.md section 1), not a change to the one-task-per-PR rule for later tasks.

**0021:T000 local acceptance (2026-10-16):** research by read-only scouts and Main (rendering and scene/editor source facts, official Vulkan/glTF/Unity/Unreal/Godot references with URLs, all dated 2026-10-16) is in the 0021 research file; seven grouped architecture questions were answered by the human (three delegated to "what an AAA engine such as Unity or Unreal does"), the concrete [ADR-0020](docs/decisions/ADR-0020-editor-lit-scene-rendering.md) was confirmed ("Approuver ADR-0020 exactement tel qu'écrit"), dated amendments were recorded in ADR-0003/0006/0009/0010/0017/0018/0019 and KI-0003, and T001 was re-split into T001 (additive RHI) and T001a (scene renderer and `lighting_demo` migration). Nothing is implemented: the editor viewport is still unlit.

**0021 tabs amendment (2026-10-16):** after PR#112 the human asked for the Renderer to be a tab beside Viewport and approved (three answers recorded in the 0021 tasks "Amendment receipt") that **Viewport is the unlit view and Renderer the lit view with the sun's shadows, both interactive through the same `scene_renderer` with one shared camera, selection and history, only the selected tab rendering**. This replaces ADR-0020's transient Lit/Unlit view and View menu and changes the scopes of 0021:T002, T004, T005 and T006 (T001/T001a unchanged). Recorded as a small human-requested documentation PR (#113, draft until Ready) before T001; it does not change the checkpoint above: the next `/next` still verifies PR#112 and executes only 0021:T001 on the contract as amended.

**0020:T004 delivery recovered (2026-10-16):** sole PR#110 reviewed `b56d1c84` MERGED at `9155cdd7` (second parent equals the reviewed head); documentary run `38903073675` change-scope, project-state and quality-gate success with matrix.preset/clang-tidy/clang-format explicitly skipped (not passing tests; a draft-event run `38903064522` on the same head was skipped); branch `feature/0020-live-acceptance` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion was folded on the 0020:T005 branch.

## Current scope history (2026-10-06 to 2026-10-16)

**0020:T003a delivery recovered (2026-10-16):** sole PR#109 reviewed `09eea5a4` MERGED at `43ba4cea` (second parent equals the reviewed head); full run `38896488179` all 11 checks success on the reviewed head (a draft-event run `38896479948` on the same head was skipped); branch `feature/0020-import-mesh` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0020:T004 branch.

**0020:T004 local acceptance (2026-10-16):** the V-GUI matrix (scenarios 1-6) ran on the real editor (RX 7900 XTX, Vulkan validation on, 100% display scale) over six runs on temp project copies, with msvc-debug 362/362 on the unchanged sources: `File > Import Mesh...` through the OS dialog imported the fixtures and the CC0 `sphere.glb` copy (145 entities in one undo step), nine unsupported inputs each gave a specific cause with no file or scene change, a camera file imported with warnings, a saved scene reloaded in a moved project folder with 9 mesh references and 0 unresolved, a lost sidecar / deleted source / stale legacy id each produced one diagnostic per id, the Scene panel count and kept references through a re-save, and the File/Edit menu, dialogs, shortcuts, renaming with undo/redo, resize/minimize and picking behaved as before; all logs show no validation message and no crash. No source change was needed. Not claimed: display scales other than 100%, typed Inspector number entry, a visible render of the 0.001-unit-radius `sphere.glb` hierarchy, a live observation that a refusal leaves history unchanged (CPU tests only). Details and limits are in the 0020 ledger.

**0020:T003a local acceptance (2026-10-16):** `File > Import Mesh...` opens the OS dialog (`*.glb;*.gltf`) and `import_model` validates the file first (a refusal writes and changes nothing and names the cause), imports it in place when it is under `Assets/` or copies it (model, `.gltf` buffers) to `Assets/Models/<stem>/` without ever overwriting, writes/reuses the sidecar, adds the catalog entry, uploads the GPU buffers and places the node hierarchy (names, local TRS, sub-mesh `first_index`, `Primitive k` children, a stem root for several roots, default color) under the current selection as one undoable `InsertEdit`, selected; a failure removes only what that import created. 22 new CPU cases (msvc-debug 362/362, Format 219 files, Tidy 124 files). Live editor runs on temp project copies (validation on, logs inspected): triangle, nested hierarchy, external-buffer `.gltf`, two-primitive node and two-root models import, frame, undo/redo, duplicate and pick; six unsupported inputs each give a specific cause with no file or scene change; a repeated import is refused without overwriting; a saved scene with the imports reloads in a new process with no preloading. The independent review found no P0/P1 (a vacuous test and three robustness points, all fixed). Not claimed: the full V-GUI matrix (T004), a third-party model, display scale.

**0020:T003 delivery recovered (2026-10-16):** sole PR#108 reviewed `73609446` MERGED at `071b7b6e` (second parent equals the reviewed head); full run `38888266062` all 11 checks success on the reviewed head (an earlier run `38885200524` on the same head failed msvc-debug and clang-asan, a draft/ready cycle without source change produced the passing run); branch `feature/0020-project-wiring` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0020:T003a branch.

**0020:T002b delivery recovered (2026-10-16):** sole PR#107 reviewed `e6c052b4` MERGED at `ca586656` (second parent equals the reviewed head); full run `38879796524` all 11 checks success on the first attempt; branch `feature/0020-menu-bar` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0020:T003 branch.

**0020:T003 local acceptance (2026-10-16):** the editor opens one project per process (`--project <dir>` or the committed Sandbox; a bad argument/project is a clear error with exit code 2/1 before any window), finds the demo sphere through the catalog, and resolves every scene's mesh references eagerly after the demo build and each load; unresolved ids keep their entities and references, are logged once per id and counted in the Scene panel, and a load never fails for them; a loaded scene no longer gets default cubes. 15 new CPU cases (msvc-debug 340/340, Format 215 files, Tidy 121 files). Live editor runs on temp project copies (validation on, logs inspected): a saved scene reloads with the cube and sphere in a moved project folder with no preloading, a lost sidecar / legacy random cube id / deleted source each give a clear diagnostic and no crash, and a re-save keeps the references. The independent review's dialog-folder finding was fixed and re-verified. Import Mesh... is not present (T003a).

**0020:T002a delivery recovered (2026-10-16):** sole PR#106 reviewed `a391f638` MERGED at `ef913061` (second parent equals the reviewed head); full run `38873934859` all 11 checks success on the reviewed head (an earlier run `38869018447` failed clang-asan at link with "Access is denied" on a runner file lock, unrelated to the change, and its rerun left stale failures that blocked the merge; a draft/ready cycle on the same head produced the passing run); branch `feature/0020-file-dialogs` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0020:T002b branch.

**0020:T002b local acceptance (2026-10-16):** the File (Load Scene..., Save Scene, Save Scene As..., Quit) and Edit (Undo, Redo, Duplicate, Frame Selected) menu bar drives the same operations as the existing shortcuts and buttons; the command layer is ImGui-free with 7 new CPU cases (msvc-debug 325/325, Format 207 files, Tidy clean). Live run of the real editor (validation on, log inspected): every item works, the OS dialogs open from the menu, cancel does nothing, a failed load keeps the editor running, Quit exits cleanly, shortcuts and Hierarchy buttons still work. The independent review found a default-path encoding crash, fixed and re-verified in a non-ASCII working directory. Import Mesh... is not present (T003a).

**0020:T002 delivery recovered (2026-10-16):** sole PR#105 reviewed `dfbfa5c4` MERGED at `b5dd8b8e` (second parent equals the reviewed head); full run `38767456749` all 11 checks success; branch `feature/0020-static-importer` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0020:T002a branch.

**0020:T002a local acceptance (2026-10-16):** `platform::open_file_dialog`/`save_file_dialog` (Win32 Common Item Dialog, no dependency, cancel and failure = `nullopt`, only failures logged) with CPU-tested `usable_filters`/`default_extension`/`leaf_file_name` (5 new cases; msvc-debug 318/318, clang-debug new cases, Format 203 files, Tidy 113 files). A throwaway UI-automation smoke on the real OS surface exercised open and save, cancel by Escape/close, typed paths, default name/extension handling and 25 open+cancel rounds without a crash (the smoke program was removed). The editor does not call the dialogs yet (T002b).

**0019:T005 delivery recovered (2026-10-15):** sole PR#101 reviewed `b1e04361` MERGED at `9ead54ad` (second parent equals the reviewed head); full run `38733768096` all 11 checks success; branch `feature/0019-undo-integration` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed late completion is folded on this close-out branch.

**0019:T006/T007 delivery recovered (2026-10-15):** sole PR#102 (the human-approved one-time ADR-0015 M17 close-out exception) reviewed `00d0577d` MERGED at `5f29fe1b` (second parent equals the reviewed head); documentary run `38741481615` change-scope, project-state and quality-gate success with matrix.preset/clang-tidy/clang-format explicitly skipped (not passing tests); branch `feature/0019-m17-closeout` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion (T006/T007 `[x]`, M17 COMPLETE, F1901/F1902) is folded on this ordinary 0020:T000 branch.


**0020:T000 delivery recovered (2026-10-15):** sole PR#103 reviewed `f4ab9ea5` MERGED at `da600590` (second parent equals the reviewed head); documentary run `38750620378` change-scope, project-state and quality-gate success with matrix.preset/clang-tidy/clang-format explicitly skipped (not passing tests); branch `feature/0020-assets-architecture` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0020:T001 branch.

**0020:T001 delivery recovered (2026-10-15):** sole PR#104 reviewed `11d204ea` MERGED at `8c8ed79d` (second parent equals the reviewed head); full run `38759388549` all 11 checks success; branch `feature/0020-project-catalog` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0020:T002 branch.

**0020:T002 local acceptance (2026-10-15):** `import_gltf_mesh` now imports every primitive of the imported nodes' meshes into one `MeshAsset` (sub-mesh table, separate normal/UV attribute buffer) with a node list, 12 specific `ImportError` kinds (CPU validation before any GPU buffer, all-or-nothing upload, lossless UTF-8 paths); `ViewportPanel` and `frame_selection` use `find_sub_mesh`; 36 project-authored CC0 fixture files and 22 new behavioral cases (313/313 on msvc-debug, clang-debug, ASan and UBSan; Format 199 files; Tidy 110 TUs); independent review found and fixed a size_t-wrapping bufferView read and a bare `out_of_range`; editor smoke on the real GPU (validation on, clean exit, cube trio and `sphere.glb` drawn as before). The editor still loads `sphere.glb` by its hardcoded path and has no dialogs/menu/import (0020:T002a-T003a).
**0020:T001 local acceptance (2026-10-15):** `assets::Project`, the derived `AssetCatalog`, `AssetManager::{open_project, resolve, resolve_path, register_builtin_mesh}`, the cube's fixed built-in id and the committed `projects/Sandbox` project (same `sphere.glb` id) are implemented; 22 new behavioral cases (291/291 on msvc-debug, clang-debug, ASan and UBSan; Format 198 files; Tidy 109 TUs); an ASan run found and fixed a clang-cl crash when throwing from inside a catch handler. Editor smoke on the real GPU (validation on, clean exit). The editor does not yet open a project or resolve scene references (0020:T003).
**0020:T000 approved (2026-10-15):** the human's per-area dispositions (two interactive rounds plus the final "Approve ADR-0019 exactly as written") are recorded in the 0020 tasks receipt; [ADR-0019](docs/decisions/ADR-0019-project-assets-static-import.md) is ACCEPTED with amendments in ADR-0001/0009/0010/0011. Documentation only: nothing is implemented, no dependency, RHI, ECS or scene-schema change. The draft's T001-T003 are re-split into T001, T002, T002a, T002b, T003, T003a (T004/T005 unchanged).

**M17 close-out exception (2026-10-15):** the human wrote "Do those both tasks in one pr to close the milestone" for 0019:T006 and T007; recorded as the one-time ADR-0015 M17 close-out amendment (scope: exactly those two tasks on one PR, one documentary CI cycle, one exact-head merge; not a standing policy). T006 ran the complete live V-GUI matrix on the real editor (no defect found, no source change); T007 recorded convergence/DoD and prepared the 0020 bundle.

**0019:T004 delivery recovered (2026-10-15):** sole PR#100 reviewed `b93e5b37` MERGED at `09ef2187` (second parent equals the reviewed head); full run `38728131298` all 11 checks success; branch `feature/0019-undo-history` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed late completion is folded on this ordinary T005 branch.

**0019:T003 delivery recovered (2026-10-15):** sole PR#99 reviewed `4e22883a` MERGED at `ff9a5d90` (second parent equals the reviewed head); full run `38720618437` all 11 checks success; branch `feature/0019-duplicate-entity` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed late completion is folded on this ordinary T004 branch.

**0019:T002 delivery recovered (2026-10-15):** sole PR#98 reviewed `d9f8393a` MERGED at `3b2ec817` (second parent equals the reviewed head); full run `38716894838` all 11 checks success; branch `feature/0019-frame-selection` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed late completion was folded on the ordinary T003 branch.

**0019:T001 delivery recovered (2026-10-15):** sole PR#95 reviewed `5ef34df7` MERGED at `c7ebc3d0` (second parent equals the reviewed head); full run `38707293834` all 11 checks success; branch `feature/0019-persistent-names` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment; no release). Observed late completion is folded on this ordinary T002 branch.

**Delivery protocol simplified (2026-10-15):** with the human's delegated approval, ADR-0015 no longer requires an evidence release/archive/receipt; delivery is the MERGED PR on protected main plus a ledger line verified with `gh`. Constitution 1.3.0, AGENTS.md, `/next`, the task template and the toolchain doc carry the change; approvals, acceptance, review, DoD, protected CI and exact-head merge are unchanged. Earlier `evidence-*` releases remain as historical evidence.

**Light-task batching (2026-10-15):** with the human's approval, `/next` may run up to three consecutive light tasks (declared `Weight: light`, or without approval/live-GPU/API-or-architecture gates) in one PR; heavy tasks and approval checkpoints still run alone (ADR-0015 batching amendment; `/next` section 3). `/next` itself was rewritten more compactly with every gate preserved.

**0019:T000 delivery recovered (2026-10-15):** sole PR#94 reviewed `93d16e33` MERGED at
`7e4a58e8`; documentary run `38703080447` change-scope/project-state/quality-gate
success (format/tidy/matrix explicitly skipped, not passing tests) at tested merge
`769315e6`. Published prerelease/nonlatest `evidence-0019-T000` receipt/assets
re-downloaded: GitHub digests and SHA256 `1ea714bf...c439` match, outer + 3 nested ZIP
CRC pass, tag resolves the exact merge, both owned refs absent, clean main at the
merge, no open PR. Observed late completion is folded here on the ordinary T001 branch.

**M16 delivery recovered (2026-10-15):** sole close-out PR#93 reviewed `bd781ac3`
MERGED at `8696fff3`; full run `38598090298` all11 checks/gate accepted at tested
merge `aa369718` (parents base `480501ea` + reviewed head). Published prerelease/
nonlatest `evidence-0018-T007` receipt/assets re-downloaded: GitHub digests and
SHA256 `5fc378b1...a87206` match, outer + 12 nested ZIP CRC pass, native PR/run/
jobs/tag (resolves the exact merge)/cleanup match, remote branch absent (404),
local branch absent, clean main at the merge, no open PR. Observed late completion
(T005-T007 `[x]`, M16 COMPLETE, F1801-F1803, KI-0015 delivery) is reconciled on this
ordinary 0019:T000 branch, not a bookkeeping PR.

**T000 delivery recovered:** PR #86 MERGED at `3837a2a3`, exact reviewed
`62b787c2`; run `38430710026` passes current documentary scope/state/gate.
Engine/analysis/format were explicitly skipped, not passing tests. Published
`evidence-0018-T000` receipt/archive re-downloaded and verified against native
PR/run/jobs/tag, retained tested ancestry, gate/dependencies, cleanup, GitHub
digests, SHA256 and outer/nested ZIP CRC. Both owned refs remain absent; initial
main/index/worktree are clean at the merge with no open PR or other worktree.
Observed late completion is reconciled here on the ordinary T001 branch.

**0018:T003a delivery recovered (2026-10-14):** sole PR#91 reviewed `7b916915`
MERGED at `5334025a`; full run `38582024166` all11 checks/gate accepted at tested
merge `419a5956` (parents base `07d7b870` + reviewed head). Published prerelease/
nonlatest `evidence-0018-T003a` receipt/assets re-downloaded: GitHub digests and
SHA256 match, outer + 12 nested ZIP CRC pass, native PR/run/jobs/gate/scope/tag
(resolves the exact merge)/cleanup match, both owned refs absent, clean main at
the merge, no open PR. Observed late completion is reconciled on this ordinary
T004 branch, not a bookkeeping PR.

**0018:T004 delivery recovered (2026-10-14):** sole PR#92 reviewed `49fa0746`
MERGED at `480501ea`; full run `38591956291` all11 checks/gate accepted at tested
merge `78f2dc49`. Published prerelease/nonlatest `evidence-0018-T004` receipt/
assets re-downloaded: GitHub digests and SHA256 match, outer + 12 nested ZIP CRC
pass, native identities/tag/cleanup match, both owned refs absent, clean main at
the merge. Observed late completion is reconciled on this ordinary close-out
branch. The human accepted T004's display-scale record without exact numbers.

**M16 close-out (2026-10-14):** the human approved a one-time ADR-0015 exception
(one PR for T005-T007). T005: `dock_settings`/`dock_layout` give a fresh install a
docked layout, never replacing an existing ini (3 CTest cases; fresh/customized/
existing live runs; human persist run). T006: live matrix incl. occlusion, camera/
gizmo/popup exclusions, resize, load/delete lifecycle; KI-0015 minimize bug fixed
in the Vulkan backend (recreate deferral, fence reset after acquire, found by
independent review) and editor loop, zero validation lines over repeated
minimize/restore. Human reported "I ran the pass: everything passes"; DPI proof
rests on that attestation (no exact percentages; human logs show no picks). T007:
convergence record, 0019 bundle (DRAFT). msvc-debug 186/186, Format170. Terminal
delivery of T005-T007 is pending the single PR/CI/receipt.

**0017:T007 delivery recovered (2026-10-14):** PR#90 reviewed2b14b509,
MERGED at07d7b870; full run38569639917 all11 checks/gate accepted. Both owned
refs absent and clean main at merge. Published evidence-0017-T007 receipt/assets
re-downloaded; native identities/tag/tested ancestry/cleanup, SHA256/GitHub
digests and outer/12 nested ZIP CRC pass. Retained14 source hashes match;
state49/scope56/link58 and contract review plus native177/174/Tidy88/Format162
proof inspected. Only observed late completion folds into this ordinary task;
no bookkeeping PR or direct main write. Focused local policy is now delivered.

**T003 local acceptance (2026-10-14):** approved bounded capability and sole
caller/FakeDevice cutover pass real validation-enabled GPU240copies/24frames/
three extents with normal teardown, full six-preset177/174/Tidy88/Format162
and both scoped reviews. Source manifest13 and exact native proof are retained
in the owning T003 archive. Actual staging is coherent; zero suitable
noncoherent types are observed, not a claimed noncoherent execution pass.
T003 terminal delivery is verified: sole PR#89 MERGED atae35a075, full
run38562528464 all11 checks pass, both owned refs absent, clean main at merge;
published evidence-0018-T003 receipt/assets/native identities/SHA256/CRC match.
No editor picking/click/layout or new meaningful editor demo is claimed.

**T002 local acceptance recorded (2026-10-14):** original human PASS reports
cover Hierarchy/Inspector number editing, successful-load clearing, failed-load
preservation and delete/recreate. The reported direct gizmo/window-drag conflict
is corrected with Main's existing title-bar-only movement option. The human's
exact follow-up, **"I confirm it is now working."**, accepts the requested
corrected direct gizmo/title-bar check. Both original and corrected full logs
are inspected through normal shutdown with validation=true on RX7900XTX;
only expected missing-file/first-primitive diagnostics occur, no Vulkan warning.
The owned corrected test process exits0 after a normal close request.

All11 compiled source hashes and the exact corrected Debug executable SHA256
match retained native/GUI provenance. All six configure/build/CTest pass177
Debug/ASan/UBSan and174 Release, zero failures/errors/skips; Tidy88/Format162
pass. Current source-vs-task/approved-plan review finds no selection/lifetime/
caller gap; recorded native mouse-frame smoke proves the failure and correction.
Acceptance evidence is in the owning ledger's archives. T002 terminal delivery
is now verified: PR#88 reviewed8e62e9c merged6e5cefa, full run38551236589 all11
jobs accepted; native published receipt/assets/cleanup/tag/digests/CRC pass.
These observed late facts travel on this ordinary T003 branch, not a bookkeeping
PR. No whole-feature closure, picking/layout or new authoring scope is inferred.


**T001 delivery recovered before selection:** PR#87 MERGED at `5ab9363`,
exact reviewed `7d8533d`; run38438333580 documentary scope/state/gate passes.
Published evidence-0018-T001 was freshly re-downloaded and checked against
native PR/run/jobs/tag, retained tested ancestry, gate/dependencies, actual
owned cleanup, GitHub digests/SHA256 and outer/nested ZIP CRC. Both source
refs absent; initial main/index/worktree clean at merge, one worktree/no open
PR. Observed late[x]/checkpoint facts are carried in this ordinary branch.

Accepted T003/T003a decomposition and nine ordered contracts remain intact;
only T003 is selected. Conditional batching requests do not amend ADR-0015's
one-task/one-PR or /next boundary. Future M17-M25 reservations and the
authoring-before-controller queue stay unchanged.

**M15 COMPLETE recovered:** source/CPU/quality/live and final convergence/DoD
were recorded before PR#85; actual current documentary scope/state/gate,
exact reviewed138169d merge987bb325, owned cleanup and published
evidence-0015-T007 receipt/assets/digests/CRC are now independently verified.
Its late[x]/rollup/checkpoint facts are carried in this ordinary0018:T000 PR,
not an extra closure PR or direct main write. Technical physics contract stays.

**0017:T006 delivery recovered (2026-10-13):** PR #83 MERGED at f3b01e82,
reviewed d5709cf; full run38404578817 passes all 11 checks. Published
evidence-0017-T006 receipt/assets were re-downloaded and verified against
native identities, SHA-256, gate, tested ancestry and cleanup. Both owned
branches absent, clean main matched the merge. Observed late completion
records are carried in this ordinary T006 branch, never a bookkeeping PR.

**0015:T005 delivered (2026-10-13):** approved public ECS components
and sample-local generation-aware PhysicsSync implemented without physics->ECS,
Jolt leakage or serialization changes. Independent real-Jolt CPU smoke passes:
root settles0.48m with scale2/3/4 unchanged, moved support settles-0.52m,
deleted support drops box-19.6493m, generation reuse/reset pass. Focused17
sync cases/262 assertions pass; all six final configure/build/CTest pass166
each Debug/ASan/UBSan and163 each Release, zero failures/skips. Tidy85,
Format158/state49/scope56 pass. Strict Clang initializer failure corrected
without suppression; raw failure/new advisory findings retained. Local
commands/JUnit/source/review plus predecessor#79 native delivery proof in
validation-evidence-t005-2026-10-13.zip. PR #80 observed exact final draft
head after synchronization, then Ready run38396708737 passes all11 checks
at tested merge79b7ca0d (native166/163, no failures/skips). Exact-reviewed
1bb0c2d is MERGED at76ed2f4; source remote/local branch absent, clean main
fast-forwarded. Raw11 artifact ZIPs/workflow/head/jobs/gate/scope/native
JUnit/merge/cleanup in ci-evidence-38396708737.zip. Receipt #81 is MERGED
ataf91f68, exact reviewed36c870d; run38398870476 passes current scope/state/
gate at tested mergec2bb810e. Engine checks were NOT APPLICABLE/skipped,
not passing tests. Native receipt state49/scope56 plus three raw artifact
ZIPs/workflow/head/jobs/gate/scope/merge/cleanup in ci-evidence-38398870476.zip.
Receipt remote/local owned branches absent; clean main fast-forwarded.
T005[x]; T006-T008 remain unstarted. Completion bookkeeping versions the
late receipt proof and idle checkpoint; its own future CI/merge/cleanup
is not asserted here. No runnable/GPU demo or milestone closure is claimed.


**0015:T004 is delivered; closure bookkeeping recovered**: real factory/body operations,
two-layer collision, independent worker pools, shared registration leases,
static/velocity-aware kinematic driving and approved fixed-step/clamp policies.
Standalone real CPU smoke passes: box/sphere settle at 0.48/0.23 m within
3 cm of expected 0.5/0.25; moved static support yields box -0.52 m;
sub-tick/no-early-step, latest kinematic target at x=2, invalid delta,
coexisting world teardown/recreation pass. Fourteen [physics] cases pass
506 assertions on MSVC Debug. Final configure/full build/smoke/CTest passes
all six presets: 149 each Debug/ASan/UBSan, 146 each Release, zero failures/
skips. Tidy83 plus consumer, format155/state49/scope56 and tracked readiness
pass. Original environment/file-lock/analysis failures and corrections,
advisory reports and native/JUnit/source proof are retained in the current
sanitized validation-evidence-t004-2026-10-13.zip (119 files, CRC checked).
Earlier archive versions committed at 112ecf9/pushed0796491 included an
overbroad environment dump with PI_TOOL_BRIDGE_TOKEN; sanitizing the current
file does not erase prior Git history or invalidate the credential. Actual
host restart is now verified: PID22368/listener61983 absent; replacement
OMP PID19360/server50424 created after exposure. Per-server random bearer
authority ended with the old host. PR #75 is CLOSED; its local/remote branch
is preserved/quarantined. Sanitized final content transferred from observed
main d4ae321 onto feature/0015-jolt-backend-clean without unsafe ancestry.
Cancelled run38378320406 proof remains historical, not passing acceptance.
Fresh full protected CI run38389162824 passes all11 checks; PR #76 MERGED
at8f7194e with exact reviewed74a93ff. Owned source local/remote branch absent,
clean main fast-forwarded. Raw11 artifacts/native JUnit149/146/gate/scope/
workflow/head/job/log/merge proof retained in ci-evidence-38389162824.zip.
Initial successful38387217692/cancelled draft38387217736 race and blocked
native merge are preserved in ci-evidence-38387217692.zip; final Ready
followed observed completed draft38389130079, not a bypass. Documentary
PR #77 MERGED at67d202e, exact reviewed9b93de7; run38391140145 passes
scope/state/quality-gate at tested merge00b6af79. Engine matrix/Tidy/Format
were NOT APPLICABLE/skipped, not passing tests. Receipt local/remote owned
branches absent; clean main fast-forwarded. Raw three artifacts/native
workflow/head/jobs/log/gate/scope/merge/cleanup proof retained in
ci-evidence-38391140145.zip; publication/security/review diagnostics in
validation-evidence-2026-10-13.zip. T004[x]; T005-T008 unstarted. Completion
bookkeeping PR #78 is MERGED at f51feee, exact reviewed05bf272; its own
run38391742849 passes scope/state/quality-gate at tested mergeff1cc64c.
Native state49/scope56 logs and three raw artifacts are retained in
ci-evidence-38391742849.zip (16 files, CRC pass). Engine matrix/Tidy/Format
were NOT APPLICABLE/skipped, not passing tests. Owned closure local/remote
branches are absent; clean main matches origin/main. This invocation only
publishes that recovery proof and reconciled checkpoint; its own receipt
CI/merge/cleanup is not asserted in advance. No ECS/sync/GPU demo is claimed.

Recovery verified the eight current T004 code/CMake/test hashes against retained
validated source and inspected all six final native JUnit reports (149/146,
zero failures/errors/skips). The current real `[physics]` executable again
passes 14 cases/506 assertions. Bridge lifecycle/authentication proof and this
recovery evidence are retained in security-recovery-t004-2026-10-13.zip.
The new shutdown/replacement proof and repeated real physics smoke pass
are retained in clean-publication-recovery-t004-2026-10-13.zip. No old
credential dump extracted or full local matrix rerun is claimed.

**0015:T003 is delivered**: approved public
BodyHandle/MotionType/BodyDesc/BodyTransform/abstract PhysicsBackend and PUBLIC
include directory, without concrete factory/simulation/ECS changes. Both
independent header consumers compile/link/run on all six presets. Full native
configure/build/CTest passes: 135 each Debug/ASan/UBSan, 132 each Release,
zero failures/skips. Tidy passes 81 TUs plus both consumer TUs; formatting
passes 151 files; state49/scope56 pass. New advisory API advice and the
classifier's original tool-deadline failure are retained, not suppressed.
Local evidence: validation-evidence-t003-2026-10-12.zip in the owning bundle.
PR #72 full current-head run38277590926 passes all 11 checks at reviewed
2c9e34510f5acfa604bf606f03ee87b1b2d21bb2/base e6ad4283, tested merge eef75d45.
Actual CI six configure/build/CTest jobs match the local 135/132 counts;
tidy81/format151/state49/scope56 and full gate pass. Raw 11 artifacts/native
workflow/log/job/head/JUnit/gate/scope proof is retained in
ci-evidence-38277590926.zip (CRC checked), versioned through receipt PR #73.

Source PR #72 is MERGED by etherhum at 06b05cb1 (2026-10-12 19:48:43Z),
reviewed source head unchanged. Receipt PR #73 is MERGED at 97672954
(2026-10-13 08:59:52Z), exact reviewed a9fbd647; run38372908159 passes
scope/state/quality-gate at tested merge 1c60351e. Engine matrix/tidy/format
were explicitly NOT APPLICABLE, not passing tests. Native receipt artifacts/
workflow/head/job/gate/scope/merge proof are retained in
ci-evidence-38372908159.zip; recovery state49/scope56/native commands in
validation-evidence-t003-2026-10-13.zip. Source/receipt remote/local owned
branches are absent; clean main was fast-forwarded. Completion-bookkeeping
PR #74 is MERGED at d4ae321 with run38373464722 scope/state/quality-gate
passing and owned cleanup observed. T004 is now selected; T005-T008 unstarted.

**0015:T003 was selected** from the first incomplete M15 ledger item after
recovering completion-bookkeeping PR #71: MERGED at e6ad4283, reviewed head
45d5e564, run38272002345 scope/state/quality-gate pass; engine/analysis/format
are explicitly not applicable. Its owned local/remote branch is absent.
Initial worktree/index were clean on main; no open PR or competing selected
task was observed. No preceding implementation is repeated.

**0017:T005 is delivered** through instruction PR #69 (95886f6) and evidence
receipt PR #70 (78690d2), both exact-reviewed-head native merges without final
end approval after actual applicable CI. Full run38269422344 at 9ce5218 passes
all 11 checks, including six configure/build/CTest presets and ASan/UBSan.
Documentary run38271504357 at 83b8291 passes scope/state/quality-gate; engine
jobs are explicitly NOT APPLICABLE, not passing tests. Raw native artifacts,
logs, head/job/JUnit/gate/scope/merge proof are versioned in the owning bundle.
Both owned source/receipt remote/local branches are absent; clean main was
fast-forwarded. All approval/acceptance/review/protected-CI/exact-head and
same-task receipt/one-task guards remain binding. Completion bookkeeping
PR #71 is MERGED at e6ad4283 with its own passing lightweight CI and cleanup.

**0015:T002 is delivered** in source PR #67 (eea44eb) and receipt PR #68
(084cb11). Source run38263287906 passes all 11 checks at e52e941;
receipt run38268441158 passes scope/state/gate at 5e732e0, with nonapplicable
engine jobs skipped, not passed. Both exact reviewed heads merged; owned
remote/local source/receipt branches are absent. Raw source and documentary
CI/merge proof are versioned in the 0015 bundle. Physics
T005-T008/ECS sync/demo remain unstarted; T004 is now selected.

**0017:T001-T004 are delivered** under their approved requirements and
observed source/proof delivery in PRs #64/#65. Full run38252478379 at
`b888550` passes all 11 checks; documentation-only run38254757185 at
`a6acbd3` passes scope/state/gate with builds/analysis/format not executed.
Both runner services use NETWORK SERVICE and isolated workspaces; actual
build overlap and both eight-worker caps are retained in the 0017 archives.
Main requires strict Actions-app quality-gate without bypass; source and
evidence-receipt remote/local owned branches are absent. Owning tasks hold
raw proof and timing caveats. Closure bookkeeping PR #66 is MERGED at
d63157b with its own scope/state/quality-gate pass in run38255545431;
nonapplicable engine checks were skipped, and its owned branches are absent.

**0015:T001 is delivered** at `5950629` on feature/0015-physics-foundation,
PR #63 is now MERGED at 6cdcd93 after the new human-authorized exact-head
native delivery, with its remote/local 0015 branches removed. All nine
approval-head checks pass in run 38238044364; final receipt-head checks pass
in run 38241199538. No physics code was added.
Original CI artifacts and local state/49-fixture/67-link evidence are versioned in the
0015 bundle. Later completion/idle receipts do not backdate that CI result.
The human explicitly approved all three scopes on 2026-10-12; T001 owns
the exact receipt and ADR-0013 indexes integration. No physics code started.

Publication reconciliation (2026-10-12): `gh pr view 62` reports MERGED at
10:30:11Z, merge `55b331f0ab362eb6876070f63bb36779383beff9`;
`gh pr checks 62` reports all nine checks passing at head `30eaa73` in run
38233586078. `git ls-remote origin refs/heads/main` confirms the merge hash.
This corrects the prior OPEN/unmerged dashboard, not historical receipts;
no automatic merge or engine implementation was performed.

The human authorized completion of manually checked milestones before M15
on 2026-10-12, accepting the missing historical captures rather than
claiming they were performed. This extends the earlier M5-only waiver to
the M8/M9 historical capture requirements; future verification is unchanged.
For M14 the human explicitly selected **Full workflow manually verified**:
import/render/save/reload, the same mesh, clean Vulkan validation, and
repeated loading with one upload. The owning ledgers retain this human
attestation; no new agent GPU observation or raw session evidence is claimed.
