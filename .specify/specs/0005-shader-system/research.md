# Research: 0005 — Shader System (M5)

## Shading language choice

See ADR-0007 for the full options analysis and decision (Slang,
compiled offline to SPIR-V via `slangc`). Summary: Slang was chosen
over GLSL and HLSL because its reflection API and module system
directly satisfy M5's reflection/permutation requirements, it is now
Khronos-governed and shipped in the Vulkan SDK, and it is what
Khronos's own current Vulkan tutorial and the updated Sascha Willems
samples use. Confirmed present in the project's already-installed
Vulkan SDK: `C:\VulkanSDK\1.4.357.0\Bin\slangc.exe`, version
`2026.13.1`.

## Compilation model: offline vs runtime

Slang supports both an offline CLI compiler (`slangc`) and an
in-process Compiler API (`slang::createGlobalSession` etc.) for
runtime compilation. Decision: **offline only** for M5 — shaders are
compiled to `.spv` as a build step (invoked from CMake), not compiled
by the running engine. Rationale:
- Matches Aurore's current model (M2/M3 shaders were pre-compiled
  `.spv` checked in); M5 automates that step rather than replacing the
  model.
- Avoids linking the Slang compiler/runtime into the shipped engine
  binary — smaller attack surface, smaller binary, no runtime
  compilation failure modes in a running application.
- Hot reload (a stated M5 requirement) does not require runtime
  compilation via the Compiler API: it only requires (a) a file
  watcher on shader source directories, (b) re-invoking `slangc` as a
  subprocess when a watched file changes, (c) re-loading the resulting
  `.spv` and rebuilding the affected pipeline. This keeps the "offline
  only" property while still delivering hot reload during development
  (Debug builds only — see plan.md).
- Reflection can be obtained either from the Compiler API (querying
  `slang::ProgramLayout` after an in-process compile) or by asking
  `slangc` to emit a reflection JSON sidecar (`-reflection-json`).
  Emitting the sidecar keeps the runtime engine free of any Slang
  compiler dependency (see below) while still giving the engine
  structured reflection data to consume for descriptor-layout
  generation.

Consequence: the running Aurore engine binary needs **zero** Slang
compiler/runtime linkage. Only the build tooling (and a small
dev-only hot-reload watcher process, itself just shelling out to
`slangc`) touches `slangc`. This is a stronger isolation than a naive
Slang integration and keeps `engine/rhi`'s "no Vulkan types leak
through the RHI" spirit consistent for the new "no Slang types leak
through the shader system's public interface" boundary.

## Reflection format

`slangc` can emit reflection data as JSON via `-reflection-json
<path>` alongside `-o <path>.spv`. The JSON includes per-entry-point
parameters, binding indices/sets, and type layout — sufficient to
generate descriptor set layouts / validate against the existing M3
bindless descriptor model without hand-maintaining binding indices in
C++.

