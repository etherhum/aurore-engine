# Spec: 0051 - Editor interface (M49 / Phase 0b-editor-ui)

Status: APPROVED (2026-12-24)

## Objective and decision batch

- **Objective (human, verbatim, 2026-12-24):** "M49", the row that [ROADMAP](../../../ROADMAP.md) reserves as "Editor UI rewrite on the command registry."
- **Restated:** the editor has a look and widgets of its own and the arrangement of a current engine editor, its usual keys work, several entities can be edited together, and no work is lost without a question.
- **Research:** [research.md](research.md); planner slices: none.
- **Out of scope:** the replacement of ImGui under our widgets (a later milestone, D1), the interface of games, floating system windows, a Mac menu bar in the system, light theme, a key editor, visual scripting, a console that runs commands, plugins, the system scheduler and data-driven actions of CORE-13, any change of the scene format.

### Decisions

| ID | Question | Options | Recommendation | Answer (verbatim, date) |
|---|---|---|---|---|
| D1 | What is the interface built with? | (a) ImGui with a font, icons and a theme; (b) ImGui with colours only; (c) another toolkit such as Qt. After the first answer: (d) our own framework, in stages: our own widgets now with ImGui hidden underneath, replaced later without rewriting the panels; (e) our own framework at once; (f) ImGui for good with a custom look; (g) RmlUi | First (a). After the research (d): the large engines have their own framework, and stages show results early | "I don't know, search which is the best for a AAA ambition where we want to have a fully custom / tailored UX/UI", then "Own framework, in stages (Recommended)" (2026-12-24) |
| D2 | Which default layout? | (a) Inspector on the right, one view with a lit or unlit switch and a toolbar, scene settings in the Inspector, a Log tab; (b) Hierarchy and Inspector on the right; (c) today's layout. In (a) and (b) the saved layout is replaced once and kept as `imgui.ini.bak` | (a) | "Inspector right, one view (Recommended)" (2026-12-24) |
| D3 | What happens to unsaved work? | (a) Close, Quit, New and Load ask, the title has a mark, Escape never quits, automation gets a refusal; (b) ask, and Escape still quits; (c) a mark only | (a): no key loses work | "Ask; Escape never quits (Recommended)" (2026-12-24) |
| D4 | Which keys for the tools? | (a) Q, W, E, R, X for the axes, Cmd or Ctrl held to snap, a fly camera with the right button and W, A, S, D, one fixed table; (b) the same without the fly camera; (c) keep T, E, R | (a): Unity, Unreal and Godot use W, E, R | "W, E, R plus fly camera (Recommended)" (2026-12-24) |
| D5 | How far does editing several entities go? | (a) Group actions in one undo step, and common fields in the Inspector; (b) group actions only; (c) not in M49 | (a) | "Group and common fields (Recommended)" (2026-12-24) |
| D6 | How are component fields described (CORE-13, ADR-0045 Decision 6)? | (a) A table of fields that the Inspector draws, serializers unchanged; (b) the table also drives the scene files; (c) no table | (a): scene files take no risk | "Field table for Inspector (Recommended)" (2026-12-24) |
| D7 | How is the interface checked? | (a) A command that saves the whole window; (b) also Dear ImGui Test Engine; (c) by hand | (a): no new dependency | "Capture the whole window (Recommended)" (2026-12-24) |
| D8 | One milestone? | (a) All in M49, before M50; (b) fields and group editing after M50; (c) look and layout only | (a): the result shows after the first tasks | "All in M49 (Recommended)" (2026-12-24). The question counted 12 tasks; the answer to D1 adds one |

### Bundle

- **ADR:** [0054](../../../docs/decisions/ADR-0054-editor-interface.md).
- **Milestone:** M49, one feature 0051-editor-ui (F5101). [Plan and demo](plan.md#human-demo), [tasks](tasks.md).
- **Reserved:** our own framework under the widgets, without ImGui. It gets its number and order from its own `/objective`.
- **First task for `/next`:** 0051:T001.
- **Still needs the human:** the choice of the style in T002, a look at the arrangement in T004, the Windows PC in T012.

### Execution rule

`/next` executes this bundle without further gates. It stops and asks on a material change to a decision above, a destructive or
irreversible action, a new dependency or public format change outside the batch, a GPU/UI check that needs the human, or two
failed diagnosis-and-fix cycles.

## Requirements

- **R1. Readable.** Text is sharp at the density of the display and shows accented Latin letters. Buttons with a common meaning have an icon and a tooltip.
- **R2. One view.** One 3D view, lit by default, with a switch to unlit. Tools, axes, snapping and the Play controls are visible and clickable above it.
- **R3. Arranged.** The default layout gives the Inspector its own column. Settings of the scene have one place. Logs can be read in the editor. View > Reset Layout restores the default.
- **R4. One list of keys.** Each key belongs to one table that runs registry commands and gives the menus their texts, with Cmd on a Mac. Save, Open, New, Delete, Rename and the tools have a key. Keys never act while text is typed.
- **R5. No lost work.** The title shows unsaved changes. Close, Quit, New and Load ask before they drop them. Escape never quits.
- **R6. Several entities.** The Hierarchy and the view select several entities. They move, rotate, scale, duplicate and delete together, in one undo step.
- **R7. Described fields.** Simple components are drawn from one description of their fields, and one generic edit replaces the repeated history code. Scene files do not change.
- **R8. Findable commands.** A palette (Cmd+Shift+P) finds and runs any command that needs no argument, and says why one is disabled.
- **R9. Checkable.** One command saves the whole window as an image, on both hosts.
- **R10. Nothing lost.** Every workflow of today still works on both hosts, the nine golden cases do not change, and scenarios keep their command names.
- **R11. Our own widgets.** Panels use only the editor's own widgets. ImGui stays hidden below them, so that it can be replaced without a change of the panels.

## Acceptance

The human accepts the interface on the Mac and on Windows with the demo, the nine golden cases pass on both hosts with their present references, and KI-0030, ED-8 and ED-12 are closed.

Constraints: [ADR-0010](../../../docs/decisions/ADR-0010-editor-architecture.md), [ADR-0018](../../../docs/decisions/ADR-0018-editor-authoring-essentials.md),
[ADR-0026](../../../docs/decisions/ADR-0026-editor-play-stop.md), [ADR-0040](../../../docs/decisions/ADR-0040-agent-tooling.md), [ADR-0047](../../../docs/decisions/ADR-0047-cross-platform-foundations.md).
