# Research: 0051 - Editor interface

Date: 2026-12-24. Revision `06bcf4bb`, ImGui 1.92.8 (docking), M2 Pro. The editor was run on a copy of the Sandbox with `vegetation_scene.json` and its window captured.

## What the interface is today

- **Text.** ImGui's built-in bitmap font. It has few characters: others show as `?` (0049 plan). No icons, ImGui's default dark colours.
- **Two views.** The tabs "Viewport" (unlit) and "Renderer" (lit) are two panels with two images (`ViewMode`, `kViewCount`). Only the visible one renders. The unlit one opens first, so a scene with trees opens without trees, shadows or sky.
- **Layout.** Hierarchy, Inspector and Scene share a column of 22% of the width. Nothing is on the right. The Scene window cuts its labels, and it is filled by 4 `Begin` calls in 3 files.
- **Scene window.** It mixes the file path, Save and Load, status lines, environment, sky, exposure and fog. File > Save and Load do the same as its buttons.
- **Keys.** Read by hand in `editor_app.cpp` (F, Cmd+D, Z, Y, P) and `gizmo.cpp` (T, E, R). The texts in the menus are a second list (`menu_shortcut`). No key for Save, Open, New, Delete or Rename.
- **Gizmo.** World axes only, no snapping, and no sign of the current mode.
- **Selection.** One entity (`SelectionState`, used in 25 editor files and 28 test files).
- **Inspector.** 1,538 lines with nine sections drawn by hand. `EditHistory` repeats begin, end and cancel for six types, and the Inspector tracks widgets five times (ED-8).
- **Unsaved work.** Close, Cmd+Q, Quit and Escape end the editor at once (KI-0030). Loading or creating a scene also drops unsaved changes. Materials know that they changed, the scene does not. Every scene edit passes through `EditHistory`.
- **Checks.** `aurore view capture` saves the 3D view, never the interface around it.

## Reusable parts

- `CommandRegistry` gives each command a name, a label, a description and the reason why it cannot run. A keymap and a command palette need nothing more.
- `UiRenderer` already supports ImGui's dynamic textures, so a font works at any size and density without glyph ranges ([FONTS.md](https://sources.debian.org/src/imgui/1.92.2b%2Bds-1/docs/FONTS.md)).
- `Device::read_image_rgba8_sync` and `view_png.cpp` can save the whole window once the interface is drawn into an image.
- `user_settings.cpp` keeps choices per machine.

## External findings

- **Toolkit.** Qt suits large, form-heavy editors; ImGui suits tools inside an engine with their own renderer ([ICS comparison](https://www.ics.com/blog/comparison-ui-frameworks), [ImGui README](https://raw.githubusercontent.com/ocornut/imgui/master/docs/README.md)).
- **Toolkit of large editors (second round, after D1).** They write their own:
  - Unreal's editor uses Slate, "completely custom" and declarative; its [principles](https://dev.epicgames.com/documentation/en-us/unreal-engine/understanding-the-slate-ui-architecture-in-unreal-engine) prefer polling to notification and avoid duplicated state;
  - Unity 6.3 [recommends](https://docs.unity.com/en-us/engine/6000.3/manual/uitoolkits/ui-system-compare.md) its UI Toolkit for the editor over its older immediate-mode UI;
  - Zed [wrote GPUI](https://zed.dev/blog/videogame): rectangles computed in a shader, shadows, text, icons and images are enough for almost all of its interface;
  - the [RAD Debugger](https://github.com/EpicGamesExt/raddebugger) (MIT) has its own core whose API is called each frame. That form fits panels written like ours.
- **Limits of ImGui for this aim.** It [states](https://github.com/ocornut/imgui) that it targets tools and has no text shaping, right-to-left text or accessibility. A custom look needs widgets drawn by us.
- **Others.** Qt brings [LGPL duties](https://www.qt.io/development/open-source-lgpl-obligations) and a second renderer. [RmlUi](https://github.com/mikke89/RmlUi) (MIT) draws through the application and has text input; no docking, tree or table was found in its documentation.
- **Our cost.** About 550 ImGui calls in 12 editor files, 253 of them in the Inspector. Most need a dozen kinds of widget.
- **Keys.** Unity, Unreal and Godot all use W, E and R to move, rotate and scale ([Unity](https://docs.unity.com/en-us/engine/current/manual/working-with-scenes/scenes-manage-gameobjects/positioning-game-objects), [Unreal](https://dev.epicgames.com/documentation/en-us/unreal-engine/viewport-controls-in-unreal-engine), [Godot](https://docs.godotengine.org/en/stable/tutorials/3d/introduction_to_3d.html)). Godot uses T for local axes and Ctrl held to snap.
- **Several entities.** ImGui has `BeginMultiSelect`. It supports trees, but the application must keep a flat list of the visible rows to resolve a range ([wiki](https://github.com/ocornut/imgui/wiki/Multi-Select)). ImGuizmo takes a mode (local or world), a snap and a delta matrix, enough to move a group around one pivot.
- **Font and icons.** Inter is under the SIL Open Font License 1.1, which allows bundling ([Inter](https://github.com/rsms/inter)). Lucide is under ISC, some icons under MIT ([license](https://lucide.dev/license)). Not confirmed: that Lucide ships a font file. T002 checks it, otherwise builds one from the SVG files.
- **Clicking the interface in tests.** Dear ImGui Test Engine is free for individuals and open-source projects, under its own licence and not MIT ([licence](https://raw.githubusercontent.com/ocornut/imgui_test_engine/main/imgui_test_engine/LICENSE.txt)).
- **Reflection.** GCC 16 has C++26 reflection behind a flag ([PR 120775](https://gcc.gnu.org/bugzilla/show_bug.cgi?id=120775)). Microsoft's [conformance page](https://learn.microsoft.com/en-us/cpp/overview/visual-cpp-language-conformance) (2026-12-16) does not list it. Apple Clang was not checked. A table of fields written by hand remains the only choice for the three compilers of the project.

## Constraints

- One window, no floating system windows (ADR-0010, KI-0009). ImGui stays out of `aurore_editor_core`.
- Command names are stable: scenarios and automation call them.
- Golden images are taken from the lit view at a fixed size, with their own path. They must not change.
- A saved ImGui layout is never replaced today (0018). A new layout needs an exception, asked in D2.
- TD-0013: the UI renderer binds an image group per change of image. A cache would change the RHI's lifetime rules, so M49 measures and does not change it.
