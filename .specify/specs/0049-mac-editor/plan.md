# Plan: 0049 - The scene renderer and the editor on the Mac

Status: APPROVED (2026-12-24) — [decision batch](spec.md#decisions), [ADR-0052](../../../docs/decisions/ADR-0052-mac-editor-and-image-parity.md)

## Boundary

- Host files follow the existing names: `editor/*_mac.cpp` beside `*_win32.cpp`, `tools/aurore_cli/host_mac.cpp`. The CI scope already knows them.
- Shared code that changes: `editor/main.cpp`, `user_settings.cpp`, the viewport layout, the menu texts, the golden command and the build files.
- The renderer, the render graph, the shaders and the RHI do not change. A Metal defect is fixed in `engine/rhi/metal/src`. A need beyond that stops the task.

## Design

- **ImGui platform.** `imgui_platform_mac.cpp` feeds ImGui's SDL3 backend through the private hook of ADR-0047 Decision 2. `imgui[sdl3-binding]` is on for macOS only.
  The same private header lends it the SDL window (`sdl_window`, T002). While the mouse is captured, ImGui gets no input except released buttons.
- **Settings.** `~/Library/Application Support/Aurore/editor_settings.json`, the Mac's usual place.
- **Shortcuts.** One function gives the text of a shortcut for the host. A captured mouse listens to Cmd+P on the Mac, through the new `platform::Key::Command`.
- **Density (D4).** The layout takes the scale of the framebuffer: render size in pixels, display size in units. A fixed `--render-size` ignores it,
  so golden images do not depend on the display.
  T002 already converts the rectangle of a captured mouse to pixels and the camera drag to units, because Play and the camera were wrong on a Retina display.
  T003: half resolution means half of the display's pixels in each direction on any display, so it also works at 100%. It is off by default and kept in
  `editor_settings.json` as the optional key `half_resolution`, since R1 keeps the settings between runs. The preview pane follows the display, not this
  option. Thumbnails keep 128 pixels: a row shows 96 at 200%.
- **References (D2).** The Windows set stays in `tests/golden/`, the Mac set goes to `tests/golden/metal/`. The case list stays one file.
  On the Mac each case needs zero changes against its own set and passes the FLIP limit against the Windows set. `update` writes the set of the host only.
  The Mac set is made and compared without shader validation, which alters some pixels (T001). A run with it checks the messages and the FLIP limit only.
  T004 found that `grass` and `foliage` do not repeat every pixel. The human approved a Mac limit for these two on 2026-12-24 ("Set the limit"): 200 pixels,
  16 levels, in the suite under `metal` ([KI-0029](../../../docs/known-issues.md)). FLIP alone let 12 of 20 images with a planted fault pass, so the Mac set stays necessary.
- **Metric (D3).** Both the mean and the worst 40x40 tile are reported. The limit applies to the worst tile. Proposed: 0.075, between 0.049 (worst scene) and
  0.108 (mildest fault). T001 confirms the values with NVIDIA's code, T004 with faults planted in the renderer. One limit for every scene unless evidence says otherwise.
- **Default quality (D5).** `default_quality_level` keeps its form, from capabilities and memory, with no separate Mac profile. Only its limit for shared memory moves.
- **Second queue (T009, deferred).** A second `MTL4CommandQueue`, ordered with the first by shared events. The graph already schedules `AsyncCompute` passes and Vulkan runs them.
  The gain is the GPU frame of the same build with `--async-compute on` and `off`, at a fixed GPU clock. It counts only beyond the spread of repeated runs.
  Without a gain the code is not merged: the task delivers the numbers and `async_compute` stays false.
- **Launching.** `posix_spawn` with an argument list and no shell. The CLI looks beside itself, then in the build tree, as on Windows.

## Order

1. T001 the metric, then T002 the editor: they are independent.
2. T003 to T005 on the Mac.
3. T006 the workflows by hand. The Mac editor is usable here: a demo is possible before the performance work.
4. T007 the measurements, then T008 the default quality. T009 and T010 are deferred ([spec](spec.md#requirements), R7 and R8).
5. T011 on Windows, then T012 converges.

Everything but T011 runs on the Mac.

## Validation

- **M.** `scripts/dev.sh configure`, `build`, `test` and `tidy` with `macos-debug`, and `macos-asan` for lifetime work.
- **MG.** The golden cases on the M2 Pro twice: without shader validation against both sets, then against the Windows set only with `MTL_DEBUG_LAYER=1`, `MTL_SHADER_VALIDATION=1` and `MTL_SHADER_VALIDATION_REPORT_TO_STDERR=1`: no message.
- **G.** The nine cases on Windows, zero changed pixels, logs read through teardown ([live-editor-check](../../../.agents/procedures/live-editor-check.md)).
- **P.** State checks, and the scope and inventory fixtures when paths or cases move.

## Workflows on the Mac (T006)

M2 Pro, macOS 27.3.1, built-in display at 2x, 2026-12-24. A `macos-asan` build with Metal's API validation ran two sessions, the first with shader validation too.
The files, the project folder and the scenes had accented names. "Real" means the mouse and the keyboard, "command" the editor's command line.

| Workflow | How | Result |
| --- | --- | --- |
| Open a scene | real | Works. The dialog starts in the scenes, and other files are gray. Cancel changes nothing |
| Save As | real | Works. macOS asks before it replaces a file. **Fixed:** the name was written with separated accents |
| Import a mesh, a glTF folder, an environment | command | Works. A missing file is refused with a message |
| Import a height map and a texture | real | Works, and undo restores the terrain |
| Assets | real | Search, and dropping a mesh into the view, work |
| Materials | real | Works. A name with an accent or an apostrophe is refused with a message, by the rule shared with Windows |
| Move with the gizmo, frame, pick | real | Works |
| Sculpt, paint, add and erase plants | real | Works. One undo entry for each stroke |
| Undo and redo | both | Works, with Cmd+Z and Cmd+Shift+Z |
| Play with a captured mouse | real | Walk, look, jump, Escape and Cmd+P work, and the scene is restored. The speed of `look` is KI-0027 |
| Play with a gamepad | tests | Not tried with a real gamepad: none at hand. Tests use a virtual one |
| Shader hot reload | tests | The editor has no such workflow. `aurore_shader_tests` covers the watcher |
| Resize, zoom, splitters | real | Works, also during Play |
| Minimize and restore | real | Works. The mouse is released, and the editor uses 1.2% of a core |
| Quality and half resolution | command | Works |
| Another display scale | | Not run here: one display only. T003 covers 1x and 2x with tests |
| Close with unsaved work | real | Closes without a question, as on Windows: KI-0030 |

- **Validation:** no message from ASan or Metal in either session, through teardown.
- **Metal objects at exit:** none of Aurore's. `leaks` finds 0 after 12 rounds of four scenes, and memory returns to the same level. The heap still holds 4 buffers and 3
  depth states, and so does a small program that releases everything: the driver keeps them. Four buffers leaked on purpose in that program are counted.
- **Fixed:** `scripts/dev.sh editor` ran without Metal's API validation, because the editor asks for it after its window exists. The script now sets it.
- **A quick click:** two clicks made by the test tool landed where the pointer went next. A test sends such a click in one frame, and it lands correctly.

## Convergence (T012)

The code of M48 was read against R1 to R8, this plan and ADR-0052. Differences and limits, accepted:

- **Second queue and table of features by backend** (R7, R8): deferred by the human on 2026-12-24. `async_compute` stays false on Metal.
- **Speed** (R6, D5): six scenes hold 120 frames per second at full density. `grass`, `grass_low` and `foliage` take 28 to 47 ms, mostly in their shadow cascades. M50 is planned for them.
- **Exact Mac images** (R4): `grass` and `foliage` have a limit of 200 pixels and 16 levels (KI-0029), and a fault below it is hidden from the exact comparison.
- **Mouse speed** (KI-0027): accepted at T011. No angle was measured.
- **Not tried on either host:** a real gamepad, and a move between displays of different scales.

Corrected here: step 1 of the demo promised trees and grass in the tab that opens first, which draws neither. The architecture page, macos.md and the README still
described a Mac without scenes or editor. No requirement lacks evidence, and no code changed except one comment.

What the editor UI (M49) needs from here:

- **One set of code for both hosts.** Only the ImGui bridge, the dialogs and the settings path differ. Shortcut texts come from `menu_shortcut`, and the keys are read by hand in
  `editor_app.cpp`: a keymap would hold both, with Cmd on a Mac.
- **Sizes in ImGui units.** Images are rendered at `viewport_density`, while the platform gives and takes mouse positions in pixels. A new panel that shows an image has to convert both.
- **A font.** The present one has few characters: others show as `?`, although the text itself is intact.
- **Unsaved work** (KI-0030): the editor does not record whether the scene changed, and closing does not ask. The human decides on the behavior.
- **Menus and Escape:** Escape does not close a menu, since ImGui's keyboard navigation is off.
- **From the [audit](../../../docs/audit/2026-12-codebase-audit.md):** ED-8 and ED-12. ADR-0045 Decision 6 puts reflection (CORE-13) before this milestone, so its `/objective` has to settle that first.
- **A check of the panels.** The golden images cover the view, not the interface around it.

## Risks

- Shared editor code changes on a Mac without a Windows GPU at hand. CI builds and tests it there; T011 runs it before the milestone closes.
- Times at a changing GPU clock mislead. T007 fixes the clock or says how it accounts for it.
- A macOS update may change some pixels. The FLIP limit then tells a harmless change from a defect before the Mac set is updated.
- The editor adds build time to the Mac jobs of each PR. T002 records it.

## Human demo

1. On the M2 Pro, `scripts/dev.sh build`, then `scripts/dev.sh editor --scene Assets/Scenes/vegetation_scene.json`: the editor opens on a copy of the
   Sandbox project, sharp on the Retina display. It starts on the plain Viewport tab, which shows the terrain only: click the Renderer tab for light, shadows,
   trees and grass. Move the camera, select and move an object, Cmd+Z, press Play.
2. `build/macos-debug/tools/aurore_cli/aurore golden compare`: nine cases pass, with their FLIP values.
3. On Windows, the same command: nine cases, zero changed pixels.

4. The [frame-time page](../../../docs/performance/mac-frame-times.md).

Caveats: a real Mac and a user session are needed. Debug is slower than Release.
