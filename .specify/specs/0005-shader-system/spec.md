# Spec: 0005 — Shader System (M5)

Status: COMPLETE (2026-10-12) — delivered M5 plus explicit historical capture waiver; T017 convergence/CI delivery recorded in tasks.md. No capture result is claimed.

## As-delivered amendment (2026-10-06)

Authorized documentation reconciliation: original R2 and the summary
required reflection-generated descriptor layouts. M5 T015 instead
delivered hand-maintained named binding constants validated against
shader reflection at startup, with recorded positive/negative mismatch
verification. Dynamic layout generation was not delivered and is deferred.
R2/acceptance now record that boundary; this does not claim the amendment
was approved at the time of M5.

## Acceptance recovery (2026-10-09)

T012 records genuine real-hardware manual rendering and GLSL/SPIR-V
substitution evidence, but explicitly states that the original RenderDoc
capture comparison was not performed. During the resumed audit the human
initially selected **“Maintenir la capture requise”**. In the subsequent
continuation conversation on 2026-10-09, after the remaining checks and
tradeoffs were listed, the human explicitly superseded that choice:
**“Pour M5 oui c'est bon j'accepte de renoncer”**.

This approval waives only the historical M5 RenderDoc baseline comparison.
The absence of that comparison is accepted, not converted into a passing
capture result. R7's manual visual-parity evidence in T012 and the Vulkan
validation requirement remain unchanged; no new GPU run is claimed.
T012b records this disposition. At that receipt T017's convergence and
dependent milestone closure remained separate pending work; M14's live
checks and M15's approval were not waived or approved.

2026-10-12 continuation: the human authorized completion of manually checked
milestones before M15 and accepted missing historical captures. T017 now
reconciles the delivered requirements/evidence without repeating rendering
implementation or historical tests. M8/M9 own the extended capture waiver;
M14 owns the separately confirmed full manual workflow. This does not approve
M15 or change future capture/validation requirements.


## Summary

Build a real shader system (Phase 5 per `ROADMAP.md`) on top of the M3
render graph and M2/M3 RHI: a build-time Slang-to-SPIR-V compilation
pipeline (per ADR-0007), reflection-based validation of hand-maintained
descriptor layouts, `#define`-based permutations, on-disk caching with
dependency-aware invalidation, and Debug-only hot reload. Port the
existing M2/M3 GLSL shaders to Slang as part of this work, retiring the
current hand-compiled, checked-in `.spv` model.

## Motivation

M3's spec explicitly deferred "shader reflection/hot-reload/
permutations (Phase 5)" as a non-goal, and `ROADMAP.md` places Phase 5
(Shader System) immediately after Phase 4 (Resource Lifetime
Correctness, done as M4) and before Phase 6 (Materials). Materials
(Phase 6) will need multiple shader variants (permutations) and a way
to bind per-material parameters — both require a real shader system to
exist first, so M5 is a hard dependency for M6 per the roadmap's
dependency spine.

## Requirements

- R1: A build-time shader compilation step invoking `slangc` (Slang,
  per ADR-0007) to compile `.slang` source files to SPIR-V, integrated
  into the CMake build (not a manual/checked-in-`.spv` step as in
  M2/M3).
- R2: Reflection data is extracted per compiled shader (via `slangc
  -reflection-json`, per research.md) and consumed at startup to validate
  hand-maintained descriptor binding constants; mismatches fail loudly.
  Reflection-generated layouts remain deferred (amendment 2026-10-06).
