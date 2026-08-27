# Plan: 0005 — Shader System (M5)

## Module layout

New module `engine/shader_system/` (mirrors the existing
`engine/rhi/`, `engine/render_graph/` pattern):

```
engine/shader_system/
  include/aurore/shader_system/
    compiled_shader.hpp   # POD-ish result type: spv bytes/path,
                           # entry point, stage, reflection data
    reflection.hpp        # engine-facing reflection types (binding,
                           # set, type info) -- NOT Slang types (R6)
    permutation.hpp        # permutation key/value declaration +
                           # combination enumeration
    shader_cache.hpp       # cache lookup/invalidation interface
    shader_compiler.hpp    # public interface: compile(request) ->
                           # CompiledShader, wraps the slangc subprocess
    hot_reload_watcher.hpp # Debug-only; owns a directory watcher +
                           # recompilation + pipeline-swap callback
  src/
    reflection_json.cpp   # parses slangc's -reflection-json output
                           # into reflection.hpp types
    permutation.cpp
    shader_cache.cpp
    shader_compiler.cpp   # subprocess invocation of slangc, depfile
                           # parsing
    hot_reload_watcher.cpp
  CMakeLists.txt
```

`engine/shader_system` depends on `engine/core` only (no `aurore_rhi`
dependency — it produces SPIR-V bytes + reflection data; it is the
render graph / RHI integration layer, built in `samples/` or a future
`engine/renderer` module, that consumes `CompiledShader` to create
`VkShaderModule`s and descriptor layouts). This keeps R6's boundary
clean and matches ADR-0003's existing layering discipline.

## Build integration

A CMake function `aurore_compile_shaders(<target> SOURCES ...)`
(defined in `cmake/AuroreShaders.cmake`, new file) that:
1. For each `.slang` source, invokes `slangc` at build time (a custom
   command, so it participates in incremental builds) with:
   - `-target spirv -profile spirv_1_6` (matching the Vulkan
     1.2/1.3 feature baseline already verified in M3's R5)
   - `-reflection-json <out>.json`
   - `-depfile <out>.d` (consumed by CMake as an implicit dependency
     file so edits to imported modules trigger recompilation)
   - `-D<KEY>=<VALUE>` per permutation combination (R3), one custom
     command per combination, output named
     `<shader>.<KEY>=<VALUE>[,...].spv`
2. Writes outputs to `${CMAKE_CURRENT_BINARY_DIR}/shaders/` (build
   tree, per R8 — not `${CMAKE_SOURCE_DIR}/shaders`).
3. Adds a custom target the sample/engine target depends on, so `.spv`
   files exist before the consuming binary is considered built.

Permutation combinations actually requested come from a small
per-shader metadata block (a sibling `.json` or a comment-embedded
block in the `.slang` file itself — decide during T003 based on what
keeps authoring simplest; default to a sibling `<shader>.slang.json`
listing `{"permutations": {"USE_ALPHA_TEST": [0, 1]}}` if no clearly
better option emerges) — avoids over-engineering a full permutation DSL
for M5's actual need (the four ported shaders need zero permutations
initially; the mechanism is proven with a synthetic test case, e.g.
adding one boolean permutation to `textured_mesh.frag`).

### Permutation metadata format — decision (T003, 2026-08-26)

**Decided: sibling JSON file**, named `<shader-file-name>.json` next to
the `.slang` source (e.g. `textured_mesh.frag.slang.json` next to
`textured_mesh.frag.slang`), shape:

```json
{
  "permutations": {
    "USE_ALPHA_TEST": ["0", "1"]
  }
}
```

Each key becomes a `-D<KEY>=<VALUE>` `slangc` flag; the build step
enumerates the cartesian product of all keys present. A shader with no
sibling JSON (or an empty `"permutations": {}`) compiles exactly once,
with no `-D` flags — this is the common case for M5's four ported
shaders.

Rejected: embedding permutation declarations as a comment block inside
the `.slang` file itself. A sibling JSON was chosen because (a) it
needs no custom parser layered on top of reading a `.slang` file — it's
consumed directly by the same CMake/tooling layer that already shells
out to `slangc`, without first having to locate and strip a
comment-embedded block out of arbitrary Slang source text; (b) it keeps
shader source files free of build-system metadata, matching the same
separation already used elsewhere (e.g. CMake target metadata never
lives inside `.cpp` files); (c) JSON is trivially diffable and
lintable, whereas a bespoke comment-block mini-format would need its
own escaping/parsing rules invented from scratch for no real gain at
M5's scale (a handful of shaders, at most one or two permutation keys
each).

