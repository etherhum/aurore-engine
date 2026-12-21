# Research: 0017 - CI scheduling and task publication

Status: APPROVED (2026-10-13 amendment) — original scheduling research retained as historical; new official-source review supports the explicitly selected same-repository durable evidence release and single-PR publication. Research is not executed runtime proof.

## Observed baseline (historical 2026-10-12)

`gh api repos/etherhum/aurore-engine/actions/runners` returns one online Windows x64 runner STATION (id22), version 2.337.0. It is a NETWORK SERVICE service at C:/actions-runner. The host has AMD Ryzen 9 7950X3D, 16 physical/32 logical cores and 33,460,961,280 bytes RAM. Current shell administrator check returns False.

Run 38241199538 at 239b24d spans 1,184 seconds from creation to final job completion, with 1,167 seconds of cumulative job execution: effectively serial. Individual build/test jobs take 122-128 seconds; clang-tidy takes 356 seconds. No two-runner speedup is inferred from those one-runner measurements.

Current CI triggers non-draft and draft PR pushes equally and push-to-main after merge; nine required contexts have strict freshness and Actions app15368, no bypass actors. Repository allow_auto_merge=false and delete_branch_on_merge=false. Existing deployment moved from hosted Windows because of billing limits, not because local runners are inherently serial.

## Original decisions and constraints (2026-10-12 snapshot)

The human explicitly selected Deux runners locaux and CI adaptée aux changements after these facts/tradeoffs were presented. Two runner services give two independent scheduling slots; isolated working directories prevent checkout/build/evidence collisions. Eight build workers per lane is a conservative initial cap on this host; actual overlap/time must be observed.

Use draft PRs for intermediate pushes and Ready for review for final CI, retaining synchronize events for corrections. Remove redundant main push validation while keeping strict pre-merge simulated integration validation. A generic workflow paths-ignore is unsafe with required statuses because skipped workflows may leave expected checks missing; use an applicable-check aggregate that actually executes and fails closed instead.

Keep existing evidence archives in Git. A small post-code-merge docs-only receipt PR avoids expensive revalidation just to add generated proof, without external evidence storage, fabricated green status, code-fingerprint cache or premature task completion. Both deliveries remain one selected task.

Native auto-merge/delete is configured on the repository and armed only for trusted approved/reviewed task heads. Workflow token permissions are not expanded to perform privileged merge actions on the runner. Merge commits preserve hashes already referenced by task evidence. Main protections are never bypassed. A real linked issue closes only via its actual closing reference; PR #63 has no linked closing issue.

## Primary sources

- [GitHub PR events](https://docs.github.com/en/actions/reference/workflows-and-actions/events-that-trigger-workflows#pull_request): opened/synchronize/reopened defaults; ready_for_review must be explicit; default checkout tests the PR merge result.
- [Self-hosted runners](https://docs.github.com/en/actions/concepts/runners/self-hosted-runners) and [adding runners](https://docs.github.com/en/actions/how-tos/manage-runners/self-hosted-runners/add-runners): persistent hosts/management responsibility, Windows service installation requires administrator privileges.
- [Runner security](https://docs.github.com/en/actions/security-for-github-actions/security-guides/security-hardening-for-github-actions#hardening-for-self-hosted-runners): trusted private solo-maintainer deployment is not an untrusted-code sandbox.
- [Required checks](https://docs.github.com/en/repositories/configuring-branches-and-merges-in-your-repository/managing-protected-branches/about-protected-branches#require-status-checks-before-merging): strict freshness, successful/skipped/neutral statuses and source binding.
- [Native auto-merge](https://docs.github.com/en/repositories/configuring-branches-and-merges-in-your-repository/configuring-pull-request-merges/managing-auto-merge-for-pull-requests-in-your-repository): allowed per repository, armed per PR, merge requirements still apply.
- [Automatic branch deletion](https://docs.github.com/en/repositories/configuring-branches-and-merges-in-your-repository/configuring-pull-request-merges/managing-the-automatic-deletion-of-branches): merged PR head cleanup subject to branch rules.
- [Observed baseline CI](https://github.com/etherhum/aurore-engine-archive/actions/runs/38241199538): actual one-runner job timings, not a two-runner benchmark.
- [vcpkg concurrency](https://learn.microsoft.com/en-us/vcpkg/users/config-environment#vcpkg_max_concurrency): VCPKG_MAX_CONCURRENCY limits underlying build-system concurrency; default is logical cores + 1. The recorded eight-worker package cap avoids two default 33-worker dependency builds on this host.
- [Official runner command settings](https://github.com/actions/runner/blob/v2.337.0/src/Runner.Listener/CommandSettings.cs), [argument constants](https://github.com/actions/runner/blob/v2.337.0/src/Runner.Common/Constants.cs) and [Windows service configuration](https://github.com/actions/runner/blob/v2.337.0/src/Runner.Listener/Configuration/WindowsServiceControlManager.cs): unattended service flags, masked in-memory token input and NETWORK SERVICE handling used by the reviewed installer.

## Single-PR evidence review (2026-10-13)

Observed clean main0c932ef; source#80, receipt#81 and closure#82 delivered
0015:T005 using three PRs. No open PR or existing GitHub release was returned
by native inventory. Current workflow listens to pull_request and manual
dispatch only, with contents:read; native release asset publication does not
change the tested PR head or match these existing workflow triggers.

- [GitHub CLI release creation](https://cli.github.com/manual/gh_release_create):
  explicit `--target` sets the exact merge tag target; draft, prerelease and
  latest=false support non-product evidence publication. Without an explicit
  target, automatic tag creation uses latest default branch and is unsuitable
  for an exact delivery receipt. Upload all assets before publishing.
- [Native asset upload](https://cli.github.com/manual/gh_release_upload) and
  [release-assets API](https://docs.github.com/en/rest/releases/assets): native
  same-repository upload/download and asset metadata/digest are available;
  preserve native bytes and verify archive SHA-256 after re-download.
- [Actions retention](https://docs.github.com/en/organizations/managing-organization-settings/configuring-the-retention-period-for-github-actions-artifacts-and-logs-in-your-organization):
  Actions evidence/checks are retained for bounded periods, not permanent
  storage. This repository explicitly sets artifact retention14days; links
  alone cannot preserve expired raw proof. Durable assets plus native run/
  gate/PR metadata avoid relying on expired Actions queries for old delivery.
- [Immutable releases](https://docs.github.com/en/code-security/concepts/supply-chain-security/immutable-releases):
  when enabled, published assets/tags lock and GitHub emits an attestation;
  only notes/title remain editable. This is a separate setting applying to
  future releases; no such change is approved or assumed by T006. Ordinary
  native evidence assets still require hash verification and disappearance
  blocks recovery. Do not advertise immutability without actual evidence.

The user selects **Durable GitHub evidence release**, not expiring Actions
only. Existing Git archives remain untouched. Native receipt supplements
only late delivery facts; Git keeps approved requirements and local evidence.
Current-head checks still execute for each final code/instruction head;
verified old receipt is historical task completion, never new-head CI reuse.
The source snapshot remains[v] until actual native release delivery, with
late[x]/rollup facts refreshed by the next ordinary task PR. No custom
orchestration/database/status cache or privileged runner write is needed.
