# ADR-0048: Host-aware execution and protected delivery

Status: ACCEPTED (2026-12-21)

Amended 2026-12-21 by [ADR-0049](ADR-0049-public-release.md): the repository becomes public, and self-hosted runners stay with the private archive.
Amended 2026-12-21 by [ADR-0050](ADR-0050-hosted-ci-runners.md): CI runs on GitHub-hosted runners.

Human decision (2026-12-21, verbatim) “ok je valide”. Option A throughout [0047](../../.specify/specs/0047-cross-platform/spec.md#decisions).
Scope in [0047](../../.specify/specs/0047-cross-platform/spec.md#objective-and-decision-batch), D5–D7.
[Research, pricing and trust](../../.specify/specs/0047-cross-platform/research.md#ci-cost-and-trust-proc-9).

## Context

[ADR-0039](ADR-0039-workflow-v2.md) Decision 10 requires delivery from the Mac with the
Windows PC off. All six current CI job definitions require Windows, even for docs.
The ledger rejects earlier incomplete tasks. The current [runner policy](../setup/self-hosted-runner.md)
assumes a private repository and one trusted maintainer.

## Problem

How can an available host run eligible work without letting host selection, path changes
or an offline runner bypass a task dependency or protected check?

## Options

- D5. Add a self-hosted M2 Pro runner under a separate account, or use GitHub-hosted arm64
  and lightweight hosted coordination. The first avoids hosted compute charges but executes
  trusted changes locally. The second isolates machines but has smaller capacity, setup
  cost and metered usage. A hybrid can reserve the M2 Pro for interactive checks.
- D6. Require both hosts on shared PRs and allow a narrow native-only path, or also
  provision a hosted Windows lane for shared work when the PC is off. The second expands
  autonomy at a cost and needs a matching Windows toolchain and storage proof.
- D7. Select the first eligible independent task on each host or keep strict order
  and ask for a host switch at every mismatch. Strict order is simpler but would
  change Decision 10's requested skip behavior.

## Decision

Adopt the first option in each group. This amends ADR-0039 Decisions 5, 7 and 10
for explicitly host-aware work. Keep exact-head merge and the required check name.
Activation follows a tested transition, with the old gate in force until cutover.

### Runner and trust

Keep the Windows runners. Add one repository-scoped arm64 runner on the M2 Pro
in an isolated, unprivileged user account, available on demand. No personal secrets,
automatic login or permanent service. Pin actions, disable persisted checkout credentials,
keep read-only workflow permissions and separate caches by host, architecture and toolchain.
Both machines accept only trusted private work. Stop before untrusted contributions,
a visibility change or a new trust boundary. Keep enrollment credentials out of Git and logs.
Registration and billing changes require the owner's access. Default hosted budget is zero.

### Applicability and delivery

- Run classification, state and the final gate on either available trusted host.
  Use the entire base-to-tested-merge delta, including both sides of renames, modes
  and deletions. An explicit allowlist identifies regular docs and platform-private
  implementation paths. Ordinary ledger evidence and generated status may accompany
  a platform-only change. Shared headers, build rules, manifests, tests of shared
  contracts, CI, policy, executable scripts and unknown paths require both lanes.
  A malformed diff or failed classifier fails the gate. The host tag never determines CI scope.
- Docs require scope, state and the gate. Windows code requires today's MSVC Debug,
  clang-asan, formatting and changed-file clang-tidy. Mac code requires arm64 Debug,
  ASan, formatting and changed-file analysis with verified native tooling. Mixed or
  shared code requires both sets. Preserve Windows GPU acceptance locally and Mac
  UI acceptance on real hardware. A Mac-only change must be demonstrably deliverable
  without scheduling any Windows job.
- Keep the five Windows configurations and full analysis on daily, dispatch and
  convergence runs. Add Mac Debug, Release, ASan and full analysis at cutover.
  Require the complete matrix on the exact convergence head. A required unavailable
  host leaves the run pending until it returns or the CI queue expires. Document
  availability and rerun recovery for both machines, including a Mac asleep overnight.
  A failed daily run still blocks new work. Report queued
  work separately from failure and never claim skipped checks passed.
- Use one fail-closed quality-gate that verifies the expected job set and every
  required result. Preserve private-repository protections, PR recovery, same-PR
  evidence and exact-head matching. Prove an independent Mac PR with the Windows
  runners unavailable. Do not disable runners belonging to others for a test.

### Task selection

Windows remains the primary development environment. Mark portable work that can
start on either machine as `Host: any` so it stays available on Windows. Reserve
specific tags for work requiring a particular OS. Show the required
host in the checkpoint and /next output. This field never selects CI checks.

The human asked “pourquoi pas juste mettre any, windows et mac?” (2026-12-21).
Use only `Host: any`, `Host: windows` or `Host: mac` for new records. Keep GPU and UI
requirements in validation. Live acceptance always needs the corresponding device
and interactive session. Retain strict order for existing untagged ledgers. Recover
the owned open PR first, except while its delivery waits for CI (ADR-0039 amendment of 2026-12-23). A blocked or approval task remains a barrier.
Only pass a host-incompatible pending row when the candidate's full dependency
chain is complete and no barrier is crossed. Never pass an earlier compatible
task, split an open batch or infer acceptance from the current host.
Use one pure resolver for selection, state generation and verification. Record the
selected host explicitly so an independent CI machine can reproduce the choice.
Reject missing, cyclic or unknown dependencies, invalid tags and unexplained skips.
If no work is eligible, report the required host. Keep convergence last.

## Amendment (2026-12-22): hosted Mac machines

The human approved this change after the public release: offered a GitHub-hosted Mac, free for a public repository and added
as soon as 0047:T004 builds the core, they answered “Mets à jour le plan”.

- It replaces *Runner and trust*: no self-hosted runner is installed on the Mac or kept for the public repository
  ([ADR-0049](ADR-0049-public-release.md), [ADR-0050](ADR-0050-hosted-ci-runners.md)). CI uses standard hosted machines only.
  Pinned actions, read-only permissions and caches separated by platform and toolchain stay required.
- In *Applicability and delivery*, the rules for waiting on an offline machine no longer apply. The path rules, the required
  jobs and the fail-closed gate stay.
- From T004a to T016, every code pull request runs the Windows and the Mac checks. T016 then allows a platform-private
  change to skip the other platform.
- Since 0047:T016 (2026-12-23) this rule is active. `scripts/ci_change_scope.ps1` holds the list of platform-private files,
  `ci.yml` starts the jobs of the platforms that it names, and `scripts/ci_quality_gate.ps1` requires exactly those jobs.
  The comparison of the test cases needs both hosts, so after a change of one platform the daily full run does it.
- Real windows, input, GPU work and memory measurements stay on the real machines.

## Consequences

The default saves paid compute but requires both machines for shared work and full runs.
The Mac must be available to execute its checks. Hosted failover is outside this approval.
Keep the existing protocol until fixtures, Mac prerequisites and protected CI agree.
Do not rewrite historical evidence or weaken the sanitizer and GPU gates.

## Rejected alternatives

Trusting a contributor's label or using the PR author's OS to omit checks would let
shared regressions through. An always-successful fallback when a machine is offline
would break branch protection.

## Future reconsideration criteria

Review runner cost and queue latency after real warm and cold builds. Revisit hosting
when simultaneous availability delays shared work, new contributors need isolation,
or a host cannot run required tools within its memory or storage limits.