- R3: A permutation mechanism: shaders declare permutation keys (a
  small, explicit metadata format — see plan.md), and the build step
  compiles one `.spv` per combination of key values actually requested
  by engine code (not a full unconstrained cartesian product unless
  that is genuinely what's requested).
- R4: On-disk caching of compiled artifacts (`.spv` + reflection JSON)
  in the build tree, with invalidation driven by source content/mtime
  and by a depfile capturing transitively-imported Slang modules (per
  research.md), so edits to shared/imported modules correctly
  invalidate every dependent shader.
- R5: Debug-only hot reload: a file watcher on the shader source
  directory triggers recompilation of changed shaders at runtime (via
  the same offline `slangc` invocation, not the Slang Compiler API —
  see research.md and ADR-0007's "offline only" decision); successful
  recompilation swaps the affected pipeline for subsequent frames,
  failed recompilation logs an error and keeps the previous working
  pipeline (never a crash, never a silently broken frame).
- R6: No Slang types (compiler types, reflection types) appear in the
  shader system's public interface consumed by the render graph or
  gameplay-facing code — mirrors ADR-0003's rule for the RHI and M3's
  render graph. The running engine binary does not link the Slang
  compiler/runtime (see research.md); only build tooling and the
  Debug-only hot-reload watcher shell out to `slangc`.
- R7: Port the four existing M2/M3 shaders (`triangle.vert/.frag`,
  `textured_mesh.vert/.frag`) from GLSL to Slang, verified to produce
  functionally identical rendering output in the existing
  `triangle_demo` and `textured_mesh_demo` samples.
- R8: Retire the current model of checked-in `.spv` files under
  `shaders/`; compiled artifacts live in the build tree (per R4), not
  the source tree. Only `.slang` source is checked into version
  control going forward.
- R9: Validation layers remain enabled unconditionally in Debug builds
  (same standard as M2/M3); zero unexplained validation warnings caused
  by this milestone's changes.

## Non-goals (explicitly out of scope for this spec)

- Materials/material data model (Phase 6) — M5 only builds the shader
  *compilation and reflection* infrastructure that Phase 6 will need;
  it does not add a material abstraction.
- Full PBR/lighting (Phase 7/8) — the ported shaders remain the same
  unlit/minimally-lit shaders M3 already had; only their language and
  build pipeline change.
- Runtime shader compilation via the Slang Compiler API in the shipped
  engine (see research.md — offline `slangc` invocation only, even for
  hot reload).
- Full generics-based/interface-based permutation-free shader variants
  — M5 uses straightforward `#define`-driven permutations (see
  research.md); Slang's more advanced generics/interfaces system is not
  required here.
- Cross-API shader targets (HLSL/MSL/WGSL output) — Aurore targets
  Vulkan/SPIR-V only (per ADR-0001), so Slang's multi-target capability
  is not exercised beyond SPIR-V.
- Shader hot reload in Release builds — Debug-only, per R5.
- A shader graph / node-based authoring tool — out of scope entirely;
  shaders remain hand-written `.slang` source.

## Open questions (require human decision before/while implementing)

None currently outstanding — the one CRITICAL question for this
feature (shading language choice) was resolved via ADR-0007 (human
decision, 2026-08-26: Slang). Any new question surfaced during
implementation must be raised before proceeding, per AGENTS.md
Section 8.

## Acceptance criteria

- `cmake --build` produces `.spv` artifacts for all engine shaders from
  `.slang` sources with no manual step, and no `.spv` files remain
  checked into `shaders/` in version control.
- `samples/triangle_demo` and `samples/textured_mesh_demo` render
  identically (visually) to their M3 baselines using the ported Slang
  shaders, confirmed by the manual rendering and GLSL/SPIR-V substitution
  recorded in T012. The additional historical RenderDoc capture comparison
  is waived by explicit human approval on 2026-10-09; it was not performed.
- Reflection JSON is generated per compiled shader and consumed by
  startup validation of hand-maintained descriptor bindings; a mismatch
  is rejected rather than silently rendering (amended R2).
- Editing a `.slang` file while a Debug sample is running and
  triggering a rebuild-and-reload results in the visual change
  appearing without restarting the sample; a deliberately-introduced
  compile error in that same workflow logs an error and leaves the
  previous frame rendering correctly (no crash).
- Re-running the build with no source changes does not recompile any
  shader (cache hit verified, e.g. via build log/timestamps); touching
  an imported/shared Slang module correctly invalidates and recompiles
  every shader that imports it.
- Zero Vulkan validation warnings introduced by this milestone.
- Unit tests cover what is reasonably testable without a GPU/without
  invoking the real `slangc` binary in CI (e.g. permutation
  combination enumeration logic, cache invalidation decision logic
  given hand-constructed mtimes/hashes, reflection-JSON parsing against
  a fixed sample JSON fixture) — consistent with the same
  GPU-in-CI limitation documented for M2/M3 (`docs/known-issues.md`
  KI-0001).
