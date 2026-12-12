# Workflow v2: exact texts for approval (0040:T000)

These are the texts [ADR-0039](../../../docs/decisions/ADR-0039-workflow-v2.md) installs:
- the constitution changes (A), installed by T001 (sections 4 and 6) and T004 (the rest);
- `next.md` (B), installed by T001 (delivery) and T004 (the whole text);
- the task template (C), installed by T001;
- the AGENTS.md outline (D), installed by T004.

Approved by the human on 2026-12-11 ("Approuver tel quel (Recommandé)"). The "nightly" wording became "daily, at PC start" per the human's full-matrix answer (ADR-0039 Decision 5). From here, T001-T004 install them verbatim. A wording change that alters meaning needs a new approval.

## A. Constitution 2.0.0 (replaced sections only)

**Section 4, "Repository is the memory", second half, replaced:**

> A task is delivered when the PR that carries its own `[x]` state and evidence is MERGED at its reviewed head with a passing `quality-gate`. Only merged work reaches `main`, so `main` never claims unmerged work. Delivery facts (merge commit, CI run) are read from GitHub when needed, never copied by hand (ADR-0039).

**Section 5, rows replaced:**

| Document | Owns |
|---|---|
| `MILESTONES.md` | Milestone index, dependencies, scope and exit criteria; the index `State` column is generated from the ledgers |
| `FEATURES.md` | Global feature catalog with stable IDs; checkboxes generated from the ledgers |
| `PROJECT_STATUS.md` | Generated execution checkpoint, plus human-written pending decisions, blockers and notes |
| `.specify/specs/<id>/tasks.md` | Task definitions, state and concise evidence, completed in the task's own PR |
| `.claude/commands/next.md`, `objective.md` | Tool adapters for the one-task execution and objective-planning protocols |

Generated content is never edited by hand; the offline checker enforces this.

**Section 6, "Definition of Done", two changes:**

- The bullet "Sanitizers (ASan/UBSan, Debug CI) passing" becomes:

  > ASan passing on every PR; the full matrix (Release builds, UBSan, full clang-tidy) passing in the daily full run and before a milestone converges.

- The paragraph that starts "Single-PR delivery does not assert future success" becomes:

  > A task is complete when its own PR is MERGED at the reviewed head with a passing `quality-gate` and owned cleanup is done. An unmerged or failed PR leaves the task incomplete on `main`. Feature/milestone closure still requires every applicable DoD, a passing full-matrix run on the converging head and recorded final convergence.

**Section 9, sentence added:**

> For an objective planned through `/objective`, the human approves its design decisions in one batch. Agents then execute within that batch and stop for approval on any material deviation, destructive or irreversible action, or decision outside it.

**Changelog entry:**

> 2.0.0 (2026-12-xx): Human-approved workflow v2 (ADR-0039, 0040:T000):
> - same-PR completion replaces the `[v]` snapshot and the fold-forward record;
> - generated state;
> - one decision batch per objective;
> - per-PR CI with a daily (at PC start) and pre-convergence full matrix.
>
> Approval classes, exact-head protected merge, GPU/UI acceptance and convergence are unchanged.

Section 3 (platform) changes in M46, under ADR-0038.

## B. `.claude/commands/next.md` v2 (whole file)

