# Plan: 0041 - Agent harness (M40 / Phase 0b-tooling)

Status: APPROVED (2026-12-12: ADR-0040 decision batch; prepared by 0040:T005)

## Authority and starting boundary

- [ADR-0040](../../../docs/decisions/ADR-0040-agent-tooling.md) owns the design; the audit's ED-1, ED-3, ED-4, ED-7, ED-9 to ED-11 and RND-6 findings are the starting evidence (re-verify each against the current code before changing it).
- Starting point: main after 0040:T005. `editor/main.cpp` (1,712 lines) holds the state; `editor/CMakeLists.txt` lists the editor sources; `tests/CMakeLists.txt` compiles 39 of them again.

## Order and slices

1. T001 library first: it moves files between targets only, so later tasks test editor code through one library.
2. T002 state object: mechanical extraction of `main()`'s locals and lambdas into `EditorApp`, in steps that keep the editor running (one commit per group of state).
3. T003 registry: wraps `MenuCommand` and the panel actions; panels keep their ImGui code and call commands. As built: the 21 menu commands plus `commands.list`. The Hierarchy header buttons and the Scene panel's Save and Load run commands. Edits aimed at one widget's target stay direct until M41 adds entity commands: per-node context entries, drops, Inspector fields and brushes. Their results still reach the one status line through `EditorApp::report`.
4. T004 entry points: flags in `editor_args`, New Scene as a command, the log sink and ring buffer in `core` logging.
5. T004a agent-agnostic workflow (ADR-0041): the protocols, roles and procedures move to `.agents/` with per-tool adapters; `scripts/dev.ps1` wraps the developer environment.
6. T004b isolates concurrent hot-reload tests after a daily CI failure. T008 converges M40 (R1-R4, R8). New Scene checks the UTF-8 length of its Save destination before replacing the scene, as Load does.
7. Moved to [0042](../0042-editor-automation/plan.md) by ADR-0041: determinism, capture and GPU timings (old T005-T007, now 0042:T005a-T005c).

## Validation protocols

- **V-CPU:** msvc-debug configure and build, `ctest -L editor` (and the touched module labels), new behavioral tests per requirement.
- **V-LIVE:** the real editor on a temp copy of `projects/Sandbox` (`live-editor-check`), Vulkan validation clean, the changed path exercised (menus, shortcuts, flags and logging).
- **V-CI:** the per-PR gate; the full matrix before convergence (T008).
- **New Scene regression:** on Windows with code page 1252, copy the Sandbox manifest into a temporary project with an empty `Assets` directory. Use a folder name of 150 euro signs so the full `Assets/Scenes/untitled.json` path exceeds 511 UTF-8 bytes. Open it with `--project`, then choose File > New Scene. Expect a path-length error, the same hierarchy and the original Scene file field.

## Human demo

From the repository root in PowerShell 7 on Windows with a Vulkan GPU and validation layers, run the MSVC Debug build and start a temporary Sandbox copy.

```powershell
./scripts/dev.ps1 configure
./scripts/dev.ps1 build
./scripts/dev.ps1 editor -Scene Assets/Scenes/sky_scene.json
```

1. Check that the viewport shows the room and the hierarchy includes Floor and the walls.
2. Choose **File > New Scene**. The hierarchy clears. Click **Create Entity** in Hierarchy, then **Save** in Scene.
3. Check that the status shows `Assets/Scenes/untitled.json` under the temporary project. Press Escape to close the editor.
4. Open the `editor.log` printed as `log=` by the script. Look for the sky scene reload, the new Save target, the save and a clean exit with no Vulkan validation messages.

## Risks

- The `main()` extraction touches the wiring hub (1,712 lines): keep commits small, rerun the live editor after each step, and never change behavior in the same commit as a move.
- Project paths outside the Windows code page can fail at startup ([KI-0023](../../../docs/known-issues.md#ki-0023--project-paths-outside-the-windows-code-page)). Use a representable path for the demo.
