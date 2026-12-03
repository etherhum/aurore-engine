# Spec: 0028 - Environment import command (MAINT-0028)

Status: COMPLETE (2026-12-03; PR#149 delivered; was IN_PROGRESS from 2026-12-01 and DRAFT) — a small maintenance task prepared by 0024:T007 and scheduled by the human on 2026-12-01 ("A standalone small maintenance task right after M22, before M23 T000", recorded in 0024:T007). It is not an engine milestone and changes no architecture; it closes [KI-0020](../../../docs/known-issues.md).

## Purpose and ownership

M22 (HDR skylight) delivered the environment asset kind, its importer API `AssetManager::import_project_environment` and the editor that lists, previews and assigns environments, but no editor command calls the importer: a new Radiance `.hdr` copied into `Assets/` stays invisible until a sidecar is written by hand (KI-0020, found live by 0024:T006). This maintenance item adds the missing command so a user can bring their own environment into a project from the editor, following the existing File > Import Mesh pattern ([ADR-0019](../../../docs/decisions/ADR-0019-project-assets-static-import.md) section 5, `editor/asset_import.hpp`) and the environment contracts of [ADR-0023](../../../docs/decisions/ADR-0023-hdr-skylight.md) (sections 1 and 2, the T002 and T005 as-built sections).

[ROADMAP](../../../ROADMAP.md) and [MILESTONES](../../../MILESTONES.md) own order and dependencies (M23 depends on this item); [PROJECT_STATUS](../../../PROJECT_STATUS.md) owns the checkpoint; [tasks](tasks.md) owns the one task.

## Requirements

- **R1 - Import command.** The File menu offers "Import Environment..." which opens the native file dialog for `.hdr` files and imports the chosen file into the open project through `AssetManager::import_project_environment`, with the same rules as Import Mesh: the file is decoded and validated first (a refused file changes and writes nothing and gives one diagnostic with the specific cause); a file already under the project's `Assets/` is registered in place; any other file is copied to `Assets/Environments/<name>.hdr` and an existing destination is refused, never overwritten; the sidecar and the catalog entry are created (a file already under `Assets/` that is imported again keeps its id, and a file copied from outside is copied once: importing the same outside file a second time is refused because the destination exists); any failure after a copy removes the files this call created.
- **R2 - Visible result.** The imported environment appears in the Assets window (the browser refreshed, its thumbnail drawn) and in the Scene window's environment list without a restart or a manual Refresh; a single status line says what was imported or why not. The command does not change the scene, the selection or the undo history (assigning is the existing combo or drop).
- **R3 - Failure paths and contracts.** No project open, an unreadable file, a non-Radiance or invalid image (the T002 refusals: header, format, orientation, 2:1 aspect, width above 4096, truncation), a sidecar of another kind and an id clash each fail with a diagnostic and no side effect; the environment contracts, picking, the other import paths and the lit samples are unchanged.
- **R4 - Behavioral and live acceptance.** The ImGui-free import logic is tested as behaviour (a temporary project: in place, copied, re-import, every refusal, cleanup after a failure, destination exists), and the real editor on real Vulkan hardware with validation on imports a good and a bad `.hdr`, shows the new environment in the browser and the Scene combo, assigns it and sees the lighting, restarts and sees it again, with logs inspected.

## Bounded non-goals

No new asset kind, format or dependency, no EXR, no environment authoring change, no scene-schema or ADR-0023 change, no drag-and-drop from outside the editor, no batch import, no reimport/hot reload, no change to the sample content.
