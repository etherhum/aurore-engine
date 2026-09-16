# Research: 0013 - Editor Inspector & Gizmos (Phase 11b: component property editing, transform gizmos, hierarchy editing)

Scope reminder: `ROADMAP.md`'s Phase 11b ("Editor Inspector & Gizmos",
split from the original Phase 11 during M12) was deferred pending this
milestone's own spec. M12's spec.md explicitly flagged entity creation/
deletion/reparenting via the hierarchy panel as "Phase 11b's territory"
- this research confirms including it here (not a further split) is the
right scope, per Question 3 below.

## Question 1 - Gizmo library

Priority-ordered sources: ImGuizmo's own official repository/README/
`docs/documentation.md` (github.com/CedricGuillemet/ImGuizmo - "a small
(.h and .cpp) library built on top of Dear ImGui that allows you to
manipulate 4x4 float matrices... coded with Immediate Mode philosophy in
mind"); vcpkg's official `imguizmo` port listing (depends only on
`imgui`, already this project's dependency since M12 - no new
transitive dependency beyond what M12 already introduced; MIT licensed,
actively maintained, last updated 2026-05-12 at research time).

**Finding:** ImGuizmo is to "3D transform gizmos for a Dear-ImGui-based
tool" exactly what Dear ImGui itself was to "engine-internal tool UI"
(M12 Question 1) - the de facto standard, purpose-built, single-answer
solution for this specific, solved, non-differentiating problem. Its
core API (`BeginFrame()`, `SetRect()`/`SetDrawlist()`, `Manipulate(view,
projection, operation, mode, matrix, deltaMatrix, snap)`) operates
directly on a plain column-major 4x4 float matrix - a perfect match for
this project's existing `core::Mat4`/`glm` convention (M3's post-launch
`glm` adoption) and M11's `WorldTransform` component, with zero
additional data-conversion layer needed.

**Decision: ImGuizmo via vcpkg**, no new dependency-strategy question
beyond what M12 already settled (it depends only on `imgui`, already
present). Human-confirmed - the human's own guidance was explicit:
"use ImGuizmo via vcpkg for now, in the future we will maybe create
custom gizmo widgets but not now" - matching this research's finding
exactly and leaving a clear, recorded reconsideration path (see
"Future reconsideration criteria" in spec.md).

**Rejected alternative:** building custom gizmo widgets from scratch -
rejected per the same reasoning M12 applied to Dear ImGui itself
(solved, non-differentiating, non-core-architecture problem); revisit
only if ImGuizmo's specific limitations (documented open issues around
non-standard camera/projection setups) become a concrete blocker for
this project's actual camera model, which has not happened.

## Question 2 - Inspector architecture (property discovery/editing)

