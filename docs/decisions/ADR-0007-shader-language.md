# ADR-0007: Adopt Slang as the shading language for M5's shader system

Status: ACCEPTED (2026-08-26)

## Context

M3 shipped shaders as hand-written GLSL, compiled offline and by hand
into checked-in `.spv` files under `shaders/` (no build-system
integration, no reflection, no permutations, no hot reload). M5 (Phase
5 per `ROADMAP.md`) must build a real shader system: compilation
pipeline, reflection, permutations, caching, and hot reload. `ROADMAP.md`
and `PROJECT_STATUS.md`'s "Next allowed tasks" explicitly require
researching the shading language choice for 2026 before committing to
an implementation, since the choice affects the RHI/render-graph
boundary (ADR-0003), how bindless descriptor layouts are derived
(M3), and the shader-authoring experience for the rest of the engine's
life.

## Problem

Which high-level shading language should Aurore standardize on for all
shaders going forward, given Aurore only targets Vulkan/SPIR-V today
(per ADR-0001, no other platform targeted yet) but reflection quality,
tooling maturity, and long-term ecosystem risk matter for a multi-year
project?

## Options

- **A — GLSL** (via `glslang`/`glslc`). Most widely used shading
  language for Vulkan (60% per Khronos's 2026 Real-Time Shading
  Ecosystem Survey), mature and stable compiler, huge amount of
  reference material (Sascha Willems' original samples, most Vulkan
  tutorials pre-2025). No native reflection API of the quality needed
  here — would require layering SPIRV-Cross on top for reflection. No
  module system, no generics/interfaces; permutations would rely on
  preprocessor `#define`/`#include` only, which does not scale cleanly
  to shared shading building blocks across many materials.

- **B — HLSL** (via DXC, DirectXShaderCompiler). Second most used (41%),
  good compiler, mature reflection via DXC's own reflection API.
  Designed DirectX-first; Vulkan targeting works but leans on
  `[[vk::*]]` attributes and `-fvk-*` DXC flags that read as bolted-on
  rather than native. No modules/generics beyond basic HLSL templates.

- **C — Slang.** Originated at NVIDIA (15 years of R&D), transferred to
  multi-vendor Khronos governance in November 2024, shipped as part of
  the Vulkan SDK, and used as the shading language in Khronos's own
  current Vulkan tutorial and in the updated Sascha Willems Vulkan
  samples. Syntax is HLSL-compatible (eases onramping and reference
  material reuse) with additions: a real module system (`import`),
  generics/interfaces, and — most relevant to M5 — a full **reflection
  API** (`slang::ProgramLayout` and friends) that exposes parameter
  binding/offset/layout information uniformly, which directly satisfies
  the reflection requirement instead of needing a second tool
  (SPIRV-Cross) bolted on. Production adoption: Valve (Source 2, CS2,
  Dota 2), NVIDIA Falcor, Autodesk Aurora. Per the 2026 Khronos survey,
  Slang usage is at 34% (#4) and growing, but the same survey flags a
  real risk: compiler stability complaints (crashes, ICEs) and concerns
  about AI-generated compiler commits reducing trust for some
  production users.

## Decision

Adopt **Slang** (Option C) as Aurore's shading language for M5 onward,
compiled offline (build-time, not runtime) to SPIR-V via `slangc` from
the Vulkan SDK, with reflection consumed through the Slang reflection
API to drive descriptor layout generation and permutation management.

Rationale: Slang's reflection API and module system map directly onto
M5's stated requirements (reflection, permutations, caching) in a way
GLSL cannot without a second tool, and unlike HLSL it treats Vulkan/
SPIR-V as a first-class target rather than a secondary one. Khronos
governance (as of the 2024 transfer) and its adoption in Khronos's own
current tutorial/samples make it the direction the wider Vulkan
ecosystem is visibly moving, which matters for a multi-year project's
long-term maintainability (Constitution priority #3) and available
reference material. The known stability risk is real but mitigated by
scope: Aurore compiles shaders offline at build time (never at
runtime via the Slang Compiler API in this decision), so a compiler
crash is a build-time failure caught immediately, not a runtime one.

## Consequences

- Shader source files are authored in Slang (`.slang`), not GLSL/HLSL.
  Existing M3 GLSL shaders (`shaders/*.vert`, `shaders/*.frag`) must be
  ported to Slang as part of M5 (small — the four existing shaders are
  simple triangle/textured-mesh shaders).
- Build system gains a new build step: `slangc` invocation to produce
  `.spv` (and a reflection sidecar/JSON or in-process reflection query)
  per shader, replacing the current manual/checked-in `.spv` files.
  This requires the Vulkan SDK's `slangc` to be present — already a
  transitive requirement since Aurore depends on the Vulkan SDK
  (ADR-0001/toolchain).
- Reflection-driven descriptor layout generation becomes possible,
  reducing manual binding-index bookkeeping at the RHI/render-graph
  boundary (still behind the RHI abstraction — ADR-0003 is unaffected:
  no Vulkan or Slang types leak into engine/gameplay code).
- Adds a new toolchain dependency surface (`slangc` version pinning)
  that must be tracked in `docs/setup/toolchain.md` alongside the
  Vulkan SDK version already pinned there.
- If Slang's compiler proves too unstable in practice for Aurore's own
  shaders (crashes on valid input, ICEs blocking the build), the
  fallback is documented here: revert to GLSL for the affected shader
  and file a technical-debt entry — this ADR does not preclude mixing
  GLSL where Slang genuinely fails, but Slang remains the default for
  new shaders.

## Rejected alternatives

- **GLSL**: rejected as the *default* going forward because it lacks
  native reflection and module/permutation support that M5 explicitly
  requires; would need SPIRV-Cross bolted on for reflection with no
  corresponding gain in authoring ergonomics. Not removed as an escape
  hatch (see Consequences).
- **HLSL/DXC**: rejected because Vulkan is a secondary target for DXC,
  and it offers no material advantage over Slang (which is itself
  HLSL-compatible syntax) while lacking Slang's module system and
  Khronos governance/tutorial alignment.

## Future reconsideration criteria

Revisit this decision if: (a) Slang's compiler proves unreliable enough
in Aurore's own build (frequent crashes/ICEs on valid Aurore shader
code, not just reported elsewhere) to cause repeated build breakage;
(b) Khronos governance stalls or Slang loses multi-vendor backing; (c)
Aurore ever needs to target a non-Vulkan graphics API where Slang's
multi-target support turns out to have gaps that matter; or (d) a
future engine need (e.g. GPU-driven material graphs) reveals reflection
or module-system limitations that block real work.
