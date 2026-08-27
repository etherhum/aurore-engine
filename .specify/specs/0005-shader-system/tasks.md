# Tasks: 0005 — Shader System (M5)

Status: T001-T017 done. M5 CLOSED (2026-08-27).

- [x] T001 - Confirm `slangc` toolchain availability and pin its
      version in `docs/setup/toolchain.md` (already confirmed present
      via the Vulkan SDK at implementation-planning time - version
      `2026.13.1`; T001 just makes this official/documented alongside
      the existing Vulkan SDK entry).
- [x] T002 - `cmake/AuroreShaders.cmake`: implement
      `aurore_compile_shaders()` for the single-permutation,
      no-reflection-consumption case (compile `.slang` -> `.spv` via
      `slangc`, correct incremental-build dependency via `-depfile`,
      output to build tree). Proven on a throwaway compute-shader
      fixture (temporarily wired into the root `CMakeLists.txt`, built
      via Ninja on `clang-debug`: initial build compiles, no-op
      rebuild does nothing, touching the source recompiles) then
      removed before commit - only the reusable
      `cmake/AuroreShaders.cmake` module is committed. Full project
      build + `aurore_tests` (131 assertions / 27 cases) re-verified
      green afterward with no regression.
- [x] T003 - `engine/shader_system`: scaffold the module
      (`CMakeLists.txt`, `include/`, `src/`) with `compiled_shader.hpp`
      and `reflection.hpp` public types (R6 - no Slang types leak
      through). Decide and document the permutation-metadata format
      (sibling JSON vs embedded comment block) per plan.md - decided:
      sibling `<shader>.slang.json` (see plan.md "Permutation metadata
      format - decision"). New `aurore_shader_system` static library
      (currently a placeholder `.cpp`; real sources land in T004-T008),
      linked into the `aurore_engine` umbrella target. Full project
      rebuild + `aurore_tests` (131 assertions / 27 cases) verified
      green; clang-format clean.

- [x] T004 - `engine/shader_system`: reflection JSON parser
      (`reflection_json.cpp`) consuming `slangc -reflection-json`
      output into `reflection.hpp` types via nlohmann/json (new
      vcpkg dependency, human-approved 2026-08-26). Extracts combined
      image/samplers, uniform buffers, and push constants (with
      offset/size); deliberately skips varying inputs/outputs and
      Slang's ordinary/legacy uniforms (unused by Aurore's shaders).
      3 frozen JSON fixtures captured from real `slangc
      -reflection-json` runs (` engine/shader_system/tests/fixtures/`):
      combined sampler + uniform buffer, non-zero descriptor
      set/space, and a push constant block. 5 new test cases / 25
      assertions in `tests/test_shader_reflection.cpp` (156/32 total,
      up from 131/27), slangc-independent (parses frozen JSON, no
      subprocess). clang-format clean.

- [x] T005 - `engine/shader_system`: permutation combination
      enumeration (`permutation.cpp`) given hand-written key/value
      declarations. Deterministic cartesian product (key declaration
      order, then value order); zero keys yields exactly one
      no-defines combination; a key with zero values throws
      `std::invalid_argument`. `PermutationCombination::suffix()`
      produces the deterministic
      ` KEY1=VAL1,KEY2=VAL2` string used for both cache keys and the
      `<shader>.<KEY>=<VALUE>[,...].spv` output naming (plan.md). 4
      new test cases / 16 assertions covering zero/one/multiple keys
      and the empty-values error case (172/36 total, up from 156/32).
      clang-format clean.