Priority-ordered sources: this project's own M11 `engine/scene/
component_serialization.hpp` (`ComponentTypeEntry{name, has, save,
load}` - the existing, shipped precedent for "one small registry of
per-component-type function pointers, no reflection"); M10's spec.md
non-goal ("Reflection / runtime type introspection system - not needed
for Phase 9's storage/query mechanism... may become relevant for...
Phase 11's editor inspector") and M11's identical framing - both
explicitly named *this* milestone as the one to revisit the reflection
question, not pre-decide it.

**Finding:** the inspector's actual near-term need - editable widgets
for `Transform`'s three `glm` fields (`ImGui::DragFloat3` for position/
scale, a quaternion-to-Euler-and-back conversion for rotation, mirroring
ImGuizmo's own `DecomposeMatrixToComponents`/`RecomposeMatrixFromComponents`
helper pattern) - is small and bounded, exactly the shape M11's
serialization registry already solved for a different (JSON, not ImGui
widget) rendering target. Extending that exact pattern - one additional
entry point per registered component type, e.g. `draw_inspector(Entity,
Registry&) -> bool` (returns whether the value changed, so the caller
knows whether to skip/perform a gizmo-vs-inspector write conflict this
frame) - reuses a shipped, human-approved-by-precedent architecture
rather than introducing a second, different one.

**Decision: hand-written per-component inspector-draw functions +
an explicit registry** (a new, small `ComponentInspectorEntry{name, has,
draw}` list, structurally parallel to but separate from M11's
serialization registry - the two are different concerns: one renders
JSON, one renders ImGui widgets, and not every serializable component
necessarily wants the same UI treatment, or vice versa). Human-
confirmed, matching the recommendation exactly.

**Rejected alternative:** a reflection/introspection system - rejected
again, for the third consecutive milestone that raised this exact
question (M10, M11, now M12/this spec) - each time confirming the
current scope's actual needs remain small enough that hand-written
per-type code is still the proportionate choice. If a *future*
milestone's component surface grows large enough that per-component
inspector code becomes a genuine maintenance burden, that is the
concrete trigger to revisit (see "Future reconsideration criteria").

## Question 3 - Scope: hierarchy editing (create/delete/reparent) in this milestone or deferred further

**Finding:** `ROADMAP.md`'s vertical-slice list item 4 is "Editor:
create/edit/save a scene" (end of Phase 11, i.e. by the end of Phase
11b, per the M12 split). An inspector that can only edit properties of
entities that already exist, with no way to create a new entity or
delete/reparent one, would not actually satisfy "create... a scene" -
M12 already shipped "save," and this milestone's inspector+gizmos
satisfy "edit," but "create" specifically requires at least minimal
entity lifecycle + hierarchy-editing UI. This is not scope creep - it
is the concrete remaining gap in the vertical slice this project has
had on its roadmap since Phase 9's inception. The human confirmed
including it: "Include entity create/delete/reparent in Phase 11b."

**Decision:** Phase 11b's scope is inspector (property editing) +
gizmos (transform manipulation) + basic hierarchy editing (create/
delete entity, drag-and-drop reparent in the hierarchy panel) - a
complete, usable "create/edit/save a scene" vertical slice by the end
of this milestone.

**Rejected alternative:** deferring hierarchy editing to a further
Phase 11c - rejected; per the finding above, this would leave the
project's own long-standing vertical-slice goal unmet at the end of
Phase 11 for no concrete reason (the additional scope - a "Create
Entity" button, a "Delete" context-menu item, `ImGui::TreeNode`'s
already-standard drag-and-drop source/target APIs - is bounded and does
not on its own justify a fourth split).

## Question 4 - Gizmo-to-Transform write-back (local vs. world matrix)

**Finding:** ImGuizmo's `Manipulate()` operates on and mutates a single
world-space 4x4 matrix. M11's `Transform` component is parent-relative
**local** (M11 R2); `WorldTransform` is derived/computed, never
authored directly (M11's own explicit rule). For a root entity (no
`Parent`), local and world coincide, so the gizmo's output matrix can be
decomposed directly into `Transform`. For a non-root entity, the
gizmo's resulting *world* matrix must be converted back to a *local*
one relative to the parent's current `WorldTransform`
(`local = inverse(parent_world) * new_world`) before decomposing into
`Transform`'s position/rotation/scale fields - otherwise editing a
child would silently ignore its parent's transform and produce visibly
wrong results the moment a non-identity parent exists.

**Decision:** the gizmo integration always manipulates the selected
entity's current `WorldTransform` matrix (read fresh each frame,
post-`propagate_world_transforms()`), and on change, converts back to a
local `Transform` via the parent-relative math above before writing it
(root entities skip the extra multiply, `parent_world` is implicitly
identity). This is a pure implementation detail of this milestone's own
integration code, not an architecture question requiring further human
input - it follows directly and unavoidably from M11's already-approved
local/world split.

## Prior art referenced

- CedricGuillemet/ImGuizmo - official repository, README, and
  `docs/documentation.md` (API shape: `BeginFrame`, `SetRect`/
  `SetDrawlist`, `Manipulate`, `DecomposeMatrixToComponents`/
  `RecomposeMatrixFromComponents`).
- vcpkg's official `imguizmo` port page (dependency: `imgui` only).
- This project's own M10/M11 spec.md non-goals explicitly naming "the
  editor inspector" as the future milestone to revisit the reflection
  question - confirmed here, not overridden.
- M11's `engine/scene/component_serialization.hpp`
  (`ComponentTypeEntry`) - the exact architectural pattern this
  milestone's inspector registry mirrors.
- `ROADMAP.md`'s vertical-slice list (item 4: "Editor: create/edit/save
  a scene") and the Phase 4/4b, 8/8b, 11/11a/11b splitting precedent -
  applied to Question 3's scope decision.