```markdown
---
description: Execute or resume exactly one Aurore task (or one light batch), then stop.
---

# Aurore /next

Takes no arguments; reject any. Host instructions and permissions stay binding.

## 1. State
- Read the constitution and the PROJECT_STATUS checkpoint (generated).
- Inventory branch, HEAD and staged, unstaged and untracked changes. Never reset, stash or overwrite others' work; unexplained changes block the task.
- Run `pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json`. `consistent: false` blocks.
- Check the last daily full-matrix run on `main` (`gh run list --workflow CI --branch main -L 5`; the full runs come from schedule or dispatch). A failure blocks: select or add its fix task first.

## 2. Recover, then select
- If the selected task's branch has an open PR, resume it: fix, then `scripts/deliver.ps1`. Never start another task meanwhile.
- Otherwise take the first task that is not `[x]` in the active ledger's order. A `[!]` task stays selected: report its blocker and stop.
- **Light batch:** the selected task plus up to four immediately following light tasks may share one PR. A task is light when it is declared `Weight: light`, or when it has no approval, GPU/UI acceptance, public API, data-model, format, threading, renderer or dependency change. When in doubt, it is heavy.
- When the milestone is complete, continue with the next milestone that `/objective` registered. If there is none, report and stop.

## 3. Context and contract
- Read the spec, the selected task(s) and their `Read:` set, and the ADRs they name. Find with grep and read in ranges, never whole large files.
- Work only within the approved objective batch, the spec and the ADRs. Stop and ask (grouped questions, options, a recommendation) before any of these:
  - a material design change, a public API, data-model, format, dependency, threading or renderer change outside the batch;
  - a destructive or irreversible action;
  - a GPU/UI check that needs the human.

## 4. Implement
- Branch `feature/<id>-<slug>` from `main`, and mark the task `[~]`.
- Implement the task, its callers, tests and docs; nothing out of scope.
- Use subagents only for independent slices. Main owns integration, state and delivery.

## 5. Validate
- One Debug preset, then build, then `ctest -L <affected modules>`, then exercise the changed path.
- GPU/UI changes need a live run on the real editor (`live-editor-check`) with a clean validation log. A build or a screenshot is not proof.
- Never suppress a failure or claim an unrun check. After two failed diagnosis-and-fix cycles, record the blocker as `[!]`, then stop.

## 6. Complete in the same PR
- Before delivery, in the same branch:
  - mark the task `[x]` with concise evidence (at most 800 characters per line: command, result, pointer) and `PR:`;
  - run `scripts/update_state.ps1`, then `verify_project_state.ps1 -CheckTracked`;
  - at milestone end, record convergence (code vs spec vs plan vs tasks) and the human demo, and require a passing full-matrix run on this head (`gh workflow run CI -f full=true`).
- Stage explicit paths only, review the staged diff, and commit (Conventional Commits).
- Run `scripts/deliver.ps1 -Task <id>`. It pushes, opens the PR Ready, waits for the current-head `quality-gate`, merges at the exact head and cleans up. If CI fails, fix, commit and run it again; never copy statuses.

## 7. Report and stop
- Report the task(s), the outcome, the checks run and their results, the PR and merge, anything not verified, and the human demo (or why there is none).
- Stop.
```

## C. Task template, changes

- States: `[ ]` pending, `[~]` in progress, `[!]` blocked, `[x]` complete. `[v]` is retired; historical `[v]` and `Publication:` lines remain valid history.
- Fields: `Weight`, `Depends on`, `Requirements`, `Scope`, `Read`, `Acceptance`, `Validation`, `Evidence`, `PR`. The `Publication:` field is removed.
- Evidence is a bullet list, at most 800 characters per line, enforced for ledgers 0040 and later.
- The ledger header becomes three lines, `Milestone: M39`, `Feature-ID: F4001`, `Status: IN_PROGRESS | COMPLETE | DRAFT`, plus at most one line of notes.

## D. AGENTS.md outline (T004 writes the text within this outline)

Target: about 12 KB, against 25.7 KB today.

| Current section | v2 |
|---|---|
| 0 Before any significant task | Kept, shortened: the read set and the find-then-read rule. |
| 1 Core workflow | Rewritten: objective, then one decision batch, then milestones and tasks, then `/next` per task, with same-PR delivery and generated state. |
| 2 / 2bis Tasks, focused validation | Kept, shortened; the CI split is described. |
| 3 / 3bis Convergence, human demo | Kept. |
| 4 Documentation update rule | Kept; generated files are excluded. |
| 5 / 6 ADRs, research-first | Kept. |
| 7 / 8 Approval gates, question priority | Kept unchanged, plus the objective-batch rule. |
| 9 Safety | Kept unchanged. |
| 10 Agents | Lists `planner` (the `/objective` researcher) and the existing roles. |
| 11 Git workflow | Replaced by `deliver.ps1` plus the invariants: explicit staging, no force-push, exact-head merge, owned cleanup. |
| 12 / 13 DoD, toolchain | Kept as pointers. |
| 14 Code map and budget | Moved to the generated `docs/architecture/code-map.md`; AGENTS.md keeps the reading-budget rules only. |
| New: other tools | opencode and Cursor read AGENTS.md; commands are plain Markdown in `.claude/commands/`. |
