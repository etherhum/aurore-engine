# ADR-0050: CI on GitHub-hosted runners

Status: ACCEPTED (2026-12-21)

- **Approval evidence:** the human approved the public release and its runner rule
  ([ADR-0049](ADR-0049-public-release.md) Decision 6), then asked for this migration on 2026-12-21 (“Migre la CI”).
- **Amends:** the runner parts of [ADR-0014](ADR-0014-ci-task-delivery.md), [ADR-0039](ADR-0039-workflow-v2.md) Decision 5
  and [ADR-0048](ADR-0048-host-aware-delivery.md).

## Context

The public repository cannot use the self-hosted Windows runners. Standard GitHub-hosted runners are free for public
repositories. The Windows image has Visual Studio 2026, CMake and Ninja, but no Vulkan SDK or sccache, and an older LLVM
than the one that formats and analyzes the project. The machines have four cores, no GPU, and are erased after each job.

## Problem

How can CI keep the same checks on disposable machines, without a slow install or a different toolchain?

## Options

- Option A: use the LLVM of the image and install only what is missing. Shorter, but formatting and warnings can differ
  from local results, and an image update can change them without a commit.
- Option B: install every pinned tool with a recorded hash, and cache dependencies and compiler output.
- Option C: build a container image with the toolchain. Windows images are large and need their own upkeep.

## Decision

Option B.

1. **Machines.** Build, analysis and formatting jobs run on `windows-2025-vs2026`. The scope, state and gate jobs run on
   `ubuntu-24.04`, because their scripts are portable. No job targets a self-hosted runner.
2. **Tools.** `.github/actions/setup-windows` installs LLVM, the Vulkan SDK, sccache and vcpkg at pinned versions, and
   checks the SHA-256 of each downloaded file. Visual Studio, CMake and Ninja come from the image.
3. **Caches.** `actions/cache` keeps the vcpkg packages, the sccache directory and the golden images. A pull request can
   read the caches of `main` but cannot write to them.
4. **Checks.** The rules, the presets, the daily full run and the required `quality-gate` do not change.
5. **Static analysis.** Four machines share the files. `verify_quality.ps1` records each unit that passes, under a hash of
   the clang-tidy version, its configuration, the compile command, the source and every header the unit read. A pull
   request skips a unit that already passed with the same hash. The daily and manual runs analyze every unit again.
6. **No GPU.** `verify_environment.ps1 -AllowNoVulkanDevice` accepts a machine without a Vulkan driver. It is for CI only.

## Consequences

- CI no longer needs the Windows PC to be on.
- A run takes longer than on the PC, mainly when the caches are empty or when a change rebuilds everything.
- GPU checks and golden comparisons still run locally (KI-0001).
- The image updates Visual Studio by itself, so a new compiler can break a build without a commit.
- The logon task and `scripts/dispatch_full_ci.ps1` are no longer necessary, because GitHub starts the daily run.
- The Mac checks of 0047 also use hosted machines, from T004a ([ADR-0048](ADR-0048-host-aware-delivery.md) amendment).

## Rejected alternatives

Fewer clang-tidy rules: in a local profile of four engine files, the slowest rule took about 10% of the time, so removing
some would lose coverage for a small gain. The `ctcache` tool: Ninja already records the headers of each unit, so a new
dependency is not necessary. Option A makes local and CI results differ. Option C adds an image to maintain for a small gain.

## Future reconsideration criteria

Revisit if runs become too slow for daily work, if the caches exceed the repository quota, or if isolated GPU runners
become available.

## Amendment (2026-12-22): the Mac job

0047:T004a applies this decision to macOS, as the approved [ADR-0048](ADR-0048-host-aware-delivery.md) amendment asks:
the `macos-debug` job runs on the standard `xcode-27` machine, `.github/actions/setup-macos` pins what the image lacks, and
the job has its own caches. Xcode comes from the image, like Visual Studio, but its build number is recorded: another
build stops the job instead of changing the compiler silently.

0047:T015a adds the other Mac checks: `macos-asan`, `macos-release` in the daily and manual runs, and `macos-quality`,
one machine for clang-format and clang-tidy with the result cache of point 5. Three Macs per pull request leave room for a second one. LLVM has one version on both hosts, which a fixture checks. The Mac analysis
restores the caches of `macos-debug` and saves none of its own, because the repository is near its cache quota. The
`test-inventory` job compares the test cases of both hosts at the same commit.

## Amendment (2026-12-23): the Mac analysis of a pull request

Approved by the human on 2026-12-23. When a pull request runs the jobs of both hosts, `macos-quality` runs clang-tidy only on
the units that the four Windows jobs do not cover: the files that only the Mac compiles, and the shared ones with a
preprocessor condition on the platform. A pull request that starts no Windows job keeps the whole selection of point 5.

In the full run of 2026-12-23, Windows had also analyzed 306 of the 325 Mac units, with the same clang-tidy. The job
took up to 33 minutes when the other jobs of a pull request took 9 to 17, because a changed `CMakeLists.txt` selects every unit.

The daily, manual and convergence runs still analyze every unit on both hosts. A finding that only the Mac headers cause
in a shared file is therefore reported within a day, not on its pull request. Revisit if that happens often.

## Amendment (2026-12-27): caches under the quota

Approved by the human on 2026-12-27. One pull request run writes about 3.4 GB of caches and a full run more, so GitHub
removed the caches of `main`: on 2026-12-26, the analysis cache written at 08:46 was gone at 10:11. The analysis jobs then compiled
everything, and took up to 24 minutes instead of 4 (runs 52085696225 and 52088767844, same branch).

- `scripts/deliver.ps1` deletes the caches of a pull request and of its branch after the merge. Before a new run, it
  keeps the newest cache of each job of the pull request. It never touches those of `main`.
- A build that started without a cache and failed is not saved: it hid the complete cache of `main` from the next run.
- The analysis jobs stop before the build when no changed file can select a unit.

The daily run remains the only one that refreshes `main`, so its caches age during the day. Measure that before adding a run after each merge.
