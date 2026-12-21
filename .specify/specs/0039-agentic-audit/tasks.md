# Tasks: 0039 - Agentic foundation audit

Status: COMPLETE (2026-12-11, PR#256-PR#257: T000-T001 delivered, T001 converged M38 and prepared the 0040 M39 bundle; full status history in Git)

## Shared task contract

- **States** follow [the atomic template](../../templates/task-template.md): `[ ]` pending, `[~]` in progress, `[!]` blocked, `[v]` validated awaiting delivery, `[x]` complete.
- **Order:** two tasks, T000 then T001.
- **Minimum common read:** the injected repository instructions; the constitution; PROJECT_STATUS's checkpoint; the MILESTONES execution index; spec.md; the selected task; ADR-0038.
- **Before successor execution:** verify the predecessor's PR delivery (ADR-0015) and fold it on the next ordinary branch.

## Atomic tasks

- [x] T000 — Record the program, close M35 and audit the code base.
  Weight: heavy
  Depends on: 0038:T006
  Requirements: spec.md R1-R4; ADR-0038.
  Scope:
  - the M35 fold;
  - ADR-0038 and its ROADMAP/MILESTONES/FEATURES/PROJECT_STATUS registration;
  - this bundle;
  - the read-only audit and its report `docs/audit/2026-12-codebase-audit.md`.
  - Non-goals: no source, build or protocol change.
  Read: common read set; `scripts/verify_project_state.ps1`; the audited slices (through subagents).
  Acceptance:
  - M35 is COMPLETE from its verified delivery;
  - the program is registered;
  - the report covers every R3 question with evidence-backed, prioritized findings and a re-planned stage list.
  Validation: V-DOC.
  Evidence: 2026-12-11, Windows 11 10.0.26200, branch `feature/0039-agentic-audit` from main `d8593ef`, documentation only.
  - **Predecessor delivery:** 0038:T006 (PR#255) verified with `scripts/verify_delivery.ps1 -Pr 255` (delivered: true) and folded; M35 and F3801 are COMPLETE.
  - **Program:** registered as ADR-0038.
  - **Audit:** five read-only slice audits plus measurements by Main; critical findings re-checked against the source.
  - **Report:** [docs/audit/2026-12-codebase-audit.md](../../../docs/audit/2026-12-codebase-audit.md), with 70 findings, the target architecture, the tooling design and the re-plan.
  - **Checks:** `verify_project_state.ps1 -RequireReady -Json` reports consistent and ready; 0 broken relative links.
  PR: [#256](https://github.com/etherhum/aurore-engine-archive/pull/256) (sole owned PR).
  Publication: delivered — PR#256 reviewed `f55d1ef0b35c796a4c67409ba080afca3a45b908` MERGED at `b7ddece11c0facd8c99ea3f01839e0ead62faad8` (second parent equals the reviewed head); workflow `CI` run `48883926189` success including `quality-gate`; remote and owned local branch deleted (`scripts/verify_delivery.ps1 -Pr 256`, 2026-12-11, folded by 0039:T001).

- [x] T001 — Obtain the human's disposition of the audit and prepare the next stage.
  Weight: heavy
  Depends on: T000
  Requirements: spec.md R5; ADR-0038 Decision 1 (the re-plan needs the human's approval).
  Scope:
  - present the re-planned program and the audit's material decisions, with options and a recommendation;
  - record the answers exactly (an ADR-0038 amendment);
  - converge M38;
  - prepare the next stage's bundle.
  Read: common read set; the audit report; T000 evidence.
  Acceptance: the human's answers are recorded; M38 has converged; the next bundle is prepared and registered as approved.
  Validation: V-DOC.
  Approval gate: REQUIRED; T000's verified delivery is required first.
  Evidence: 2026-12-11, branch `feature/0039-program-replan` from main `b7ddece`, documentation only.
  - **Predecessor delivery:** T000 (PR#256) verified with `scripts/verify_delivery.ps1 -Pr 256` (delivered: true) and folded.
  - **Human's answers** (AskUserQuestion): "Protocole d'abord (Recommandé)", "Un lot par objectif (Recommandé)", "Réduire + nightly (Recommandé)", "Oui, supprimer". They are recorded verbatim as the ADR-0038 amendment. The 3 clean, merged stale worktrees were removed locally.
  - **Re-plan:** ROADMAP now orders M39 workflow v2, M40-M41 tooling, M42-M45 architecture, M46 cross-platform, M47-M49 Metal, M50 UI.
  - **Next bundle:** `.specify/specs/0040-workflow-v2/` (R1-R8, tasks T000-T005), registered as DRAFT and opened by 0040:T000.
  - **Convergence:** R1-R4 were delivered by T000 and R5 by this task; no source change; M38's DoD is documentary.
  - **Checks:** the checker reports consistent; links resolve.
  PR: [#257](https://github.com/etherhum/aurore-engine-archive/pull/257) (sole owned PR).
  Publication: delivered — PR#257 reviewed `f3f645e4a36ef8790d65c2fcba1feff174234fbd` MERGED at `754ea1b10a223af5ecc459418c9f0ee3c89a8bbb`; workflow `CI` run `48885206922` success including `quality-gate`; branches deleted (`scripts/verify_delivery.ps1 -Pr 257`, 2026-12-11, folded by 0040:T000).