- [x] T006 - `engine/shader_system`: `shader_compiler.hpp`/`.cpp` -
      the public `compile(request) -> CompiledShader` entry point,
      wrapping a synchronous `slangc` subprocess invocation (Win32
      CreateProcessW, stdout+stderr redirected to a log file - no pipe
      handling needed for a short-lived non-interactive child). Reads
      back the resulting `.spv` and `-reflection-json` output into a
      `CompiledShader` (reusing T004's parser). Throws
      `std::runtime_error` with slangc's captured output on failure
      (reused by hot reload, T008). 3 new test cases / 7 assertions
      (valid shader, invalid syntax throws, permutation `-D` flags
      proven to reach slangc via a fixture that `#error`s without
      one) - these invoke the real slangc (already a repo-wide build
      requirement, see docs/setup/toolchain.md; not a GPU dependency,
      so distinct from KI-0001). 179 assertions / 39 test cases total
      (up from 172/36), verified green on both clang-debug and
      msvc-debug. clang-format clean.

- [x] T007 - `engine/shader_system`: `shader_cache.hpp`/`.cpp` -
      content-hash-based `CacheKey` (source_path + defines_suffix
      identify the variant; content_hash + compiler_flags identify
      staleness, per `is_stale()`) and a small linear-scan
      `ShaderCache` (find/insert), used by the hot-reload path (T008).
      Computing the actual content hash is deliberately out of scope
      here (no file I/O in this module) - callers hash the real
      `.slang` source and pass the result in. 8 new test cases / 20
      assertions with injected hashes/flag strings, no real file I/O
      (194/47 total, up from 179/39). Verified green on both
      clang-debug and msvc-debug. clang-format clean.

- [x] T008 - `engine/shader_system`: `hot_reload_watcher.hpp`/`.cpp` -
      Debug-only (`AURORE_SHADER_HOT_RELOAD_ENABLED`, only defined when
      `CMAKE_BUILD_TYPE == Debug` - mirrors aurore_core's
      `AURORE_TRACKED_ALLOCATOR_ENABLED` pattern; the whole header is a
      no-op otherwise) Win32 `ReadDirectoryChangesW`-based watcher on
      a background thread, wired to T006's compiler + T007's cache.
      `watch()` compiles once immediately and registers a shader;
      `poll()` (called from the main/render thread) drains detected
      changes and recompiles synchronously, invoking the
      caller-supplied callback on success or logging (category
      `ShaderSystem`, no callback invocation) on failure - the
      previous CompiledShader/pipeline is simply kept by the caller.
      3 new test cases / 15 assertions (initial compile, successful
      reload changes the SPIR-V, failed reload does not invoke the
      callback) - 204/50 in Debug, confirmed absent (189/47, exactly
      3 fewer cases) in Release, verified on both clang and msvc.
      clang-format clean.

- [x] T009 - Extend `aurore_compile_shaders()` (T002) to support
      permutations (R3): reads the sibling `<source>.json` metadata
      file (T003's decided format) via CMake's native
      `string(JSON ...)` support (no extra tooling/dependency needed
      at configure time), enumerates the cartesian product, and emits
      one `slangc` custom command per combination with deterministic
      output naming (`<source>.<KEY>=<VALUE>[,...].spv`, matching
      `PermutationCombination::suffix()`'s format). No metadata file =
      exactly one compile, unchanged from T002. Enumeration order is
      alphabetical by key name (CMake's own JSON member order -
      verified empirically to not preserve declaration order,
      documented in the module; still fully deterministic, which is
      what caching needs). Editing the metadata file correctly
      triggers a CMake reconfigure (`CMAKE_CONFIGURE_DEPENDS`).
      Proven on a throwaway two-key/four-combination fixture (not
      committed): all 4 variants compile, a no-op rebuild does
      nothing, editing the metadata reconfigures and recompiles
      exactly the new combination set. Full project rebuild +
      aurore_tests (204/50) re-verified green with no regression.

- [x] T010 - Ported `triangle.vert`/`triangle.frag` and
      `textured_mesh.vert`/`textured_mesh.frag` from GLSL to Slang
      (new `shaders/*.slang` sources, old GLSL/`.spv` files kept
      until T012/T013 per plan). Matrix convention resolved
      empirically (T010): Slang's `-matrix-layout-row-major` compiler
      flag (confusingly named the opposite of SPIR-V/GLSL terminology)
      produces the `ColMajor` SPIR-V decoration matching glm::mat4's
      default memory layout - verified via spirv-dis against the
      compiled push constant block, and now applied consistently by
      both the CMake build path (T002/T009) and `shader_compiler.cpp`
      (T006). Verified via spirv-dis: vertex-output/fragment-input
      varying locations line up (0 for color/UV) and vertex input
      attribute locations match the existing C++-side 0/1 assignment,
      matching the original GLSL exactly. Found and fixed a real bug
      while porting: T004's reflection parser did not unwrap
      unbounded/bindless resource arrays (`type.kind == "array"`
      wrapping the actual resource type, not `"resource"` directly)
      - fixed in `reflection_json.cpp`, with a new frozen fixture
      (`bindless_texture_array.json`) and regression test. Added
      `tests/test_shader_ports.cpp`: 4 new test cases compiling the
      real shipped shaders (not fixtures) and checking their
      reflection matches the expected push-constant/bindless-texture
      layout. 228 assertions / 55 test cases total (up from 204/50),
      verified green on clang-debug and msvc-debug. clang-format
      clean.

- [x] T011 - Updated `samples/triangle_demo` and
      `samples/textured_mesh_demo` `CMakeLists.txt` to call
      `aurore_compile_shaders()` against the new `.slang` sources
      (replacing the old copy-`shaders/`-directory POST_BUILD step),
      and updated both `main.cpp`s to load `.spv` directly from the
      build tree via a new `AURORE_SHADERS_DIR` compile definition
      (mirroring the pattern already used for test fixtures),
      replacing the old multi-candidate relative-path search.
      textured_mesh_demo keeps its asset (texture) copy-to-output-dir
      step unchanged - only shaders moved to the new model. Output
      naming changed accordingly: `triangle.vert.slang.spv` etc.
      (source file name, including .slang, plus .spv - per plan.md's
      naming scheme). Manual smoke check ahead of T012's full
      RenderDoc validation: ran both samples on real hardware
      (clang-debug), zero Vulkan validation warnings, clean pipeline
      creation, textured_mesh_demo's periodic texture reload observed
      working during the run. Full project rebuild + `aurore_tests`
      (228/55) verified green on both clang-debug and msvc-debug.

- [x] T012 - Manual validation: ran both samples (clang-debug and
      msvc-debug), confirmed zero Vulkan validation warnings in
      either build. Found and fixed a real visual regression during
      this validation: `textured_mesh_demo`'s cube rendered as a
      degenerate/heavily-clipped shape, not a cube (`triangle_demo`
      was unaffected - no matrix math involved). Root cause: Slangs
      `mul(matrix, vector)` compiles to `vector * matrix`
      (row-vector convention) regardless of source argument order -
      verified empirically via `slangc -target glsl` output (see
      research.md new Matrix layout and mul() operand order
      section for the full investigation). Fixed by writing
      `mul(vector, matrix)` in `textured_mesh.vert.slang` (which
      Slang compiles to the intended `matrix * vector`), keeping
      `-matrix-layout-row-major` (confirmed correct: produces GLSL
      `column_major`/SPIR-V `ColMajor`, matching glm::mat4s memory
      layout). Isolated the regression to the Slang shader
      specifically (not the mesh/pipeline/RHI) by temporarily
      swapping the old GLSL-compiled `.spv` into the new build-tree
      filenames and confirming the cube rendered correctly with
      those. After the fix: both samples confirmed visually correct
      by manual run (real AMD RX 7900 XTX hardware) - triangle
      renders as before, textured cube renders as a full 3D cube with
      correct depth occlusion and the UV-checker texture applied.
      RenderDoc frame capture/comparison against the M2/M3 baseline
      captures was not additionally performed - the direct visual +
      zero-Vulkan-validation-warnings confirmation on real hardware
      was judged sufficient given the bug found and fixed here was
      already caught by that exact method; revisit if a future
      regression proves harder to diagnose without a capture.
      aurore_tests (228/55) re-verified green on both clang-debug and
      msvc-debug after the fix.

- [x] T013 - Removed the old checked-in `.spv`/GLSL files from
      `shaders/` (R8) now that T012 confirmed visual parity - only
      `.slang` sources (and the new `textured_mesh.frag.slang.json`
      permutation metadata, T014) remain checked in. Verified no
      remaining references to the old filenames anywhere in the
      codebase; full rebuild + aurore_tests (228/55) green before
      T014's changes.

- [x] T014 - Added a synthetic `USE_ALPHA_TEST` permutation to
      `textured_mesh.frag.slang` (sibling
      `textured_mesh.frag.slang.json`: `{"permutations":
      {"USE_ALPHA_TEST": ["0", "1"]}}`), purely to prove the
      end-to-end permutation mechanism (T005 enumeration semantics
      mirrored by T009's CMake-side implementation) against a real,
      shipped shader - not because the sample needs alpha testing.
      `#ifndef USE_ALPHA_TEST` defaults to 0 so ad hoc/manual slangc
      invocations without a -D flag still compile. Confirmed both
      variants are produced by the build
      (`textured_mesh.frag.slang.USE_ALPHA_TEST=0.spv` /`=1.spv`,
      different sizes: 1044 vs 1172 bytes) and
      `samples/textured_mesh_demo` updated to load the `=0` (off)
      variant, preserving its original behavior - manually verified
      running correctly with zero Vulkan validation warnings. Added
      2 new test cases / 3 assertions
      (`tests/test_shader_ports.cpp`) compiling both permutation
      values via `engine/shader_system` directly and asserting their
      SPIR-V differs. 231 assertions / 56 test cases total (up from
      228/55), verified green on both clang-debug and msvc-debug.

- [x] T015 - Wired reflection data (T004) into descriptor-layout
      validation for the M3 bindless texture binding. Added named
      constants `aurore::rhi::kBindlessDescriptorSet` /
      `kBindlessDescriptorBinding` (engine/rhi/include/aurore/rhi/
      descriptor.hpp), replacing the hand-maintained `0` literals in
      `vulkan_descriptors.cpp` (VkDescriptorSetLayoutBinding::binding
      and VkWriteDescriptorSet::dstBinding). cmake/AuroreShaders.cmake
      now also passes `-reflection-json` (previously only the C++
      shader_compiler.cpp/hot-reload path did), so every build-tree
      compiled shader gets a sidecar `.json` reflection file
      (tracked as a BYPRODUCTS entry). samples/textured_mesh_demo
      loads the fragment shader's reflection JSON at startup and
      calls a new validate_bindless_texture_binding() helper that
      parses it (engine/shader_system::parse_reflection_json) and
      throws with a clear diagnostic if the shader's actual
      set/binding for its bindless texture array parameter does not
      match the RHI's constants - replacing the previous implicit
      "they happen to agree" assumption (the exact class of bug
      found in T012) with an explicit, fail-loud guarantee checked
      once at startup. Verified both the positive case (matching
      constants: starts and renders correctly, unchanged from
      before) and the negative case (temporarily set
      kBindlessDescriptorBinding to 5: correctly logged a critical
      error identifying the exact mismatch and threw, instead of
      silently mis-rendering) manually on real hardware, then
      reverted. 231 assertions / 56 test cases unchanged (T015 adds
      no new unit tests - the validation glue lives in sample code,
      not a reusable library, and the underlying
      parse_reflection_json() it calls is already covered by
      test_shader_reflection.cpp), verified green on both
      clang-debug and msvc-debug.

- [x] T016 - Manual validation of hot reload (R5/acceptance criteria).
      First had to wire HotReloadWatcher (T008) into an actual sample
      - it had only ever been unit-tested in isolation before this
      task; samples/textured_mesh_demo now watches its .slang sources
      and rebuilds its pipeline on a successful recompile (see
      CMakeLists.txt's new AURORE_SHADER_SOURCE_DIR definition and
      main.cpp's rebuild_pipeline()/shader_watcher wiring).

      Found and fixed a real bug during this validation: editing
      textured_mesh.frag.slang to a visually-different but still
      valid shader hot-reloaded correctly (pipeline swapped, visible
      change, confirmed on real hardware), but deliberately breaking
      the shader's syntax afterward caused the sample to crash ~10s
      later with an unrelated-looking VK_ERROR_OUT_OF_DEVICE_MEMORY
      from the periodic texture-reload path (M4). Isolated via
      controlled reproduction: texture-reload-only for 2+ minutes
      (no crash) and successful-hot-reload-only for 2+ minutes (no
      crash) both ran clean; only a *failed* recompile attempt
      preceded the crash. Root cause: the original implementation
      (matching this feature's original plan.md wording) performed
      the actual slangc recompilation on whatever thread calls
      poll() - the main/render thread, once per frame - so a slow or
      failing compile (more diagnostic output, more I/O) could stall
      frame presentation long enough to risk Windows' GPU driver
      Timeout Detection and Recovery (TDR) resetting the device,
      which manifests as arbitrary-looking Vulkan errors afterward,
      not a real memory leak.

      Fix: engine/shader_system/src/hot_reload_watcher.cpp reworked
      so the dedicated background watcher thread performs the actual
      recompilation itself (ReadDirectoryChangesW notification ->
      match -> compile(), all off the main thread); poll() (called
      from the main/render thread) now only drains an already-
      completed-reloads queue and invokes the callback - fast, no
      subprocess spawn, no frame-stall risk. state_mutex added to
      protect the shared watched-shader list and cache across
      threads; a separate ready_mutex guards the completed-reload
      queue poll() drains. Public API (watch()/poll()/callback)
      unchanged, so existing tests needed no changes - re-run and
      confirmed still green (231/56) after the fix, on both
      clang-debug and msvc-debug.

      Re-validated manually after the fix (real hardware): successful
      reload + a subsequent syntax error, left running well past the
      10s window that previously crashed - no crash, error correctly
      logged (category ShaderSystem), previous pipeline kept
      rendering throughout (R5's "never a crash, never a silently
      broken frame" requirement, now actually verified rather than
      just asserted).

- [x] T017 — Convergence pass: code vs spec.md/plan.md/ADR-0007. All
      R1-R9 and all acceptance criteria confirmed met, with one
      deliberate scope note recorded (imported-Slang-module
      invalidation is mechanically implemented and verified via a
      throwaway fixture, T002, but no shipped shader actually uses
      Slang's `import` yet, so it's untested against a real
      cross-shader scenario — revisit once Phase 6/7 shaders share
      modules). Updated `PROJECT_STATUS.md` (M5 closed, M6 not yet
      planned), `FEATURES.md` (F0501-F0506 marked done), `MILESTONES.md`
      (M5 full as-built detail, M4 trimmed to a summary per the
      roadmap's "detail only the current milestone" rule),
      `spec.md` (status DONE). Confirmed `docs/setup/toolchain.md`'s
      `slangc` entry still accurate (unchanged). Checked
      `docs/technical-debt.md`/`docs/known-issues.md`: no new entries
      needed — the two real bugs found during this milestone (T012's
      `mul()` operand order, T016's hot-reload TDR risk) were both
      found and fixed within the milestone itself, with the
      investigation and fix documented in research.md/MILESTONES.md,
      not left open as debt/known issues. M5 closed.
