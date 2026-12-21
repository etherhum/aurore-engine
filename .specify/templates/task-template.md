# Atomic task template

Use this record inside the owning feature's `tasks.md`; do not create a second task ledger. Copy only applicable fields. Replace example values before implementation.

Checklist states: `[ ]` pending, `[~]` in progress, `[!]` blocked,
`[x]` complete (`[v]` is retired by ADR-0039 and stays only in history). Preserve assigned IDs,
including suffixes. Cross-feature task references are fully qualified.

```markdown
- [ ] T003 — Observable bounded objective.
  Host: any
  Weight: light | heavy (optional; light tasks may share one PR, see ADR-0015 batching amendment and ADR-0039 Decision 7; absent = judged by the /next criteria, doubt = heavy).
  Depends on: T002
  Requirements: spec.md R2; accepted ADR and approval reference if applicable.
  Scope: affected systems/files; inherited or task-specific non-goals.
  Read: spec.md; relevant plan heading; affected contract/source references.
  Acceptance: observable behavior/boundary; not merely fields copied or compilation.
  Validation: focused local command/preset/tests and actual changed-path smoke; risk-triggered extra checks with reason; full applicable final CI. State expected outcomes.
  Evidence: a short bullet list, at most 800 characters per line: date, command/scenario, revision/environment, observed result and a pointer (PR, run id, log path), not the log.
  PR: the owned PR number and URL from `scripts/deliver.ps1 -Prepare`, recorded in the same PR before final CI.
```

Ledger header (ledgers 0040 and later, read by `scripts/update_state.ps1`):
`Milestone: M39`, `Feature-ID: F4001` (comma-separated when several), then
`Status: IN_PROGRESS | COMPLETE | DRAFT` with at most one short line of notes.

Every new record takes exactly one Host of `any`, `windows` or `mac`. Put GPU
and interactive checks under Validation. CI scope remains independent. Use
`Approval: pending` for an unresolved human decision. List dependencies in
execution order and make convergence depend transitively on all tasks.
Use `Depends on: none` for a root task. Local dependencies may use `T002`;
external dependencies use e.g. `0014:T011`. Order tasks by declared
prerequisites. A blocked task adds its exact blocker and unblock condition.

Add migration, ABI/shader layout, security, performance, or documentation
requirements only when the task affects those contracts. Link the owning
spec/ADR; do not repeat its decisions or invent a separate approval rule.

Use AGENTS's focused-local-validation rule for routine quality commands, not
a copied six-preset local checklist. Preserve explicit behavioral/GPU/UI/
performance acceptance and approval gates. One coherent task includes its
necessary callers/tests/docs; split only independent behavior or material
approval/ownership/review boundaries, not small helpers or file count alone.

A task is complete only after required acceptance/review/validation and actual
delivery under ADR-0039. Its own PR marks it `[x]` with its evidence and `PR:` line
and keeps the checkpoint on it in phase `publication`; that PR is delivered when
MERGED at the reviewed head with a passing `quality-gate` and owned cleanup done.
Only merged work reaches `main`, so `main` never claims unmerged work. Never record
CI, merge or cleanup facts that GitHub already holds; `scripts/verify_delivery.ps1`
reads them on demand. Missing GPU/UI/tool/CI evidence stays pending, and the task
stays `[~]` or `[!]`. No receipt, closure or bookkeeping PR and no direct main
commit. Historical `[v]` and `Publication:` lines stay as written. Individual
completion never implies final feature convergence/DoD.

Keep evidence entries concise: command,
result, pointer, about 800 characters per line at most (since 2026-12-03:
older ledgers have lines of up to 11 KB that every `/next` pays for in
context). Put long observations in the PR description or a linked file under
the feature directory instead. Commit raw artifacts (screenshots, logs,
captures) only when they cannot be regenerated.

For amendments, record date, exact changed scope, approval where required,
and evidence; preserve historical provenance instead of rewriting it as
if the new contract had always existed.
