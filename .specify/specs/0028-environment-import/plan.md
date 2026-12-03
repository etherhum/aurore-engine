# Plan: 0028 - Environment import command (MAINT-0028)

Status: COMPLETE (2026-12-03; PR#149 delivered; was IN_PROGRESS from 2026-12-01 and DRAFT) — prepared by 0024:T007; one task, executed when selected by `/next` after M22's terminal delivery is verified.

## Authority and starting boundary

[Spec](spec.md) owns R1-R4; [tasks](tasks.md) is the only ledger; [research](research.md) records the source facts. The design is an additive editor command following an established local pattern, so it is autonomous under AGENTS section 7 (the scheduling itself was the human's decision); the task records its exact bounded choices (the menu spelling, the destination folder, the dialog filter, the status text). A change of the importer API, the sidecar format, the scene schema or an ADR returns to human disposition.

## Fresh-session recovery

Read the constitution, PROJECT_STATUS, the MILESTONES index, the spec, the task and `editor/asset_import.{hpp,cpp}`; verify the predecessor delivery (M22's 0024:T007) with `gh`/git; create the ordinary task branch and reconcile observed facts there; run the offline state checker; execute only T000.

## Implementation boundary

`MenuCommand::ImportEnvironment` and its menu text, enabled rule and dispatch (`editor/menu_bar.*`, `menu_bar_draw.cpp`, `main.cpp`); an ImGui-free `editor/environment_import.{hpp,cpp}` (or an addition to `asset_import`) taking the manager and the chosen path and returning the same `ImportResult`-style outcome as `import_model`; the browser refresh and the Scene panel's environment list refresh after a success; CPU tests in `tests/test_editor_environment_import.cpp` (listed explicitly in `tests/CMakeLists.txt`) with a temporary project. The Windows file dialog is the one `Import Mesh` already uses with an `.hdr` filter.

## Validation

V-CODE: one msvc-debug configure/build, the affected behavioural tests (the new file and `test_environment_asset.cpp`, `test_editor_environment.cpp`, `test_editor_menu_bar.cpp`), and the changed-path editor run; full protected CI at the end. V-GUI (real editor, validation on, a temporary copy of `projects/Sandbox`, Escape closes the editor): import a generated 2:1 `.hdr` from outside the project (copied to `Assets/Environments/`), import it again (refused: the destination exists, nothing written), register an `.hdr` already inside `Assets/` and again (same id, one entry; the Sandbox copy's sample is such a file once its sidecar is removed), import a 64 x 64 file, a truncated file and a PNG renamed `.hdr` (one diagnostic each, nothing written), see the new asset in the Assets window and the Scene combo, assign it, save, restart and load; inspect the complete logs. Drive the native dialog with `WScript.Shell.AppActivate("Import Mesh")` and `SendKeys` (it ignores synthetic mouse input).

## Delivery

One owned draft-to-Ready PR under ADR-0015; the delivery line is folded by the next ordinary task (0025:T000). On delivery KI-0020 is resolved.
