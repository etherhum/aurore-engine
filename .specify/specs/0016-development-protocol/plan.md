# Plan: 0016 - Development Protocol Maintenance

Status: APPROVED (2026-10-06, renewed2026-10-09); COMPLETE maintenance delivery/enforcement per tasks.md and PR #62. Subsequent explicitly approved M5-only waiver is recorded in 0005:T012b; no inferred engine waiver or automatic merge.

## Design

Keep the existing source-of-truth layers. `MILESTONES.md` gets a small execution index; `PROJECT_STATUS.md` records only the selected qualified task and execution checkpoint. Feature task ledgers remain authoritative for task state. Historical narrative belongs in existing milestone/spec records, not the active dashboard.

The index includes `MAINT-0016` so maintenance is not an engine milestone. The 2026-10-09 review found M5's missing capture acceptance; the human initially retained it, then explicitly waived only that historical comparison in a subsequent continuation. 0005:T012b owns the amendment; at that receipt T017 convergence, M14 live round-trip/cache acceptance and M15 approval remained separate next tasks. Do not replay delivered successor implementation or report an unperformed capture as passed.

The 2026-10-12 human continuation accepts manually checked pre-M15 milestones
and missing historical captures; M8/M9 own the capture-waiver amendments,
0014:T011 owns the explicit full-workflow human attestation, and T017/T012
own convergence/delivery. Preserve previous audit receipts and future gates;
do not infer a capture, new agent run, physics approval or automatic merge.

A native `.omp/commands/next.md` prompt implements the operational protocol without pretending to enforce tool permissions. Existing OpenCode wiring stays in place. Do not mirror instruction files or depend on OpenCode agent discovery in OMP.

`scripts/verify_project_state.ps1` parses the explicit Markdown index, compact status fields, and task checklist records. It checks identities, references, completion/dependency consistency and reports readiness separately from consistency. It does not infer architecture from prose. `-CheckTracked` ensures required feature documents are versioned; `-RequireReady` rejects a consistent but blocked checkpoint.

## Ownership

- Specification reconciliation: feature bundles 0001-0015 only.
- Architecture reconciliation: ADRs, current architecture navigation, limitation/debt registries, asset sidecar guidance and historical brief label.
- Quality tooling: CMake/presets, CI, environment/quality scripts, setup documentation and OpenCode adapters.
- Integration owner: global rules/state/index/catalog, OMP command, state checker, maintenance feature and publication.

Independent implementation slices may run concurrently for this explicit human batch request. `/next` invocations remain one-task-only. Shared files have one integration owner.

2026-10-09 continuation keeps ownership of the inventoried, unpublished
maintenance changes (73 modified paths and 12 untracked groups at base
260de38). No staged or unrelated changes were present. Deliver existing
feature reconciliation, architecture records, and protocol/quality tooling
as separate logical commits, not one repository-wide commit. The resumed
delta is bounded by each task's Scope/Read set below.

Slices may reach `[v]` while shared integration/publication is outstanding;
they are not `[x]` until their required delivery is observed. Keep the
dashboard pinned to the earliest unfinished selected slice while this
explicit batch gathers integration evidence and publishes its shared PR.
This batch rule does not permit a normal `/next` invocation to run multiple
tasks or skip an approval. Restore the engine checkpoint only after the
publication and GitHub-enforcement tasks complete.

2026-10-09 quality disposition: the human selected “Séparer bloquant et
conseil” after the actual full clang-tidy run emitted 3,815 diagnostics.
Keep every configured family enabled and retain its report; `.clang-tidy`
explicitly classifies blocking compiler/analyzer/correctness/local-copy
checks versus advisory API/layout/style checks. No blanket autofix, enum
ABI change, `.at()` conversion, or new public API follows from a generic
recommendation. Revisit the classification when tool versions or concrete
failures change; tests/sanitizers/format remain blocking.

Sanitizer-only compatibility choice: retain Debug/no-NDEBUG/Od with `/MD`,
Release-compatible imported C++ libraries and matching DLL PATH. LLVM ASan
rejects `/MDd`; installed UBSan C++ vptr runtime is static-CRT incompatible.
Configured `undefined` excludes vptr and uses its standalone runtime without
that unused archive; no undefined check is disabled. Instrument fetched
Catch2 under ASan to preserve STL annotations instead of suppressing ABI
checks. Ordinary compiler Debug jobs retain Debug CRT/iterator coverage.

Windows UBSan embeds both runtime default libraries for any C++ input,
independently of the ordinary C++ runtime-link flag. Use the documented
`/clang:-fno-rtlib-defaultlib` and explicitly link the required standalone
archive. Native object directives and a signed-overflow consumer establish
the selection/detection; no undefined instrumentation is removed.

Native WinDbg isolated ASan's malformed-JSON failure to temporary-string
cleanup in an exception translation funclet. A private, fully instrumented
ordinary error-formatting frame preserves the public exception contract and
restores the original full suite; no test/input/annotation change is used.
TD-0005 records the scoped Windows-Clang-ASan non-inlining guard, owner and
revisit condition. The unsuccessful outlined-check comparison was reverted.

## Validation

Run the read-only state checker on the repository and on isolated temporary mutation fixtures. Exercise the formatter failure path and fixed propagation. Use the documented developer environment for actual CMake builds/CTest and supported quality configurations. Record unsupported platform capabilities and engine acceptance blockers without claiming success.

Review all changes against the audit findings and spec. Preserve existing dirty M15 inputs; stage explicit owned paths only. Commit logical slices separately, push the task branch, open/update a PR, observe its required CI, and stop without merging.

GitHub main enforcement follows publication: require the observed state,
format, analysis, compiler and sanitizer checks and PRs; block force push
and deletion with no routine administrator bypass. Keep human merge control.
For the solo private repository, record agent review and human merge review
without requiring an unavailable second human approver. Account entitlement
or API enforcement failures remain explicit blockers. Do not weaken gates.

## Recovery

The dashboard pins the current selected task and phase until its delivery is complete. Failure records include observed output, attempted fixes and the exact unblock condition. Do not retry identical failures indefinitely or automatically start engine implementation after maintenance.
