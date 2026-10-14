# Atomic task template

Use this record inside the owning feature's `tasks.md`; do not create a second task ledger. Copy only applicable fields. Replace example values before implementation.

Checklist states: `[ ]` pending, `[~]` in progress, `[!]` blocked,
`[v]` validated awaiting delivery, `[x]` complete. Preserve assigned IDs,
including suffixes. Cross-feature task references are fully qualified.

```markdown
- [ ] T003 — Observable bounded objective.
  Depends on: T002
  Requirements: spec.md R2; accepted ADR and approval reference if applicable.
  Scope: affected systems/files; inherited or task-specific non-goals.
  Read: spec.md; relevant plan heading; affected contract/source references.
  Acceptance: observable behavior/boundary; not merely fields copied or compilation.
  Validation: focused local command/preset/tests and actual changed-path smoke; risk-triggered extra checks with reason; full applicable final CI. State expected outcomes.
  Evidence: date, command/scenario, revision/environment, observed result and durable reference.
  PR: actual owned PR number and URL; declare before final CI, not a guessed future PR.
  Delivery evidence: https://github.com/<owner>/<repo>/releases/tag/evidence-<feature>-<task>
  Publication: pending; declared destination is not published acceptance.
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
delivery under ADR-0015. Code/contracts/local evidence belong to exactly one
owned draft-to-Ready PR. Before final CI, declare its actual PR and deterministic
same-private-repository evidence release (`evidence-0017-T006` for `0017:T006`).
Use `[v]` for the validated publication snapshot with current facts and pending
terminal delivery; never pre-record `[x]`, future CI, merge or cleanup.

The release's `evidence.zip` retains native final CI/raw artifacts/logs and real
merge/cleanup proof. Its separate schema-1 `delivery.json` names repository,
task/PR/branch, head/base/tested/merge/run, accepted gate/scope/checks, observed
cleanup and archive SHA-256. The receipt owns late terminal delivery facts only;
it cannot supply missing requirements, local acceptance or required approvals.
Completion requires exact-reviewed-head protected merge, owned cleanup and a
published prerelease/non-latest release targeting that exact merge, with native
re-downloaded assets and identities/hash/gate verified. Missing GPU/UI/tool/CI
or durable evidence stays pending; a declared link or draft is not completion.

The next `/next` verifies the linked receipt before successor readiness checks,
then folds only observed prior `[x]`/rollup/checkpoint facts into the next ordinary
task's branch/PR. Do not create a receipt/closure/recovery bookkeeping PR, commit
directly to main or rerun prior implementation. Keep historical Git archives and
delivered records unchanged. Individual completion never implies final feature
convergence/DoD; those applicable duties must already be satisfied and recorded.
See [toolchain evidence procedure](../../docs/setup/toolchain.md#one-pr-evidence-release-lifecycle)
for native publication and recovery commands.

For amendments, record date, exact changed scope, approval where required,
and evidence; preserve historical provenance instead of rewriting it as
if the new contract had always existed.
