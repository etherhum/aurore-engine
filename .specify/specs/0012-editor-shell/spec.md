# Spec: 0012 - Editor Shell (Phase 11a: dedicated editor executable, viewport, hierarchy panel, load/save UI)

Status: APPROVED (2026-09-11); COMPLETE — historical implementation and closure per tasks.md; reconciled 2026-10-06.

## Summary

Build the engine's first GUI editor: a new, dedicated `editor/`
executable (mirroring the `samples/` pattern) that boots Aurore, loads/
constructs a `Scene` (M11), renders the 3D viewport into a docked Dear
ImGui panel, shows a hierarchy panel reflecting the scene's `Parent`/
`Children` structure, and exposes load/save UI. This is `ROADMAP.md`'s
Phase 11a (split from the original, broader Phase 11 "Editor" entry -
see research.md Question 5) and the concrete next step toward
`ROADMAP.md`'s vertical-slice item 4 ("Editor: create/edit/save a
scene," end of Phase 11).

## Motivation

Every milestone through M11 has been proven via a standalone sample
executable with hand-authored scene content and no interactive tooling.
M11 gave the engine save/load, but no way to *see* or *navigate* a
scene except by reading raw JSON or hardcoding it in a sample's
`main()`. Phase 11a closes that gap: a real, runnable editor window
where a scene's hierarchy is visible and navigable, and the scene can
be saved/loaded through UI rather than a hardcoded keypress in sample
code.

## Requirements

- R1: A new `editor/` executable (own `CMakeLists.txt`, own `main.cpp`
  or small set of source files) links `aurore_engine` and boots a
  window + Vulkan device exactly as any sample does, plus Dear ImGui's
  Vulkan+Win32 backend (research.md Question 1/2).
