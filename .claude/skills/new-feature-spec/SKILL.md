---
name: new-feature-spec
description: Scaffold a new Aurore feature folder (.specify/specs/NNNN-slug with spec.md, plan.md, tasks.md) once the human has approved a new feature. Use when creating a feature spec, not for editing an existing one.
---

# New feature spec (Aurore)

Only after a human-approved roadmap/milestone decision (AGENTS.md 7); the
scaffold is a draft, never an approval.

1. Number: next free `NNNN` after the highest folder in `.specify/specs/`
   (gaps such as 0027 stay reserved unless the roadmap says otherwise).
2. Create `.specify/specs/NNNN-slug/` with:
   - `spec.md`: status DRAFT, objective, requirements R1..Rn, non-goals,
     acceptance, referenced ADRs/known issues.
   - `plan.md`: implementation boundary, affected modules (`docs/architecture/code-map.md`),
     validation plan (CPU tests, live check via `live-editor-check`).
   - `tasks.md`: header like existing features (status line, shared task
     contract, `## Atomic tasks`), tasks following
     `.specify/templates/task-template.md` (ID, Weight, Depends on,
     Requirements, Scope, Read, Acceptance, Validation, Evidence).
3. Mirror an existing recent feature (e.g. `0028-environment-import`) for
   layout; read it with ranges, its lines are long.
4. Register the feature in `MILESTONES.md`'s execution index and
   `FEATURES.md` only as the approval specifies, then run
   `pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json`.
