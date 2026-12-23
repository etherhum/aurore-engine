# Spec: 0048 - Native Metal backend (M47 / Phase 0b-metal)

Status: DRAFT (2026-12-23)

## Objective and decision batch

- **Objective (human, verbatim, 2026-12-23):** "M47"
- **Restated:** the first native Metal stage of [ADR-0038](../../../docs/decisions/ADR-0038-agentic-foundation-program.md): a Metal device implements the
  whole RHI, passes the same GPU conformance cases as Vulkan and draws the first triangle in a window of the M2 Pro.
- **Research:** [research.md](research.md), written inline with one documentation read; no planner slice.
- **Out of scope:** the scene renderer and the editor on the Mac, golden images on the Mac, the parity matrix, a Mac quality profile
  (M48, M49), Metal ray tracing, MetalFX, MoltenVK, Intel Macs, a GPU gate in CI.

### Decisions

| ID | Question | Options | Recommendation | Answer (verbatim, date) |
|---|---|---|---|---|
| D1 | What does M47 deliver? | (a) The RHI backend, the conformance suite, the triangle and the UI renderer's GPU case; M48 the scene and the Mac editor, M49 sky, fog, terrain, vegetation and golden parity; (b) also the Mac editor with a lit scene; (c) plan M47 to M49 now | (a): the audit's split, each stage ends with a demo. The image metric for two backends (FLIP, ADR-0040) is decided in M48 with the first scene | pending |
| D2 | Which Metal API? | (a) Metal 4 only; (b) Metal 3; (c) both | (a): the minimum macOS already has it, and its barriers, allocators and argument tables match the RHI | pending |
| D3 | Which language binding? | (a) Objective-C++ with ARC, private to the backend; (b) metal-cpp | (a): no new dependency, already used on the Mac | pending |
| D4 | A second queue for async compute? | (a) Report `async_compute = false`, measure in M49 on the real frame; (b) build it now | (a): the graph already falls back to one queue, and the gain cannot be measured without the scene | pending |
| D5 | How is the backend proven? | (a) One conformance suite over the public `rhi::Device`, run on both backends; (b) separate Metal tests | (a): ADR-0038 Decision 4 asks for the same scenarios on every backend | pending |
| D6 | Shared contract changes | (a) Pack the `float3` of the seven push-constant records in the Slang source, and carry the push-constant slot, the thread-group size and per-stage slots in `rhi::ShaderBindings`; (b) keep both, and let the Metal backend rewrite the bytes and hold tables by shader name | (a): one layout for both formats. It changes Windows shaders, so the goldens must stay at zero | pending |
| D7 | Constitution | (a) Section 3 names Metal on macOS beside Vulkan, section 6 asks for clean Metal API validation and drops the past CI cutover wording; (b) leave it | (a): section 3 names Vulkan as the only graphics API | pending |

### Bundle

- **ADR:** [0051](../../../docs/decisions/ADR-0051-metal-backend.md) (PROPOSED).
- **Milestone:** M47 after M46, one feature 0048-metal-backend (F4801). [Plan and demo](plan.md#human-demo), [tasks](tasks.md).
- **First task for `/next`:** 0048:T001 (Windows).
- **Still needs the human:** the Mac for T004 to T010, and a look at the triangle and its resize in T011.

### Execution rule

`/next` executes this bundle without further gates. It stops and asks on a material change to a decision above, a destructive or
irreversible action, a new dependency or public format change outside the batch, a GPU/UI check that needs the human, or two
failed diagnosis-and-fix cycles.

## Requirements

- **R1. One shader contract.** Every shared record has the same offsets in SPIR-V and Metal, and reflection gives each backend all it needs
  to bind and dispatch. KI-0026 closes. The Windows goldens do not change.
- **R2. One conformance suite.** The GPU cases use only the public RHI, compile for the device's shader format and run on both backends
  with the same expected values. Vulkan-only cases remain for what is private to Vulkan.
- **R3. Device and frames.** `rhi::Device::create` makes a Metal device on a Cocoa window or without one, reports honest capabilities,
  presents, resizes, skips empty windows, drops a frame whose recording throws and reports a lost device.
- **R4. Resources.** Buffers, images, placed resources, textures with mips, uploads, readbacks and deferred destruction keep the contracts of
  `device.hpp`. Every resource the GPU uses is resident.
- **R5. Pipelines and binding.** Graphics and compute pipelines, push constants, parameter blocks and the bindless table work from
  the built Metal libraries. A Vulkan clip-space triangle has the same orientation and front face on both backends.
- **R6. Synchronization.** The render graph's barriers and aliasing run on Metal without a hazard. GPU pass timings are reported, or absent, never false.
- **R7. Isolation and validation.** No Metal or Objective-C type leaves the backend. The GPU cases run with Metal API and shader validation
  and no message. A Metal-only change starts no Windows job.

## Exit criteria

All requirements have evidence on their hosts: the conformance suite on the RX 7900 XTX and on the M2 Pro, the nine Windows goldens at zero changed
pixels, clean validation logs on both, the full matrix on the final head and the [demo](plan.md#human-demo). Nothing here claims image parity.