## Reflection consumption

`shader_compiler.cpp` parses the JSON emitted by `slangc
-reflection-json` into `reflection.hpp` types (binding index, set
index, resource kind, name). A small utility (in
`engine/shader_system` or wherever proves cleanest — decide during
implementation) converts this into the descriptor-layout information
the M3 bindless model already expects, replacing any hand-maintained
binding index constants in `textured_mesh.frag`/`.vert` call sites.

## Caching

Cache key: absolute path + content hash (not just mtime, to survive
git checkouts/CI cache restores that don't preserve mtimes reliably)
of the `.slang` file + the permutation define string + the compiler
flags string. Cache storage: reuse CMake's own out-of-date detection
via the custom-command + depfile mechanism above for the *build-time*
path (R4) — this means "caching" for the normal build is simply "let
CMake/Ninja do its job with correct dependency edges," not a bespoke
cache database. A separate, explicit `shader_cache.hpp`/`.cpp` is only
needed for the **hot-reload** path (R5), where there is no CMake/Ninja
driving invalidation at runtime — there, the hash-based key above is
used directly.

## Hot reload

`hot_reload_watcher.hpp`/`.cpp`, Debug-only (guarded by
`AURORE_DEBUG`/`NDEBUG` consistent with existing Debug-only patterns in
the repo), using Win32 `ReadDirectoryChangesW` (consistent with
`engine/platform`'s existing Win32-first approach — no new
cross-platform abstraction introduced here since the platform layer
doesn't yet have one for file watching; this is scoped narrowly to
shader hot reload, not a general file-watching subsystem). On a
relevant change: recompute the cache key, shell out to `slangc`
synchronously (compilation is fast enough per research.md's benchmark
data — Slang was measured faster than DXC), and on success invoke a
caller-supplied callback with the new `CompiledShader` (the render
graph / sample owns pipeline recreation, not the shader system itself
— keeps R6's boundary intact). On failure, log and do not invoke the
callback (previous `CompiledShader`/pipeline stays live).

## Sample integration

`samples/triangle_demo` and `samples/textured_mesh_demo` are updated
to: (a) use `.slang` sources instead of `.glsl`-family sources, (b)
use the new `aurore_compile_shaders` CMake function instead of the
current manual/checked-in `.spv`, (c) load `.spv` from the build-tree
output path instead of `${CMAKE_SOURCE_DIR}/shaders`. Both samples
must be visually verified against their existing RenderDoc-captured
M2/M3 baselines to confirm the port introduced no regression.

## Testing strategy

GPU/`slangc`-independent unit tests (run in CI, consistent with
`docs/known-issues.md` KI-0001's existing GPU-in-CI limitation):
- Permutation combination enumeration given hand-written
  key/value declarations (including edge cases: zero permutation
  keys, one key, multiple keys).
- Cache-key/invalidation decision logic given hand-constructed content
  hashes/flag strings (no real file I/O required — inject hashes).
- Reflection-JSON parsing against 2-3 fixed JSON fixtures checked into
  `engine/shader_system/tests/fixtures/` (captured once from a real
  `slangc -reflection-json` run against the ported shaders, then
  frozen as fixtures — not regenerated per test run, to keep tests
  `slangc`-independent).

Manual/GPU-dependent validation (not CI): the two samples' visual
output, RenderDoc capture comparison, and the hot-reload
edit-while-running workflow described in spec.md's acceptance
criteria.

## Toolchain documentation

Update `docs/setup/toolchain.md` to note `slangc` (bundled with the
already-pinned Vulkan SDK version, per research.md — confirmed present
at `C:\VulkanSDK\1.4.357.0\Bin\slangc.exe`, version `2026.13.1`) as a
required build-time tool, alongside the existing Vulkan SDK entry
(not a new separate dependency to install/pin).

## Risks / deviations to watch during implementation

- If `slangc`'s GLSL-compatibility mode makes a near-verbatim port of
  the four existing shaders trivial, prefer that first pass, then
  clean up to idiomatic Slang afterward only if time permits — do not
  let shader-style polish block the milestone's actual requirements
  (compilation pipeline, reflection, permutations, caching, hot
  reload).
- Watch for the row-major/column-major matrix convention difference
  between GLSL and Slang/HLSL (see research.md / ADR-0007) when porting
  the camera view-projection push constant in `textured_mesh.vert` —
  a mismatch here would silently misrender rather than fail loudly.