Schema notes (captured empirically via real `slangc` runs, T004): the
document has a top-level `"parameters"` array (global-scope resources,
e.g. `[[vk::push_constant]]` blocks) and an `"entryPoints"` array, each
with its own `"parameters"` array (per-entry-point resources and
varying inputs/outputs). Each parameter has a `"binding"` object whose
`"kind"` field is one of `"descriptorTableSlot"` (ordinary
descriptor-set resources — `"space"` is only present when non-zero,
`"index"` is the binding), `"pushConstantBuffer"` (size/offset must be
read from the parameter's `type.elementVarLayout.binding`, not the
outer binding object), `"uniform"` (Slang's legacy/ordinary
per-entry-point uniform — unused by Aurore's shaders), or
`"varyingInput"`/`"varyingOutput"` (vertex attributes / fragment
outputs — not descriptor resources). Resource parameters have
`type.kind == "resource"` with a `"combined"` boolean (true for
combined image/samplers) and a `"baseShape"` string (e.g.
`"texture2D"`); constant-buffer-backed parameters have
`type.kind == "constantBuffer"`.

**Dependency decision (T004, 2026-08-26, human-approved):** parsing
this JSON uses **nlohmann/json** (added to `vcpkg.json`), chosen over
hand-rolling a JSON parser (unjustified maintenance/correctness risk
for a solved problem — escaping, numbers, unicode edge cases) or
simdjson (a high-performance streaming parser aimed at large
read-heavy workloads; reflection JSON here is a few KB, parsed once
per shader compile — the performance case for simdjson does not apply
and its API is less ergonomic for this use case). nlohmann/json is
not exposed in any `engine/shader_system` public header — only
`reflection_json.cpp` depends on it (kept a `PRIVATE` link in
CMake), consistent with R6's "no leaking implementation types through
the public interface" rule.

## Permutations

Slang shaders can use ordinary preprocessor `#define`-driven
permutations (compiled once per combination via multiple `slangc`
invocations with different `-D` flags), same approach as GLSL/HLSL
engines commonly use, since Slang does not require abandoning
preprocessor-driven permutations for its more advanced generics
system. M5 scope: preprocessor-defined permutation *keys* declared in
a small metadata block per shader (see plan.md), each key with an
enumerated set of values; the build step enumerates the cartesian
product and compiles one `.spv` per combination, named
deterministically (e.g. `textured_mesh.frag.USE_ALPHA_TEST=1.spv`).
Full generics-based permutation-free shader variants are a
possible future refinement, not required for M5 (documented as a
non-goal).

## Caching

Compiled `.spv` + reflection JSON are written to a build-tree cache
directory (not the source tree — unlike M2/M3's checked-in `.spv`
files, which this milestone retires). Cache invalidation: a compiled
artifact is considered stale and recompiled if the source `.slang`
file's mtime (or content hash — see plan.md for the chosen approach)
is newer than the cached artifact, or if the compiler flags/
permutation defines used to produce it differ from the current
request. `slangc` also supports emitting a depfile (`-depfile`)
listing transitively `import`-ed modules, which is used so that
editing an imported module invalidates every shader that imports it,
not just the top-level file.

## Hot reload

Debug-only feature: a lightweight directory watcher (Windows
`ReadDirectoryChangesW`, already indirectly available via existing
platform-layer patterns — see `engine/platform`) monitors the shader
source directory; on a relevant file change, the affected shader(s)
are recompiled via the same offline `slangc` invocation used at build
time, and if compilation succeeds the render graph is notified to
swap the pipeline for the next frame. If compilation fails, the
previous working `.spv`/pipeline is kept and an error is logged —
never a crash or a silently broken frame.

## Matrix layout and `mul()` operand order (T012 finding)

A real visual regression was found and fixed during T012's manual
validation: `textured_mesh_demo`'s cube rendered as a degenerate,
heavily clipped shape (not a cube) even though the shader compiled
cleanly and produced zero Vulkan validation warnings. Root-caused by
inspecting `slangc`'s `-target glsl` output (much easier to reason
about than SPIR-V disassembly for this purpose) for
`textured_mesh.vert.slang`:

- `slangc`'s `-matrix-layout-row-major`/`-matrix-layout-column-major`
  command-line flags do control the storage decoration as expected
  (confirmed via both SPIR-V disassembly and generated GLSL's
  `row_major`/`column_major` qualifiers - flipping the flag reliably
  flips the decoration), matching what ADR-0007/the Vulkan
  documentation project describes (Slang's naming is the *opposite* of
  SPIR-V/GLSL terminology).
- However, `mul(matrix, vector)` written in Slang source compiles to
  `vector * matrix` (row-vector convention) in the generated GLSL,
  **regardless of which order the arguments are written in source**.
  Writing `mul(vector, matrix)` instead compiles to `matrix * vector` -
  the reverse of what a straightforward reading of HLSL's documented
  `mul()` semantics (`mul(M, v) = M*v`, `mul(v, M) = v*M`) would
  suggest. This was verified empirically by generating and reading the
  `-target glsl` output for both argument orders; no other explanation
  (storage layout, vertex attribute locations, descriptor bindings -
  all separately verified correct) accounted for the observed bug.
- The correct combination for Aurore, matching the original GLSL
  shader's `view_projection * vec4(position, 1.0)` exactly: compile
  with `-matrix-layout-row-major` (giving `ColMajor` SPIR-V decoration/
  GLSL `column_major`, matching `glm::mat4`'s memory layout) **and**
  write `mul(vector, matrix)` in source (which Slang compiles to
  `matrix * vector`). Both pieces were necessary together - either one
  alone (confirmed by testing all reachable combinations) reproduced
  the bug.
- Practical takeaway for any future Slang shader involving matrix
  multiplication in this codebase: do not trust HLSL's documented
  `mul()` argument-order semantics at face value for Slang - verify
  empirically via `slangc -target glsl` (or `-target hlsl`, though the
  GLSL target's explicit `*` operator is easier to read unambiguously)
  whenever introducing a new matrix multiply, rather than assuming the
  first port "looks right" from source alone.

## Prior art referenced

- Khronos Vulkan Documentation Project: "Slang Shading Language in
  Vulkan" and "High Level Shader Language Comparison" (docs.vulkan.org
  / github.khronos.org/Vulkan-Site).
- Khronos SIGGRAPH 2024/2025 Slang BOF slide decks (compiler flags,
  reflection API overview, roadmap).
- `w-slang` (crates.io) — an existing open-source example of exactly
  this "offline `slangc` + reflection sidecar + depfile + hot reload
  file watcher" pattern applied to `wgpu`; used here only as a
  validation that the chosen architecture is a known-working pattern,
  not as a dependency (Aurore does not depend on Rust/wgpu tooling).
- Khronos "2026 Real-Time Shading Ecosystem Survey Report" (member
  document) — usage/stability data cited in ADR-0007.
