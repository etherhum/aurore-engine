# ADR-0014: Task-final, applicable CI and clean publication

Status: ACCEPTED (2026-10-12)

Amended 2026-12-21 by [ADR-0050](ADR-0050-hosted-ci-runners.md): CI runs on GitHub-hosted runners.
Approval evidence: [0017 spec receipt](../../.specify/specs/0017-ci-task-delivery/spec.md) records the human request for concurrent jobs, task-final CI and automatic merge/cleanup, then explicit selections **Deux runners locaux** and **CI adaptée aux changements**.
Amends: [ADR-0012](ADR-0012-resumable-task-protocol.md)'s former prohibition of auto-merge, not one-task selection, human architecture/GPU gates, constitution DoD or private trusted-code ownership.
Clarification approval (2026-10-12): the human states "You can merge if everything is good" and requests explicit /next authority without end approval; recorded in [0015:T002](../../.specify/specs/0015-physics-foundation/tasks.md) and [0017:T005](../../.specify/specs/0017-ci-task-delivery/tasks.md). This clarifies existing trusted native delivery authority, not a new approval waiver.
Amended: 2026-10-13 — [ADR-0015](ADR-0015-single-pr-task-delivery.md) replaces only the separate receipt-PR/Git-only post-CI storage policy with human-approved one-PR delivery and same-repository durable evidence releases. Historical receipts remain evidence, not current procedure.
Amended: 2026-10-14 — human-approved [0017:T007](../../.specify/specs/0017-ci-task-delivery/tasks.md) removes routine local duplication of protected CI and repeated context/evidence audits only. Full protected CI, approval/live acceptance and ADR-0015 delivery stay unchanged; exact approval is in the owning spec.
Amended: 2026-10-15 — human-delegated simplification (see [ADR-0015](ADR-0015-single-pr-task-delivery.md)'s last section): decisions 6-7's evidence release/receipt is dropped; delivery is the MERGED PR plus a ledger line. Full protected CI, exact-head merge, cleanup and all approval/acceptance gates are unchanged.
Amended: 2026-12-03 — human-approved in a Claude Code session (selection **5 presets, retirer clang-debug**, plus approval of a compiler cache, see below): full scope runs **five** compiler/test presets (`msvc-debug`, `msvc-release`, `clang-release`, `clang-asan`, `clang-ubsan`). `clang-debug` leaves the CI matrix only; it stays a defined local preset and the base of the sanitizer presets. Rationale: `clang-asan`/`clang-ubsan` already build and test the same clang-cl Debug configuration with sanitizers, and `msvc-debug` covers the debug STL. The per-lane build-worker cap is 16 (two lanes = 32 logical cores) after measured runs 47101883327 (~32 min) and 47108554025 (~20 min); see `docs/setup/self-hosted-runner.md`. Tidy, Format, sanitizers, project-state, `quality-gate` and every approval/acceptance gate are unchanged.
Amended: 2026-12-03 (second) — human-approved ("clang-tidy seulement sur les fichiers modifiés en PR"): on pull requests the clang-tidy job analyzes only changed translation units plus every unit whose recorded Ninja dependencies include a changed header; a change to `.clang-tidy`, CMake, presets, vcpkg manifests/overlays, `scripts/verify_quality.ps1` or `.github/workflows/` still analyzes everything, as do manual `workflow_dispatch` runs and the local default. A scheduled full analysis is deferred until tagged releases exist (the host is not on overnight). The draft-open `opened` trigger is dropped (it only produced an empty run).
**Amended:** 2026-12-11 by [ADR-0039](ADR-0039-workflow-v2.md) (0040:T001): the exact-head merge authority is unchanged; its procedure runs through `scripts/deliver.ps1`.

## Context

The single persistent STATION Windows runner serializes the nine jobs; run 38241199538 takes 1,184 seconds, versus 1,167 cumulative job seconds. The workflow reruns on draft/intermediate PR pushes, on generated receipt commits, and on main after merge. Existing artifacts expire after 14 days and required raw reports are archived in Git. Main currently requires nine unconditional contexts with strict freshness and no bypass.

## Problem

Reduce needless CI queue/rebuild work while preserving actual applicable quality proof, durable receipts, safe local-host ownership and a clean end-to-end task delivery state.

## Options

- More local runner services with isolated workspaces: reuse the verified installed Windows/Vulkan toolchain without hosted billing; share CPU/RAM and persistent-host trust.
- Hosted machines: isolate job machines and increase capacity, but revalidate toolchain/ICD setup and accept quota/billing constraints that caused the existing local deployment.
- Always run all nine jobs at every push: simple but serially repeats engine checks for documentary edits.
- Draft work plus applicable final validation and a required aggregate: retain full checks for any code/build/dependency/workflow/script/instruction/unknown change; lightweight state/doc checks for an explicit non-executable allowlist.
- Put CI artifacts/late receipts onto the still-code-bearing PR: changes the tested head and repeats the complete code delta.
- Merge validated source then publish a docs-only receipt PR: the originally selected 2026-10-12 storage policy; superseded in this scope by ADR-0015 on 2026-10-13.

## Decision

1. Add exactly one independently installed local Windows runner beside STATION. Use separate services/workspaces and the same NETWORK SERVICE account; preserve STATION. Cap each project build at eight workers. Actual overlapping job evidence, not registration, proves concurrency.
2. Use draft PRs for intermediate work; no self-hosted draft jobs. Ready for review/non-draft changes run final applicable checks on the simulated merge result. Manual dispatch performs full validation. Remove redundant main push CI, retain strict main freshness.
3. Classify the entire PR delta conservatively. Only approved non-executable documentation/evidence paths are doc-only; unknown and code/build/config/dependency/CI/script/instruction or unsafe Git entries require full checks. Renames/deletes cannot hide a source path. Native Git failures/invalid refs fail closed.
4. Require one Actions-app-bound `quality-gate`, successful only when current scope/state and every applicable dependency succeed. Full scope still requires all existing six compiler/test presets, static analysis and formatting. Docs-only checks are explicit about tests not executed. Do not copy an earlier commit's checks or fabricate green statuses.
5. Enable native GitHub auto-merge and remote merged-head deletion. Arm merge only after task-local acceptance/review and actual human/GPU gates are met, against the exact reviewed head. Use merge commits to preserve referenced commit ancestry. Never bypass protections, automatically rebase, force-push or delete unrelated work. Observe actual merge, remote deletion and safe main/local branch cleanup. Linked issue closure requires a real closing reference.
6. As amended by ADR-0015, generated final evidence and actual merge/cleanup receipt use a dedicated same-repository evidence release linked from the single task PR. No receipt/closure PR or direct main mutation; verified late completion facts refresh in the next ordinary task PR. Keep historical Git archives and all actual approval/acceptance/CI gates.
7. After required acceptance, actual human/GPU approvals, review and current-head protected CI pass, the assistant performs exact-reviewed-head native merge and owned cleanup without requesting final human merge approval. Complete the same task's declared durable evidence release; missing prerequisites still block. ADR-0015 changes publication structure/storage only.
8. Routine source acceptance uses one relevant local Debug build, affected behavioral tests and actual changed-path smoke. Add local compiler/Release/sanitizer/analysis checks for affected risks and record why; full applicable protected CI remains mandatory once at finalization. Required task-specific/live/performance acceptance and constitutional DoD are not waived. Read current required context and verify the selected predecessor once per invocation until relevant inputs change; restart recovery still verifies proof. Keep coherent code/callers/tests/docs together rather than splitting by file count; no new automation framework or status cache.

## Consequences

- Main protection changes from nine unconditional names to the fail-closed aggregate only after the actual new full gate is observed green. Strict freshness, Actions identity, conversation resolution, no bypass/no force/no main deletion remain.
- Task delivery uses one PR under ADR-0015. Source/contracts/local acceptance are committed before final CI; generated CI and actual delivery facts are native evidence-release assets, not a second PR or copied-status shortcut.
- Two scheduling slots do not guarantee twice the speed; shared memory/CPU can contend. Eight-worker cap and actual run timings are recorded; reconsider from observed performance, not installed-tool claims.
- Workflow GITHUB_TOKEN remains contents:read. Existing maintainer publication credentials arm native merge outside checked-out runner jobs; no privileged merge workflow executes repository code.
- Installing a Windows runner service needs actual administrator privileges. The current assistant shell is not elevated; unavailable elevation keeps required deployment/proof pending, not a privileged-user fallback.
- Code CI, manual GPU validation and architecture approval remain different evidence. Auto-merge cannot waive an unfinished task acceptance or approval.
- The 2026-10-14 amendment removes duplicate local matrix work, not coverage: CI still supplies all six presets (five since the 2026-12-03 amendment), sanitizers, Tidy and Format. Local smoke/GPU/UI acceptance cannot be deferred to CI. Compiler/configuration/memory/performance risks may justify additional focused local checks; no timing improvement is claimed without measurement.

## Rejected alternatives

Hosted runner billing/toolchain migration was not selected. Nine-way local worker pools are not adopted without resource evidence. Global paths-ignore, copied status checks, test suppression, administrator bypass and custom proof caches remain excluded. The original rejection of native evidence outside the Git tree is amended only for same-private-repository evidence releases by ADR-0015; no new external service or expiring-only waiver. Squash/rebase is not the default because ledgers reference original commits. A green PR with missing required durable delivery evidence is not completion.

## Future reconsideration criteria

Revisit runner count/build worker cap only from measured memory/CPU/job overlap and wall time. Revisit hosted/ephemeral isolation before accepting untrusted contributors or making the repository public. Any newly executable document/input must leave the doc-only allowlist. Revisit receipt storage only through an approved durable-provenance decision. Applicable-check policy/publication security changes require explicit human disposition.
