# Tasks: 0051 - Editor interface

Milestone: M49
Feature-ID: F5101
Status: COMPLETE

## Shared task contract

- Read: the [spec and decisions](spec.md), [plan](plan.md), [research](research.md) and [ADR-0054](../../../docs/decisions/ADR-0054-editor-interface.md) apply throughout.
- M, U, MG, G and P refer to [validation](plan.md#validation). Keep each evidence line under 800 characters.

## Atomic tasks

- [x] T001 — Save the whole editor window as an image.
  Weight: light
  Host: mac
  Depends on: none
  Requirements: spec.md R9
  Scope: The command `editor.capture` and its CLI form, on the existing readback. No RHI change.
  Read: editor/session_commands.cpp, editor/view_png.hpp, editor/ui/ui_renderer.hpp, plan.md "Design".
  Acceptance: The file shows every panel at the density of the display, also when the window is hidden in a scenario. A path that cannot be written is reported.
  Validation: M with the automation tests, one capture of the present interface kept outside Git for comparison, P.
  Evidence: 2026-12-24, M2 Pro. On 18bc74b4, where the render graph places the capture's barriers (CI found them placed by hand), all 1494 tests and the hidden UI test pass. On 94482e6b, before that: 692 `editor` tests pass. The hidden UI test passes with Metal API and shader validation: the capture equals the drawn frame byte for byte. All nine golden cases pass.
  A hidden scenario (`capture_window`), `aurore capture --window` and the MCP tool `editor_capture` each saved the window at 3200x1800, with every panel and clean logs. An existing file and a missing folder were reported and the editor went on. The present interface is kept in `build/m49-before/`, outside Git.
  A scenario with `capture_window` takes the default layout; without it the panels covered each other. Not run on Windows (T012).
  PR: https://github.com/etherhum/aurore-engine/pull/50

- [x] T002 — Create the look: fonts, icons, shapes and a style.
  Weight: heavy
  Host: mac
  Depends on: T001
  Requirements: spec.md R1, R11; D1
  Scope: The library `editor/kit` with its style values, Inter and Lucide with their licences and notices, and shapes of our own (smooth corners, borders, soft shadows) drawn by a pipeline of the UI renderer. Two or three styles on the real editor.
  Read: editor/ui/ui_renderer.cpp, editor/ui/draw_translation.hpp, shaders/ui.frag.slang, editor/editor_app.cpp (initialize_imgui), plan.md "Design".
  Acceptance: Text is sharp at densities 1 and 2, and "é", "ü" and "ł" show. A missing font file falls back to the built-in font with a warning. Shapes have clean edges on both densities and clean API validation. The human picks the style from captures of the whole window; the others are removed.
  Validation: M with the UI renderer tests, U, P.
  Evidence: 2026-12-24, M2 Pro, 7f435a85. All 1498 tests pass, then the 15 UI tests with one more for the colour picker (one drag is one edit). The hidden GPU tests pass with Metal API and shader validation: shapes have whole-pixel edges, round corners, clip and order at densities 1 and 2. clang-tidy and format pass. The nine golden cases passed on eed160a6; no view code changed after it.
  In the real editor, window captures show sharp text at densities 1 and 2 (1 forced by a temporary switch), "é", "ü" and "ł", an open menu with its shadow, and clean logs. With both font files moved away, the built-in font and two warnings. The human compared five styles and chose true black behind raised panels (#0B0B0B) with an orange accent on 2026-12-24; the others are removed. Not run on Windows (T012).
  PR: https://github.com/etherhum/aurore-engine/pull/51

- [x] T003 — Draw every panel with our own widgets.
  Weight: heavy
  Host: mac
  Depends on: T002
  Requirements: spec.md R1, R10, R11; D1
  Scope: The widgets that the panels use (buttons, fields, sliders, lists, trees, tables, menus, tooltips, sections), short transitions, and the move of all panels to them without a new arrangement. A check that only the kit, the UI renderer and the platform bridges include ImGui or ImGuizmo.
  Read: editor/inspector_panel.cpp, editor/asset_browser_panel.cpp, editor/menu_bar_draw.cpp, editor/gizmo.cpp, tests/layering.cmake.
  Acceptance: No panel names an ImGui type or function, and the check fails when one does. Kit headers expose no ImGui type. Every control works as before, with one undo step per edit. Hidden tabs and idle frames cost no more than before.
  Validation: M with -L editor, U, P.
  Evidence: 2026-12-24, M2 Pro, 14540439. All 1513 tests, format and clang-tidy pass; the hidden GPU UI tests (Metal validation on) and the nine golden cases passed before the last defaults, comments and tests. `test_editor_includes.cpp` allows ImGui names only below the kit; it caught one leftover include and detects 13 sample lines. A simulated pointer presses every row of the real Inspector for a light, a body, a character with a camera, the terrain and the vegetation: 220 edits, each one undo step whose undo restores the saved scene.
  In the real editor, window captures of the starter, terrain and vegetation scenes show the panels in their old places, with clean logs. Over 600 Debug frames with the terrain selected, three runs each: wall time 8.46 s against 8.47 s before, CPU time 4.90 s against 4.82 s, inside the 0.2 s spread of the runs. A hidden tab ends before its content, as before; it was not measured alone. The gizmo, menus and drag and drop are tested with the simulated pointer, not by hand in the real editor. Not run on Windows (T012).
  PR: https://github.com/etherhum/aurore-engine/pull/52

- [x] T004 — Arrange the editor around one view.
  Weight: heavy
  Host: mac
  Depends on: T003
  Requirements: spec.md R2, R3, R10; D2
  Scope: One view with a lit or unlit switch, its toolbar, the new default layout and Reset Layout, scene settings in the Inspector, the Log tab, the status line, the end of the Scene window. The saved layout is replaced once and kept as `imgui.ini.bak`.
  Read: editor/dock_layout.cpp, editor/viewport_panel.hpp, editor/scene_draws.hpp, editor/scene_io_panel.cpp, editor/sky_panel.cpp, editor/environment_panel.cpp.
  Acceptance: Every control of the old windows has one place in the new ones. Picking, drops and Play work in both modes of the view. Labels are not cut at 1600 x 900. Scenarios and their images do not change. The human accepts the layout.
  Validation: M with -L editor, U, MG, P.
  Evidence: 2026-12-25, M2 Pro, 32e4872c. All 1516 tests, format and clang-tidy on the changed files pass, as do the GPU UI tests and the nine golden cases. The first golden run failed five cases: the view lost its first frame without a given window size; fixed. A simulated pointer checks the toolbar, clicks and asset drops on the view, lit and unlit, and one undo step per edit in the scene settings.
  In the real editor (Metal validation on, no error in the logs), window captures at 1600 x 900 show the lit view, the unlit view, Play in both, Reset Layout, the Log tab, the scene settings and whole labels for the terrain and the vegetation. An old `imgui.ini` moved to `imgui.ini.bak` at the first start and not at the second. Save, Load and the scene path are now in the File menu and the status line, the wind only in the scene settings. The human accepted the layout from the captures on 2026-12-25. Picks, drops and mouse capture were not tried by hand in the real editor. Not run on Windows (T012).
  PR: https://github.com/etherhum/aurore-engine/pull/53

- [x] T005 — Read every key from one table.
  Weight: heavy
  Host: mac
  Depends on: T004
  Requirements: spec.md R4; D4
  Scope: The keymap, its contexts, the menu texts, keys for Save, Save As, Open, New, Delete and Rename, closing a menu with Escape. The hand-written keys of editor_app.cpp and gizmo.cpp go away.
  Read: editor/editor_app.cpp (shortcuts), editor/menu_bar.cpp, editor/gizmo.cpp, ADR-0018 section 3, ADR-0027 section 6.
  Acceptance: A test proves that no chord is used twice in one context and that every command in the table exists. No key acts while text is typed, during a gizmo drag or while Play holds the mouse. The texts say Cmd on a Mac and Ctrl on Windows.
  Validation: M with -L editor, U, P.
  Evidence: 2026-12-25, M2 Pro, 01878262. All 1524 tests, format and clang-tidy on the changed files pass. Tests check the tables of both systems: no chord twice in one place, every command registered, Cmd and Ctrl texts. Simulated keys go through the real reader over the view, the Hierarchy, a text field, a dragged number, the dragged gizmo and open menus: each command comes once and only where it belongs. SDL key events, one of them from a French layout, reach the reader. Tests of a Play that holds the mouse accept only its own shortcut.
  In the real editor (Metal validation on, no error in the log), run as commands: rotate, scale, rename (the Inspector's Name field takes the keyboard), delete and undo, Play. Their keys were not pressed by hand there. Escape in edit mode still quits, and Cmd+N does not ask, until T007 (KI-0030). Not run on Windows (T012).
  PR: https://github.com/etherhum/aurore-engine/pull/54

- [x] T006 — Add local axes, snapping and visible tools.
  Weight: light
  Host: mac
  Depends on: T005
  Requirements: spec.md R2, R4; D4
  Scope: Commands and toolbar buttons for select, move, rotate, scale, axes and snap; snap steps kept for the machine; the fly camera with the right mouse button and W, A, S, D.
  Read: editor/gizmo.cpp, editor/editor_app.cpp (orbit camera), editor/user_settings.hpp.
  Acceptance: Local axes work on a rotated child of a scaled parent. Snapping works held and switched on. Flying never triggers a tool, and orbit and zoom work as before.
  Validation: M with the selection and camera tests, U, P.
  Evidence: 2026-12-25, M2 Pro, 6ba63070. All 1532 tests passed; after a last edit for clang-tidy, the 728 editor tests passed again. Format, clang-tidy on the changed files and the nine golden cases pass. Simulated pointer drags on a rotated child of a stretched parent: a move follows its own X axis, a rotation changes only the rotation, and move, rotate and scale go in steps; the rotation is tested with snap held and with snap switched on. No tool key acts while the right button is down. Tests of the camera function check orbit, pan, zoom and flying.
  In the real editor (Metal validation on, no error in the log), run as commands: local axes, rotate, snap, move and select, with captures of the toolbar and the handles. Not tried there by hand: dragging a handle, holding Cmd, the list of steps and flying. Not run on Windows (T012).
  PR: https://github.com/etherhum/aurore-engine/pull/55

- [x] T006a — Draw the interface in Windows Release builds.
  Weight: light
  Host: mac
  Depends on: T006
  Requirements: spec.md R1; the failed daily CI run of 2026-12-25
  Scope: A shape of the interface is not taken for a reset of the renderer when the linker joins functions with the same code.
  Read: editor/ui/draw_translation.cpp, editor/ui/ui_renderer.cpp.
  Acceptance: The test of the draw order passes in msvc-release and clang-release.
  Validation: M with the UI tests, the full CI matrix on this branch, P.
  Evidence: 2026-12-25, c8fd93ad. In the full matrix started on this branch (run 51765599412), msvc-release and clang-release pass all tests, the draw order among them; both failed on it in the daily run 51758080558. Other jobs of that run had not all ended when this was written. On the M2 Pro the UI tests, clang-tidy on the changed file and the format pass. The editor itself was not run on Windows (T012).
  PR: https://github.com/etherhum/aurore-engine/pull/56

- [x] T007 — Ask before unsaved work is lost.
  Weight: heavy
  Host: mac
  Depends on: T005, T006a
  Requirements: spec.md R5; D3
  Scope: The saved position in the history, the mark in the title, the question for Close, Quit, New and Load, Escape, the `discard` argument for automation. KI-0030. The amendments of ADR-0018 and ADR-0026 on Escape.
  Read: editor/edit_history.hpp, editor/editor_app.cpp (load, save, quit), engine/platform/include/aurore/platform/window.hpp, KI-0030.
  Acceptance: Undo back to the saved state removes the mark. A failed save keeps the editor open. The question appears once per attempt, also for the close button and Cmd+Q. Play and scenarios never ask. No command waits for a dialog through automation.
  Validation: M with -L editor, U, P.
  Evidence: 2026-12-25, M2 Pro, 9aeb01a0. All 1541 tests passed; after a last edit of two tests, the editor tests passed again. Format and clang-tidy on the changed files pass. Tests cover: undo and redo to the saved state, its eviction, a save during a drag, a material set back to its file, the question under simulated clicks, Enter and Escape, one question per attempt, a failed save, Play, a scene without a file, and the refusals without a user.
  In the real editor (Metal validation on, no error in the log), with macOS's own Quit request: with an unsaved entity it stayed open twice and showed the question (window capture); after undo it closed without one. Automation was refused, then closed with `discard`. Not done by hand: a click on the three buttons, the close button. The Windows part is compiled by the CI of this PR only and not run (T012). KI-0030 is resolved but for signing out of Windows.
  PR: https://github.com/etherhum/aurore-engine/pull/57

- [x] T008 — Draw simple components from a description of their fields.
  Weight: heavy
  Host: mac
  Depends on: T004
  Requirements: spec.md R7; D6
  Scope: The description in `world`, the sections of Transform, Light, Rigid Body, Character Controller, Camera, sky, fog, wind and exposure, one `OpenEdit<T>` in the history, the Inspector split into files. ED-8 and the part of CORE-13 that D6 keeps.
  Read: editor/inspector_panel.cpp, editor/edit_history.hpp, engine/scene_io/src/component_serialization.cpp, engine/world/include/aurore/world/components.hpp.
  Acceptance: A test compares each description with the serializer's keys and limits. The history tests pass unchanged in meaning. A drag or a typed value is still one undo step, also from the colour picker. Saved scenes are byte-identical.
  Validation: M with -L editor and -L scene_io, U, P.
  Evidence: 2026-12-25, M2 Pro, 9202fdfc. All 1544 tests, the format and clang-tidy on the changed files pass. `test_world_fields.cpp` compares each description with the serializer: keys, names of choices, and each limit at, below and above it. The history tests only call the new names. The Inspector under a simulated pointer: every drag is at most one undo step, and so is a drag in the picker of a light, the ground and the fog.
  In the real editor (Metal validation on, no error or warning in the log), window captures show the scene's settings, a light, the character and the camera; the starter scene saved again has the bytes of its file. The environment is described too, beyond the scope. The limits of the simple components moved from the editor to `world`. Not run: the editor on Windows (T012).
  PR: https://github.com/etherhum/aurore-engine/pull/58

- [x] T009 — Select several entities.
  Weight: heavy
  Host: mac
  Depends on: T007, T008
  Requirements: spec.md R6; D5
  Scope: The ordered set in SelectionState, Cmd and Shift clicks in the Hierarchy, Cmd click in the view, Select All, the outline and frame of a group, the selection in Play and after undo.
  Read: editor/selection_state.hpp, editor/hierarchy_panel.cpp, editor/viewport_pick.hpp, ADR-0017.
  Acceptance: A Shift range follows the visible rows. Deleted entities leave the selection. A stale pick changes nothing. The tests of single selection pass.
  Validation: M with -L editor, U, P.
  Evidence: 2026-12-25, M2 Pro, 8b5daf5c. All 1552 tests and the format pass; clang-tidy on the changed files too, after two loops of the new tests were rewritten and those tests run again. New cases: order and main entity, ranges in both directions and over closed rows with a simulated pointer, destroyed entities, stale picks, Play and Stop, undo, the frame and boxes of a group. The cases of single selection are unchanged.
  In the real editor (Metal validation on, no error or warning in the log), on the starter scene: Select All (38 entities), its window capture, the frame of the group, Play, Stop, a delete and its undo. Not run: a Cmd click in the view with a real mouse (its logic is tested), and the editor on Windows (T012). Until T010 the actions on a group act on its main entity.
  PR: https://github.com/etherhum/aurore-engine/pull/59

- [x] T010 — Edit several entities in one step.
  Weight: heavy
  Host: mac
  Depends on: T009
  Requirements: spec.md R6; D5
  Scope: Group entries in the history; move, rotate and scale around one pivot; duplicate, delete and reparent; common fields in the Inspector, with a mark when values differ.
  Read: editor/gizmo.cpp, editor/entity_ops.cpp, editor/edit_history.cpp, plan.md "Design".
  Acceptance: Each action is one undo step and restores every value exactly. A child of a selected parent moves once. A changed field is written to all the selected entities that have it, the others keep theirs.
  Validation: M with -L editor, U, P.
  Evidence: 2026-12-25, M2 Pro, 29e76681. The whole suite ran once: one failure, a new test that expected an order of the roots. After its correction and a last change (a group is deleted from the last row up), the 757 tests with the label editor pass, and the format; clang-tidy on the changed files too, after two findings were fixed. New cases: a move, a rotation and a scaling of a group with a simulated pointer, delete, duplicate, reparent, fields that differ, exact values after an undo, a step that cannot be replayed.
  In the real editor (Metal validation on, no error in the log), on the starter scene: Select All (38 entities) with dashes in the Inspector, duplicate, delete, undo and redo, with window captures. Not run: a drag of a group with a real mouse (tested with a simulated pointer), and the editor on Windows (T012).
  PR: https://github.com/etherhum/aurore-engine/pull/60

- [x] T011 — Find and run commands from a palette.
  Weight: light
  Host: mac
  Depends on: T005
  Requirements: spec.md R8
  Scope: The palette over CommandRegistry, its filter and its key. A search field in the Hierarchy with the same filter.
  Read: editor/command_registry.hpp, editor/asset_browser.cpp (search).
  Acceptance: The keyboard alone opens it, filters, runs and closes. A disabled command shows its reason. Commands that need an argument are not listed.
  Validation: M with -L editor, U, P.
  Evidence: 2026-12-25, M2 Pro, f24a2b88. All 1570 tests and the format pass; clang-tidy on the changed files too, after the setup of the new test was rewritten and its cases run again. New cases, with simulated keys and pointer: open, filter, the arrows, Enter, Escape (Play goes on), a click on a row and beside the palette, a disabled command, the search of the Hierarchy.
  In the real editor (Metal validation on, no error or warning in the log), on the starter scene: the palette opened by its command, with a window capture of its rows, keys and reasons. Not run: the chord on a real keyboard, and the editor on Windows (T012).
  PR: https://github.com/etherhum/aurore-engine/pull/61

- [x] T012 — Prove the interface on Windows.
  Weight: light
  Host: windows
  Depends on: T006, T010, T011
  Requirements: spec.md R10
  Scope: The nine cases and the demo on the RX 7900 XTX, keys and texts with Ctrl, density 1 and a scaled display, the cost of the interface against TD-0013. Fixes for what M49 broke.
  Read: .agents/procedures/live-editor-check.md, docs/performance/editor-ui-baseline.md, TD-0013.
  Acceptance: No golden case changes a pixel. The human accepts the interface. The CPU and GPU cost of the interface is recorded in Debug and Release, and TD-0013 gets its next owner or its end.
  Validation: G, P.
  Evidence: 2026-12-25, RX 7900 XTX, 1a0398c1, Debug. The nine golden cases pass with 0 changed pixels and clean logs. The 747 editor and 50 platform tests, the interface tests in Release with their GPU cases, and the format pass. In the real editor, with keys and clicks sent to its window: group selection, duplicate and undo, tools, palette, Play, Ctrl texts in the menus, the question. Fixed: a test that MSVC 19.51 refused, and Alt+F4, which did nothing.
  Scaled displays: Windows stretched the window. The human chose "Fix it in this task (Recommended)"; the editor now follows the scale of each display. Seen at 150% with a forced scale and tested with real WM_DPICHANGED messages; no real display above 100% was available. Cost of the interface: CPU 0.39-0.40 ms in Debug, 0.23-0.26 ms in Release, GPU 0.063-0.066 ms; TD-0013 is closed ([figures](../../../docs/performance/editor-ui-baseline.md#the-new-interface-m49--0051t012)). The human accepted the interface on 2026-12-25 ("Accept, deliver T012"). Not run by the agent: dragging the gizmo, the fly camera, the file dialogs.
  PR: https://github.com/etherhum/aurore-engine/pull/62

- [x] T013 — Converge M49.
  Weight: light
  Host: mac
  Depends on: T012
  Requirements: spec.md R1 to R10
  Scope: Code versus spec, plan, ADR and tasks. The architecture page, code map, README images, features, known issues and debt where the milestone made them false. Run the demo.
  Read: spec.md, plan.md, ADR-0054, docs/architecture/overview.md.
  Acceptance: Every requirement has evidence, KI-0030, ED-8 and ED-12 are closed, and the human demo of plan.md runs from its commands.
  Validation: MG on the final code, the full CI matrix, P.
  Evidence: 2026-12-25, code of 8e44234f, M2 Pro, macos-debug: CTest 1570/1570; `golden compare` nine of nine, highest tile 0.0491, seven cases without a changed pixel, `foliage` 4 and `grass` 2 (KI-0029). No code changed in this task. R1 to R11 have evidence in T001 to T012; the review and the accepted limits are in plan.md "Convergence (T013)". The full matrix runs on the final head and is linked in the PR.
  Demo, with `dev.sh editor` and driven by commands: the lit scene, a light and its undo, 31 roots duplicated and undone, Play and Stop, Quit refused with unsaved work, clean exit, no error in the log. The human then ran it on the Mac (three objects picked in the view, two undos, clean log) and accepted the interface on 2026-12-25 ("j'accepte l'interface"). Windows was accepted in T012.
  PR: https://github.com/etherhum/aurore-engine/pull/63
