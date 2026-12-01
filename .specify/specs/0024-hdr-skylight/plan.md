# Plan: 0024 - HDR skylight (M22 / Phase 12e-skylight)

Status: VALIDATION_PENDING (2026-12-01; M22 closes when PR#148 is verified MERGED) — see tasks.md for the delivered tasks and the T007 convergence; the technical design is approved as [ADR-0023](../../../docs/decisions/ADR-0023-hdr-skylight.md) (2026-11-28). T000 re-split the draft: T001 and T001a (the RHI), T003 and T003a (the build and the shader integration); IDs T000-T007 and R1-R10 are preserved. Prepared by 0023:T006.

## Authority and starting boundary

[Spec](spec.md) owns R1-R10; [ADR-0016](../../../docs/decisions/ADR-0016-scene-authoring-priority.md) owns the product-priority amendment. [Tasks](tasks.md) is the only atomic ledger. [Research](research.md) records the 2026-11-09 source baseline (main `42f1c75`), the consequences M21 hands over, the candidate options and the measurement scenarios. This bundle was prepared by 0023:T006's handoff duty from the approved M22 reservation; Main owns global-document integration.

It builds on delivered contracts: the scene renderer and tabs of [ADR-0020](../../../docs/decisions/ADR-0020-editor-lit-scene-rendering.md) (one frame state, device-global lights/shadow map/clusters, one shadowed view per frame, `R8G8B8A8_SRGB` targets with an entity-id attachment), the asset kinds, resident caches and caps of [ADR-0021](../../../docs/decisions/ADR-0021-textured-pbr-material-assets.md) (no unload, 256 materials, 1024 textures, the RGBA8 texture path), the project catalog, sidecar identity and import of [ADR-0019](../../../docs/decisions/ADR-0019-project-assets-static-import.md) and [ADR-0011](../../../docs/decisions/ADR-0011-asset-identity.md), the preview renderer, transient loads and browser of [ADR-0022](../../../docs/decisions/ADR-0022-asset-browser-placement.md), the history and hierarchy contracts of [ADR-0018](../../../docs/decisions/ADR-0018-editor-authoring-essentials.md), picking of [ADR-0017](../../../docs/decisions/ADR-0017-viewport-picking.md), the RHI boundary of [ADR-0003](../../../docs/decisions/ADR-0003-renderer-rhi-abstraction.md) and the render-graph synchronisation of [ADR-0006](../../../docs/decisions/ADR-0006-render-graph-synchronization.md). The known limits KI-0001/0003/0004/0008/0010/0018 and TD-0007/0008 apply.

## Fresh-session recovery

1. Read the constitution and injected repository instructions, PROJECT_STATUS checkpoint, MILESTONES execution index, this feature's spec and the selected task record. Follow the existing `/next` protocol and ADR-0015.
2. Verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015 2026-10-15 amendment). A missing/unmerged predecessor keeps that task selected. M21's terminal delivery (the PR that carries 0023:T006 and this bundle) must be verified first.
3. Create the ordinary owned **0024:T000** branch; reconcile only observed M21 `[x]`/index/checkpoint facts there (never a bookkeeping PR), then run `pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json`.
4. Execute only the first incomplete task. T000 (research, decision packet and the human decision, a new ADR) ends after its own delivery; once its delivery is verified the next task is **T001**, never a later one.

**Gate:** T001+ cannot start until T000's delivery is verified. If an approved approach does not fit a bounded task, revise the decomposition under the repository task protocol; do not hide new systems in a later task.

## T000 decision packet and architecture gate

Minimum packet, based on actual source and official references rather than guesses (the research file lists the facts and the candidate options per area; T000 re-verifies them against the then-current source). Each item is one decision area of the spec's Architecture approval boundary:

