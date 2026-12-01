# Tasks: 0028 - Environment import command

Status: DRAFT (2026-12-01) — one task, prepared by 0024:T007 and scheduled by the human; pending until selected by `/next` after M22's terminal delivery is verified.

## Shared task contract

Checklist states follow [the atomic template](../../templates/task-template.md): `[ ]` pending, `[~]` in progress, `[!]` blocked, `[v]` validated awaiting delivery, `[x]` complete. Minimum common read: injected repository instructions; constitution; PROJECT_STATUS selected checkpoint; MILESTONES execution index; complete spec.md; the plan; ADR-0015 and the toolchain delivery record when recovering/delivering. Before successor execution verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015's 2026-10-15 amendment) and reconcile only observed completion on this ordinary task branch, then run the offline state checker; never create a bookkeeping PR.

## Atomic tasks

- [ ] T000 — Implement the File > Import Environment... command (KI-0020).
  Weight: heavy
  Depends on: 0024:T007
  Requirements: spec.md R1-R4; ADR-0019 section 5 and ADR-0023 sections 1 and 2 (existing contracts, unchanged).
  Scope: the command, its menu wiring, the ImGui-free import logic with CPU tests, the browser and Scene-list refresh and the status line, exactly as the plan's implementation boundary; no importer, sidecar, scene-schema or ADR change and no non-goal of the spec.
  Read: common read set; `editor/{asset_import,menu_bar,menu_bar_draw,asset_browser_panel,environment_authoring,main}.*`; `engine/assets` `import_project_environment`; `tests/test_{environment_asset,editor_environment,editor_menu_bar}.cpp`; KI-0020.
  Acceptance: a user imports a good `.hdr` from the File menu, sees it in the Assets window and the Scene combo without a restart, assigns it and gets the lighting; a bad, truncated or renamed file gives one diagnostic and writes nothing; importing an in-project file again returns the same id and an existing copy destination is refused; the other import paths and the environment contracts are unchanged.
  Validation: V-CODE (one msvc-debug build, the affected behavioural tests, the changed-path editor run) and the plan's V-GUI scenario with inspected logs; full protected CI.
  Approval gate: none beyond the human's scheduling; an importer, sidecar or scene-schema change returns to human disposition.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED; on delivery KI-0020 is RESOLVED.
