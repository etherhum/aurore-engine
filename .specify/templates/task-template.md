# Atomic task template

Use this record inside the owning feature's `tasks.md`; do not create a second task ledger. Copy only applicable fields. Replace example values before implementation.

Checklist states: `[ ]` pending, `[~]` in progress, `[!]` blocked,
`[v]` validated awaiting delivery, `[x]` complete. Preserve assigned IDs,
including suffixes. Cross-feature task references are fully qualified.

```markdown
- [ ] T003 — Observable bounded objective.
  Weight: light | heavy (optional; light tasks may share one PR, see ADR-0015 batching amendment; absent = judged by the /next criteria, doubt = heavy).
  Depends on: T002
  Requirements: spec.md R2; accepted ADR and approval reference if applicable.
  Scope: affected systems/files; inherited or task-specific non-goals.
  Read: spec.md; relevant plan heading; affected contract/source references.
  Acceptance: observable behavior/boundary; not merely fields copied or compilation.
  Validation: focused local command/preset/tests and actual changed-path smoke; risk-triggered extra checks with reason; full applicable final CI. State expected outcomes.
  Evidence: date, command/scenario, revision/environment, observed result and durable reference. At most about 800 characters per Evidence/Publication line: name the command, the result and a pointer (PR, run id, file), not the log.
  PR: actual owned PR number and URL; record before final CI, not a guessed future PR.
  Publication: pending until MERGED; the next ordinary task writes the delivery line (PR, reviewed head, merge commit, CI run id/conclusion).
```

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
delivery under ADR-0015 (2026-10-15 amendment). Code/contracts/local evidence
belong to exactly one owned draft-to-Ready PR. Before final CI, record its
actual PR in the ledger. Use `[v]` for the validated publication snapshot with
current facts and pending terminal delivery; never pre-record `[x]`, future CI,
merge or cleanup. No evidence release, tag or archive is created.

Completion requires exact-reviewed-head protected merge (MERGED, which on the
protected main implies the `quality-gate` passed on that head) and owned
cleanup. Missing GPU/UI/tool/CI evidence stays pending.

The next `/next` verifies the PR with `gh pr view <n> --json state,headRefOid,mergeCommit`,
`gh run list --commit <head> --event pull_request` and branch-absence checks,
then folds `[x]`, the one-line delivery record and rollup/checkpoint facts into
the next ordinary task's branch/PR. Do not create a receipt/closure/recovery
bookkeeping PR, commit directly to main or rerun prior implementation. Keep
historical Git archives and delivered records unchanged. Individual completion
never implies final feature convergence/DoD; those applicable duties must
already be satisfied and recorded. Keep evidence entries concise: command,
result, pointer, about 800 characters per line at most (since 2026-12-03:
older ledgers have lines of up to 11 KB that every `/next` pays for in
context). Put long observations in the PR description or a linked file under
the feature directory instead. Commit raw artifacts (screenshots, logs,
captures) only when they cannot be regenerated.

For amendments, record date, exact changed scope, approval where required,
and evidence; preserve historical provenance instead of rewriting it as
if the new contract had always existed.