- **Source format, decoder and dependency.** Radiance `.hdr` (stb's decoder is compiled in and unused), OpenEXR (a new dependency), or both; what the importer accepts and refuses; the content source and its recorded license; `.gitattributes`, repository growth and Git LFS (none is used today).
- **Asset form.** A new `AssetKind` versus a texture role; the sidecar spelling and importer name; an optional `.environment.json` for settings (as `.material.json`); how the catalog, the browser kind filter, `viewport_accepts_asset`, `PreviewKey` and `AssetManager::PreviewScope` see it; an older binary reading an unknown kind.
- **GPU resources and processing.** Float format (RGBA16F versus RGBA32F), equirect versus cubemap, the diffuse representation, the prefiltered specular chain and the BRDF term, who filters (CPU at import, GPU compute, graphics passes) and when, disk caching, sizes and memory against the 134.48 MiB baseline and the 64 MiB shadow map, destruction through the deferred queue.
- **Public RHI.** Float/cube/mip/storage-image/registered-image calls, every `Device` implementer and fake (`VulkanDevice`, `NullDevice`, `CountingDevice`, `FakeDevice`) and `CommandList`, the compute synchronisation owner (KI-0003, ADR-0006), `ResourceState` additions, `to_vk_format` duplication.
- **Binding and parameter delivery.** Set-0 binding 7+ and the pool change (device-global like the shadow map) versus bindless slots; a buffer for intensity/orientation (the 128 B push constants are full, KI-0004); the non-instanced permutations of `pbr_demo`/`textured_mesh_demo`; the hand-kept layouts.
- **Preview environment.** Keep the 0023 isolation (no device-global writes) with its own small environment, a shared default or none; thumbnails of metals.
- **Authoring and persistence.** Component versus scene-level entry versus project setting; fields; scene-schema impact (additive optional entry, KI-0008's `Transform` rule); history (`EnvironmentEdit` with drag coalescing); the Inspector or Scene-panel entry; unresolved-asset behavior.
- **Exposure, colour pipeline and sky.** The in-shader ACES with a manual exposure scalar versus an HDR intermediate and a tone-map pass (both tabs, the previews, the three lit samples); the no-environment fallback; the unlit Viewport tab; an optional background pass.
- **Content, validation, measurement.** The licensed sample environment, the CPU test contract, the live protocol, the regression policy (the lit samples, both tabs, M16-M21) and the measurement scenarios as unmeasured hypotheses with real later scenarios (`docs/performance/asset-browser-baseline.md` and `textured-material-baseline.md` are the comparison baselines; TD-0007 lists the gaps).
- Enumerate concrete affected files/interfaces and any needed amendments to ADR-0003/0009/0020/0021/0022. Keep generic engine APIs free of editor concepts. Give every mutation and resource exactly one owner. Any dependency is its own approval.
- Present alternatives, recommendation, rejected options, consequences, revisit criteria; ask for explicit human disposition per decision area, in plain product terms (the human asked for plain-language explanations in 0020-0023 and delegated some engineering choices to "what a real engine like Unity or Unreal does"; record each answer exactly).

**Gate (satisfied by the recorded approval and T000's verified delivery):** T001+ start only after T000's delivery is verified. The human's answers and Main's resolutions are in the [tasks receipt](tasks.md#t000-architecture-approval-receipt); the decisions, bounds and revisit criteria are in [ADR-0023](../../../docs/decisions/ADR-0023-hdr-skylight.md). A needed RHI change, dependency, scene-schema or ownership change outside ADR-0023, or an open bound that cannot be met, returns to human disposition. The packet's recommendation for D3 (CPU filtering) was not selected: the human chose GPU compute, kept as the documented fallback.

## Implementation boundaries (approved by ADR-0023; T000 re-split)

Behavioral test contract common to all tasks: CPU tests are ImGui-free and use `CountingDevice`/`NullDevice` or a stricter fake that detects an unknown or repeated destroy; permanent tests cover behavior and boundaries (reference values for decode, the diffuse projection and half conversion, degenerate and non-finite inputs, cap and failure paths, a single undo step per edit, persistence round trips, an unresolved asset), never wiring or constants. The GPU filtering maths cannot run in CI (KI-0001): it is checked by a CPU reference in `tests/` against analytic cases and compared with the GPU result live on real hardware (ADR-0023 section 9), which is mandatory evidence, not optional.

### T001 - Sampled image, RGBA16F and the device-global environment binding (RHI, first half)
`Format::R16G16B16A16_SFLOAT` with the format-feature query, `Device::create_sampled_image`, `bind_environment`, `update_environment`, set-0 bindings 7-9, pool entries, constants, the always-valid placeholders, every `Device` implementer and fake, the Vulkan backend, CPU tests with the stricter fake and a throwaway real-GPU smoke with validation on; no compute call, no asset, shader or editor change.

### T001a - The compute side of the RHI (storage views, subresource transitions, the blocking compute job)
Storage-image descriptors and pool entry, sampled-input visibility for compute (a job-only binding range or a second set, chosen and recorded), the subresource-range `transition_image`, the compute-readable sampled state, `Device::run_compute_job`, every implementer and fake, CPU tests and a throwaway real-GPU smoke (a known pattern written and read back) with validation on; no environment shader.

### T002 - Environment asset kind, decoding and content
`AssetKind::Environment`, the sidecar and `environment_hdr` importer, `decode_hdr_image` with every refusal, `AssetManager::resolve_environment`, the browser's fourth kind and CPU-tone-mapped thumbnail, the CC0 sample environment with its recorded license, `.gitattributes`, and the CPU tests; no GPU environment resource, no shader, no authoring.

### T003 - GPU environment build, CPU diffuse projection and the resource owner
The compute shaders and pipelines in `engine/scene_renderer` (equirect to source cube with mips, the roughness-prefiltered chain, the BRDF lookup), the orchestration through `Device::run_compute_job`, the CPU SH projection and half conversion, `EnvironmentParams`, `EnvironmentMap`, the CPU reference and the live GPU-versus-reference comparison, the disk-cache technical-debt entry; no fragment-shader integration.

### T003a - Shader integration and renderer inputs
The three bindings and the IBL branch in `textured_mesh.frag.slang` (replacing the constant ambient only when `has_environment`), `FrameInput`/`upload_environment`, `begin_frame` binding, the preview-rig bypass, `validate_descriptor_binding`, every permutation, the no-environment equality proof and the lit-sample smoke; no authoring, no background pass.

### T004 - Authoring and persistence (no separate exposure control)
`scene::EnvironmentSettings`, the optional scene-root `environment` entry (version 1), `EnvironmentEdit` with drag coalescing, the Scene-panel "Environment" section, the environment drop, the editor `EnvironmentState` (resolve, build, bind, release), the unresolved-asset fallback with one diagnostic, and the CPU tests.

### T005 - Visible background and browser/preview finish
The opt-in background pass in the Renderer tab, the preview isolation proof and the budgets, polish of the thumbnail and drop feedback, and the CPU tests of any request/cache logic changed.

### T006 - Live acceptance
The complete live matrix below with real logs, the approved measurements and the required behavioral regressions. Bounded corrections only; no new mechanism.

### T007 - Convergence and next reservation
Code vs Spec vs Plan vs Tasks/ADRs and the full DoD, the self-demo and the documentation-only M23 (0025 spotlights) bundle with its own research/approval first task. The handoff carries what M22 leaves for M23 (the GPU light ABI and culling with the environment present, the one-shadowed-view limit, the exposure/tone-map decision, the preview environment).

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

Add local compiler/Release/sanitizer/analysis checks for affected configuration, memory/UB, diagnostic or performance risks (GPU-resource ownership, a new RHI surface, descriptor and pool changes, shader changes that recompile every permutation and compute-pass synchronisation are such risks; the Windows ASan exception-cleanup pattern of TD-0005 applies to any new throwing code), recording the reason. Full current-head protected CI still runs the six presets, Tidy, Format and mandatory state/scope/gate. Add behavioral tests for the CPU-testable parts; source scans, constant/default assertions or mocks do not prove behavior. GUI-only behavior is V-GUI.

### V-GUI — Real editor scenarios and logs

From the repository root in the documented developer/runtime environment, launch `& .\build\msvc-debug\editor\aurore_editor.exe [--project <dir>]` on real Vulkan hardware with validation enabled (use temp project copies so the repository is not written). Record revision, build, GPU/driver, OS, display scale, rendered extent, project folder and settings state. Capture complete editor/stdout/stderr/Vulkan logs and inspect them through clean shutdown. Matrix:

1. Load: choose an environment asset in the editor; a malformed, missing or unsupported file fails with one diagnostic and changes nothing; the browser lists the asset as approved.
2. Diffuse: a diffuse object is lit by the environment (and by nothing else, with the sun off); its shading changes with the environment's content, orientation and intensity.
3. Specular: a smooth and a rough dielectric and a metal show roughness-dependent reflections of the environment; metals are no longer dark; the HDR/exposure path behaves as approved (bright regions are not clipped before tone mapping).
4. Authoring and persistence: edit intensity and orientation (one undo step each; undo/redo), save, quit, relaunch with the same `--project`, load: the same environment, settings and lighting; a scene without an environment loads unchanged with the current fallback.
5. Regression (in each tab): picking, gizmos, framing, orbit, import, duplicate, undo/redo, the menus, M20 material authoring, M21 browser/previews/placement, lights and the sun's shadow, resize, three minimize/restore cycles per tab and display-scale behavior as the M16-M21 matrices; the existing lit samples run; caps and memory-heavy sessions fail or recover with a diagnostic and no leak.
6. Measurement: the approved scenarios (environment cost per frame, processing time and memory, descriptor and resident consumption, preview cost with an environment), recorded with the exact environment (only what is actually measured).

Expected: all R1-R8 outcomes, no crash/assert/dangling access, clean actual Vulkan validation and no unexplained editor errors; deliberate failure diagnostics are retained and identified. Report only measurements actually performed.

## Per-task evidence and terminal delivery

Follow [ADR-0015](../../../docs/decisions/ADR-0015-single-pr-task-delivery.md) (2026-10-15 amendments) and the [toolchain delivery record](../../../docs/setup/toolchain.md#one-pr-delivery-record). Each atomic task has one owned draft-to-Ready PR containing its code/contracts/local evidence; record the actual PR before final CI. Record dates, revision/environment, exact commands/scenarios, observed outcomes and approvals/reviews concisely. Use truthful `[v]` pending-terminal snapshots only after actual required acceptance; native current-head CI and the exact-reviewed-head protected merge with owned cleanup are required before `[x]`. The delivery line (PR, heads, run id) is folded in by the next ordinary task's PR, never a bookkeeping PR.
