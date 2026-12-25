# Plan: 0051 - Editor interface

Status: APPROVED (2026-12-24) — [decision batch](spec.md#decisions), [ADR-0054](../../../docs/decisions/ADR-0054-editor-interface.md)

## Design

- **Window capture.** `editor.capture` draws the interface into an image of the window's size and saves it with `view_png.cpp`. It uses the existing readback and no new RHI call.
- **Our own widgets.** A library `editor/kit` holds the style (colours, spacing, corner sizes, fonts, durations) and the widgets. Its functions are called each frame, like ImGui's, and its headers show no ImGui type.
  ImGui stays below for input, focus, text fields, docking and tables. A check in the build fails when a panel includes ImGui. The later framework replaces what is below, and the calls of the panels stay.
- **Shapes.** Rectangles with smooth corners, borders and soft shadows are computed in a shader of the UI renderer, one instance per shape, and enter ImGui's draw order through its draw callbacks. Text and images keep the present path.
  If callbacks cost too much, the shapes become vertices of the same buffers. The RHI interface does not change.
- **Font and icons.** Inter and Lucide live in `assets/fonts/` with their licences, and the names of the icons in one header.
- **One view.** `ViewportPanel` stays, once, with a `ViewMode` that a button and a command change. Scenarios keep the lit view. The second panel, its image and `choose_rendered_view` go away.
- **Layout.** Hierarchy on the left, the view in the centre with its toolbar, Inspector on the right, Assets and Log as tabs below, a status line at the bottom.
  With nothing selected, the Inspector shows the settings of the scene: environment, sky, exposure, fog, wind. The Scene window goes away; its path and counts move to the status line.
- **Saved layouts.** The settings of the machine record the version of the layout. An older `imgui.ini` is renamed to `imgui.ini.bak` once, then the new default applies.
- **Keymap.** `editor/keymap.cpp`, without ImGui: chord, command, context (anywhere, view, hierarchy). A small ImGui part reads the keys and runs commands. `menu_shortcut` reads the same table.
- **Tools.** Select, move, rotate, scale, axes and snap are commands with a state that `gizmo.cpp` reads.
- **Unsaved work.** `EditHistory` records the position of the last save. The scene is changed when the present position differs or that position was discarded by the limit of the history. Edited materials count too.
  Close, Quit, New and Load go through one question: Save, Don't Save, Cancel. Automation never sees a dialog: the command is refused with the reason unless it passes `discard: true`.
- **Fields.** `world` describes each field once: name, label, kind, range, step, unit. The Inspector draws a section from it. Terrain, Vegetation, Material and the collider's shape keep their own code.
  Serializers stay as they are; a test compares their keys and limits with the description.
- **History.** One `OpenEdit<T>` replaces the six begin, end and cancel sets. The Inspector is split into one file per kind of section.
- **Selection.** `SelectionState` holds an ordered set with one main entity. `selected()` keeps returning the main one, so existing callers work and move over one at a time. A group edit is one history entry with several values.
  A child of a selected parent is not moved twice.
- **Palette.** It lists `CommandRegistry` and filters by words.

The scene format, the RHI interface, the engine's threading and the names of present commands do not change.

## Order

1. T001 to T004 give the new interface: from here the result is visible.
2. T005 to T007 give the keys, the tools and the question before work is lost.
3. T008 cleans up what the group edits of T009 and T010 need. T011 adds the palette.
4. T012 on the Windows PC, then T013 converges.

## Risks

- **A large file changes in every task.** `editor_app.cpp` has 2,040 lines. New behaviour goes into its own file, and tasks run one after the other.
- **Lit view by default.** The vegetation scenes take 28 to 47 ms on the M2 Pro until M50. The unlit switch stays one click away.
- **ImGui leaks through our widgets.** Their headers are checked, and T003 moves every panel, so that a missing part shows at once.
- **Keys that people know.** T changes its meaning. The tooltips and menus show the new keys.
- **Hidden dependence on one selection.** The main entity keeps its meaning, and the tests of single selection stay.

## Validation

- **M.** One `macos-debug` build, the affected tests once and the changed path once. CI proves the rest.
- **U.** One short editor session on a copy of the Sandbox, with captures of the whole window ([live-editor-check](../../../.agents/procedures/live-editor-check.md)).
- **MG.** `aurore golden compare` on the M2 Pro: nine cases, present references.
- **G.** The nine cases and U on Windows.
- **P.** State checks.

## Human demo

```bash
scripts/dev.sh build
```

```bash
scripts/dev.sh editor --scene Assets/Scenes/starter_scene.json
```

1. The editor opens on the lit scene, with the Inspector on the right.
2. Select three objects with Cmd+click, press W and move them, then Cmd+Z: one step brings all three back.
3. Hold Cmd while moving to snap. Press X to change between world and local axes.
4. Press Cmd+Shift+P, type "light" and create one.
5. Press Cmd+Q: the editor asks about the unsaved changes. Cancel keeps it open.

On Windows the same steps use Ctrl. Caveats: a real GPU and a user session are needed; Debug is slower than Release.

## Convergence (T013)

The code of M49 was read against R1 to R11, this plan and ADR-0054. Every requirement has evidence in T001 to T012, KI-0030, ED-8 and ED-12 are closed, and no code changed in T013.
Differences and limits, accepted:

- **More than planned:** the settings of the environment are described fields too (T008), and on Windows the editor follows the scale of each display (T012).
- **Palette** (R8): it also lists the few automation commands whose arguments are all optional.
- **Large file:** `editor_app.cpp` has 2,098 lines, 58 more than at the start. The new behaviour is in files of its own; the calls to it are there.
- **Clicks:** ADR-0054 expected that nothing clicks the interface. `aurore_ui_tests` now does, with a simulated pointer and keys, but not in the real window.
- **Signing out of Windows** ends the editor without the question (KI-0030).
- **Vegetation scenes** stay slow in the lit view on the M2 Pro until M50.
- **Not tried or not recorded:** a real Windows display above 100%; on the Mac, snapping, the fly camera and the palette's keys by hand (the log of the human's session does not show them).

Corrected here: the README and the architecture page still described two tabs, no palette and a layout that is never replaced. The README shows the editor.
