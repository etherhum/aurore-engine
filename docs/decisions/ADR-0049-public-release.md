# ADR-0049: Public release of the repository

Status: ACCEPTED (2026-12-21)

- **Approval evidence:** the human asked on 2026-12-21 to clean the project and then make it public
  (“j'aimerais le rendre public, mais avant ça faire un cleanup du projet”), and answered a decision form the same day:
  “Un commit par jalon”, “MIT”, “etherhum”, “Garder, mais ranger”.
- **Amends:** the constitution section 3 (source control) and the private-repository assumption of
  [ADR-0048](ADR-0048-host-aware-delivery.md).

## Context

The repository was private, with all rights reserved. GitHub-hosted runners are free for public repositories, which would
remove the need to keep a Windows PC on for CI. The commits carried personal email addresses, and GitHub keeps the commits
of every pull request reachable even after a branch is rewritten.

## Problem

How can Aurore become public without exposing personal data or the development machines?

## Options

- Option A: change the visibility of the existing repository. Simple, but it publishes every email address.
- Option B: rewrite the existing repository, then publish it. Its pull requests still expose the original commits.
- Option C: publish a new repository and keep the original as a private archive.

## Decision

Option C.

1. **History.** One commit per completed milestone, each with the source tree of the project at that point and its original
   date. The only edit to past trees replaces a personal Windows profile path. The full history stays in the private archive.
2. **License.** MIT for the code. Assets and dependencies keep their own licenses.
3. **Identity.** Commits and the copyright notice use `etherhum` and GitHub's no-reply address.
4. **Process documents.** Specifications, ledgers and agent protocols stay in the repository. The README presents the engine first.
5. **Old references.** Links to earlier pull requests, CI runs and releases point to `aurore-engine-archive`. Plain numbers and
   commit hashes recorded before publication also refer to that archive.
6. **Runners.** The self-hosted runners are never registered on the public repository, because a pull request from a fork
   could run code on them. CI moves to GitHub-hosted runners there, as a separate task.

## Consequences

- Public readers cannot open the evidence links of past tasks.
- Pull request numbers restart, so a number alone is ambiguous between the two repositories.
- Until CI runs on hosted runners, the public repository has no working merge gate and `/next` cannot deliver there.
- GPU checks and golden images still need the Windows PC.

## Rejected alternatives

Option A exposes personal data. Option B does not remove it. A single commit would hide how the engine evolved.

## Future reconsideration criteria

Revisit the runner rule if isolated, ephemeral GPU runners become available. Revisit the license before accepting
contributions that need different terms.