- R2: A **viewport panel** renders the current `Scene`'s content
  (entities with `Transform`+`MeshRenderer`, as in the render-sync step)
  into owned color/depth images and displays color in a docked ImGui panel
  through `ImGui_ImplVulkan_AddTexture`/`ImGui::Image()`. The original
  2026-09-11 requirement requested the existing render graph. The delivered
  single-pass viewport instead records directly through `CommandList`;
  current retention of this bounded exception was human-approved
  2026-10-09 (“Conserver et documenter”), not retrospectively inferred.
  [ADR-0010](../../../docs/decisions/ADR-0010-editor-architecture.md#viewport-deviation-and-approval-boundary)
  owns the approval boundary; [ADR-0006](../../../docs/decisions/ADR-0006-render-graph-synchronization.md)
  owns synchronization/revisit criteria. The only approved RHI addition
  remains `begin_offscreen_rendering` (R7); no general bypass is authorized.
- R3: A **hierarchy panel** displays the scene's entities as a tree
  (root entities from `Scene::registry()`, expanding via `Children`,
  mirrors research.md Question 4) - read-only navigation this
  milestone (selecting/renaming/reparenting via UI is Phase 11b's
  concern, not this one, unless trivially free to include - see "Open
  questions").
- R4: **Load/save UI**: a menu/button UI wraps M11's
  `Scene::save`/`Scene::load` (a file-path input or a fixed working-
  file path is acceptable for this first cut - a full file-picker
  dialog is not required, see "Open questions").
- R5: The editor uses Dear ImGui's **docking** feature so the viewport
  and hierarchy panels are docked together in one window by default,
  not floating separately (research.md Question 1).
- R6: The viewport resizes correctly when its panel is resized
  (recreating the owned color/depth images at the new size, mirroring
  every sample's existing `recreate_depth_image_if_needed` pattern) -
  unit-untestable (GPU-dependent), verified via real-hardware
  manual resize during R9's verification pass.
- R7: No new public API added to `engine/render_graph`, `engine/ecs`,
  or `engine/scene` - the editor is purely a new consumer of existing
  engine capabilities (a convergence check, not just a design intent,
  mirrors M10/M11's identical R6/R9 criteria). **Amended 2026-09-11
  (T003 as-built):** `engine/rhi` is exempted from this criterion for
  exactly one, human-approved addition -
  `CommandList::begin_offscreen_rendering()` (architecture decision 4
  above) - a real, necessary capability gap discovered during
  implementation, not scope creep. No other `engine/rhi` public API
  changed (`Device`/every other `CommandList` method is untouched).
- R8: The editor demonstrates a real save/load round-trip through its
  own UI (not a hardcoded sample keypress) with a scene containing at
  least a 2-level `Parent`/`Children` hierarchy - a concrete, runnable
  proof mirroring M10/M11's R7-style acceptance criteria.
- R9: Manual verification on real hardware: zero Vulkan validation
  warnings, viewport renders correctly, hierarchy panel reflects the
  actual scene structure, resize works, save/load round-trip works
  through the UI (mirrors M8-M11's real-hardware verification
  precedent). No unit tests are required for ImGui panel layout itself
  (UI layout is not meaningfully unit-testable/CI-runnable per this
  project's existing GPU-dependent-feature precedent, e.g. M7-M9's BRDF/
  shadow visual correctness) - anything CPU-only and pure (e.g. a
  hierarchy-tree-flattening helper, if one is written) should still be
  unit-tested per this project's general testing philosophy.

## Architecture decisions requiring human approval

The original three decisions below were gated per AGENTS.md Section 7 /
Constitution Section 7 and confirmed before implementation. The fourth
offscreen capability was approved during T003; R2 records the separate
2026-10-09 approval to retain the delivered viewport exception.

1. **UI toolkit: Dear ImGui via vcpkg**
   (`imgui[vulkan-binding,win32-binding,docking-experimental]`) - a new
   major dependency (AGENTS.md Section 7). See research.md Question 1.
2. **Editor process model: a new, separate `editor/` executable**
   (mirrors `samples/`), not an edit/play-mode toggle inside the engine
   runtime - a structural, first-of-its-kind addition to the
   repository. See research.md Question 2.
3. **Phase 11 scope split: Phase 11a (this spec) + Phase 11b (inspector
   + gizmos, a future, not-yet-spec'd milestone)** - confirmed via
   `ROADMAP.md`'s update (this milestone). See research.md Question 5.
4. **New `CommandList::begin_offscreen_rendering()` RHI capability**
   (discovered and human-approved 2026-09-11, during T003
   implementation - not anticipated by this spec's original authoring
   pass): `CommandList::begin_rendering()`'s color attachment is
   hardcoded to the current swapchain image (`vulkan_command_list.cpp`)
   - there was, in fact, no existing way to render color into an
   arbitrary owned image, contrary to research.md Question 3's original
   (incorrect) assumption that this "mirrors how every sample already
   renders into an owned depth image." Mirrors M9's
   `begin_shadow_rendering` precedent (a new, purpose-built entry point
   for a new offscreen-rendering shape, rather than modifying
   `begin_rendering`'s existing swapchain-only contract - zero risk of
   regressing any existing sample). See tasks.md T003's as-built note
   for the full resolution.

The toolkit/process/split approvals do not authorize arbitrary engine API
changes. The fourth decision supplies only R7's bounded RHI addition;
the 2026-10-09 viewport disposition changes no code or public API.

## Non-goals (explicitly out of scope for this spec)

- **Inspector (component property editing UI)** - Phase 11b, not yet
  spec'd.
- **Gizmos (transform manipulation widgets, e.g. via `imguizmo`)** -
  Phase 11b.
- **Entity creation/deletion, reparenting, or renaming via the
  hierarchy panel UI** - Phase 11b's territory (editing), unless
  trivially achievable alongside R3's read-only tree (see "Open
  questions" - not required either way).
- **A full native file-picker dialog for load/save** - a simple text-
  path input or fixed working file is sufficient this milestone (see
  "Open questions").
- **Edit/play-mode toggle, or any runtime/editor dual-mode
  architecture** - research.md Question 2's explicit non-goal.
- **Asset browser / asset pipeline integration** - Phase 12, no asset-
  UUID system exists yet (unchanged from M11's own non-goal).
- **Undo/redo** - not required for a read-only hierarchy panel + basic
  save/load UI; a real concern once Phase 11b adds editing.
- **Multi-viewport (multiple 3D camera views) or multi-window editor
  layouts** - a single viewport + hierarchy panel, docked in one
  window, is this milestone's scope.
- **Other changes to `engine/rhi`, `engine/render_graph`, `engine/ecs`,
  or `engine/scene` public APIs** — R7 permits only the separately approved
  `begin_offscreen_rendering` addition; all other expansion remains out of scope.

## Open questions

- **Load/save UI shape (text-path input vs. fixed file vs. native file
  dialog):** recommendation (not requiring further human decision,
  consistent with AGENTS.md's "research before asking" rule): a simple
  ImGui text input for the file path (defaulting to a fixed working
  file, e.g. `editor_scene.json`) plus "Save"/"Load" buttons - a native
  Win32 file-picker dialog is real, useful future polish but not
  required to prove R4/R8's save/load-through-UI requirement, and would
  add a `engine/platform` Win32-specific API surface question better
  left to a dedicated future task once genuinely needed.
- **Should the hierarchy panel support selecting an entity (even
  without an inspector to show anything for it yet)?** Recommendation:
  yes, a trivial `ImGui::Selectable` per row is essentially free to add
  alongside R3's tree and sets up Phase 11b's inspector panel's data
  source (the selected entity) for free - but this remains "select and
  highlight only," no edit capability, so it does not cross into
  Phase 11b's territory.
- Everything else (viewport image sizing/recreation approach, Dear
  ImGui integration pattern, hierarchy tree-walk algorithm) is a
  research-backed recommendation the architect is comfortable
  defending without further human input, per AGENTS.md Section 8.

## Acceptance criteria

- `editor/` executable exists, boots a window + Vulkan device + Dear
  ImGui (Vulkan+Win32+docking), renders a docked viewport + hierarchy
  panel layout (R1, R5).
- Viewport panel displays the current `Scene`'s `Transform`+
  `MeshRenderer` entities correctly, resizes correctly (R2, R6).
- Hierarchy panel displays the scene's actual `Parent`/`Children`
  structure as a tree (R3).
- Load/save UI performs a real `Scene::save`/`Scene::load` round-trip
  through user interaction, not a hardcoded keypress (R4, R8).
- No new public API added to `engine/render_graph`, `engine/ecs`, or
  `engine/scene` (R7) - a convergence check. `engine/rhi` gained
  exactly one human-approved addition,
  `CommandList::begin_offscreen_rendering()` (R7's 2026-09-11
  amendment) - no other `engine/rhi` public API changed.
- Real-hardware manual verification: zero Vulkan validation warnings,
  correct rendering/resize/hierarchy/save-load behavior (R9).
- `PROJECT_STATUS.md`, `FEATURES.md`, `MILESTONES.md` updated per
  AGENTS.md Section 4 once implementation and convergence are complete.

## Future reconsideration criteria

- **Revisit the separate-executable editor process model:** once a
  concrete milestone (a shippable game vertical slice) needs a real
  play-mode-in-editor experience (research.md Question 2).
- **Revisit the load/save UI's simple text-path input:** once a
  concrete need for a native file-picker or a multi-scene project
  browser exists (likely Phase 12's territory once an asset pipeline
  exists).
- **Revisit the Phase 11a/11b split:** if Phase 11b's actual scope
  turns out to be trivial enough to have been included here after all
  - unlikely given inspector/gizmo work is genuinely substantial, but
  an honest trigger condition per this project's splitting precedent.
