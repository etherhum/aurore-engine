# Self-hosted GitHub Actions runner (Windows dev machine)

Status: historical `STATION` setup APPLIED (2026-08-27), with five
build/format checks verified on PR #22. The 2026-10-06 quality amendment
added state, analysis and sanitizer gates; historical green results do not
establish new passes. Approved 0017 maintenance (2026-10-12) is deployed:
the checksum-verified elevated STATION-2 installation, online service/API
inventory, actual eight-worker build overlap, full/documentary CI and
protected source/evidence-receipt merge/cleanup were observed. Durable
raw evidence belongs to the [0017 task ledger](../../.specify/specs/0017-ci-task-delivery/tasks.md).
In the archive, all jobs use `[self-hosted, Windows, X64]`. The public repository uses
GitHub-hosted runners ([ADR-0050](../decisions/ADR-0050-hosted-ci-runners.md)).

## Why

The 2026-08-27 move from GitHub-hosted `windows-latest` was motivated by
account billing limits. The current workflow uses this self-hosted Windows
x64 machine and its installed Visual Studio, LLVM, Vulkan SDK, Ninja and
PowerShell baseline (see [toolchain.md](toolchain.md)); it does not install
the SDK. Its AMD RX 7900 XTX makes interactive GPU verification possible,
but neither the runner label nor GPU inventory provides CI rendering
coverage. CPU tests/analysis/sanitizers and local rendering evidence are
distinct; see `docs/known-issues.md` KI-0001. Running a Windows service is
not an interactive desktop session, and no GPU/golden-image gate is
registered by this setup.

## Security note (read first)

This guide applies only to the private archive. Never register these runners on the
public repository ([ADR-0049](../decisions/ADR-0049-public-release.md)).

Self-hosted runners execute arbitrary checked-out workflow, CMake and source
code on **this physical machine** with the runner account's permissions.
The recorded deployment assumption is a private, solo-maintainer repository:
only the maintainer's trusted changes may reach these runner jobs. This is
an explicit accepted trust boundary, **not** a claim that private repositories
or same-repository PRs are safe to sandbox. A compromised maintainer account
or malicious same-repository branch can compromise the host too.

The workflow limits `GITHUB_TOKEN` to `contents: read`, disables checkout
credential persistence, and pins actions to verified repository-tag SHAs.
These reduce credential exposure/supply-chain mutability; they do not isolate
host execution or prevent access to other host secrets/persistent files.

Before adding contributors, enabling untrusted PR execution, or making the
repository public, stop this development-machine runner and adopt isolated,
ephemeral runners or an enforced trusted-change approval boundary. Approval
must cover same-repository changes as well as forks; fork-only filtering is
insufficient. Do not execute unknown contributor code here, or rely on token
permissions/cache clearing to contain it. See
[GitHub's self-hosted runner security guidance](https://docs.github.com/en/actions/security-for-github-actions/security-guides/security-hardening-for-github-actions#hardening-for-self-hosted-runners).

## Step 1 — Review and install only the second runner

The existing `STATION` service at `C:\actions-runner` is preserved. The new
service is `actions.runner.etherhum-aurore-engine.STATION-2`, installed at
`C:\actions-runner-2`, with its own `C:\actions-runner-2\_work`. Both use
`NT AUTHORITY\NETWORK SERVICE`; neither runs as the administrator who installs
it. There is no shared checkout/build/work directory and no interactive,
privileged `run.cmd` fallback. The two services share one physical host and
one account, **not** a security isolation boundary.

Review `scripts/setup_ci_runner.ps1` before deployment. Open **PowerShell 7
(x64), Run as administrator**, under the existing maintainer account; a
non-elevated invocation refuses before API access or mutation. Verify that
the elevated account has its existing GitHub CLI credentials:

```powershell
gh auth status --hostname github.com
if ($LASTEXITCODE -ne 0) { throw 'Maintainer authentication is required.' }
# Only if this elevated account is not already authenticated:
# gh auth login --hostname github.com
```

The account must administer the private `etherhum/aurore-engine` repository.
Never authenticate the NETWORK SERVICE account with maintainer credentials.
Do not start a transcript, enable PowerShell tracing, or paste tokens into
commands. From this reviewed repository checkout, the exact install command is:

```powershell
pwsh -NoLogo -NoProfile -File .\scripts\setup_ci_runner.ps1
if ($LASTEXITCODE -ne 0) { throw 'Second runner installation failed; inspect the reported stage before recovery.' }
```

The installer intentionally has no configurable repository/name/path/account
inputs. It rejects any preexisting `ACTIONS_RUNNER_INPUT_*` override, existing
destination (even empty/unowned), duplicate registration (including offline),
or service occupying the second name/path. It requires the original STATION
registration and NETWORK SERVICE service before proceeding. Do not run two
installations concurrently or create/register the second service during setup.

Using the authenticated `gh api --hostname github.com`, it obtains official
Windows x64 metadata from `GET /repos/etherhum/aurore-engine/actions/runners/downloads`,
requires an `https://github.com/actions/runner/releases/download/...` package
URL, and compares the downloaded ZIP's SHA256 with `sha256_checksum` **before
extraction or configuration**. Immediately before registration it obtains a
fresh one-hour token using `POST /repos/etherhum/aurore-engine/actions/runners/registration-token`.
The token stays in memory and is passed through the official
`ACTIONS_RUNNER_INPUT_TOKEN` environment input, never the command line. The
installer clears that input after configuration and does not print API
bodies/configuration output or write its own token-bearing transcript.

The official unattended Windows interface invoked inside the second directory is:

```powershell
# ACTIONS_RUNNER_INPUT_TOKEN is set only in memory by the installer.
.\config.cmd --unattended --url https://github.com/etherhum/aurore-engine --name STATION-2 --work _work --runasservice --windowslogonaccount 'NT AUTHORITY\NETWORK SERVICE'
```

No `--replace`, service-account elevation, SDK installation or machine PATH
change is performed. The official runner installs/starts the automatic
Windows service and grants the account access to its own runner/work folders.
Native CLI exit statuses, checksum and final service/configuration inventory
are checked. Any partial failure is reported with its stage and retained at
`C:\actions-runner-2`; setup does **not** reset/retry over it or remove any
local service/remote registration. A human must inspect only STATION-2's
registration, service and official masked `_diag` logs, then explicitly
approve recovery. Never remove/reconfigure STATION to repair the new lane.

## Step 2 — Verify services and online inventory

Run this inventory command in PowerShell after installation:

```powershell
$names = @('actions.runner.etherhum-aurore-engine.STATION', 'actions.runner.etherhum-aurore-engine.STATION-2')
Get-CimInstance Win32_Service | Where-Object { $_.Name -in $names } |
    Select-Object Name, State, StartMode, StartName, PathName
Get-Content -LiteralPath C:\actions-runner\.runner, C:\actions-runner-2\.runner
gh api --hostname github.com repos/etherhum/aurore-engine/actions/runners --paginate --jq '.runners[] | {id,name,os,status,busy,labels}'
if ($LASTEXITCODE -ne 0) { throw 'Runner API inventory failed.' }
```

Require two distinct runner IDs/names, both `online`, and both services
`Running`/`Auto` under NETWORK SERVICE, with executable paths in their
respective directories. The non-secret `.runner` settings must show distinct
agent names and `_work` relative to each root. The Settings → Actions →
Runners page should show both runners Idle when no jobs are active. Online
may follow service startup asynchronously: the installer reports the observed
API status rather than inventing a successful online/overlap check.

## Step 3 — Toolchain and two-lane resource contract

Both services use the already installed machine-wide toolchain in
[toolchain.md](toolchain.md). Interactive-user installations/PATH do not
provide the service baseline. No arbitrary SDK/tool upgrades are part of
second-runner setup. Keep compiler/SDK installations read-only prerequisites;
restart a service only after an independently approved environment change.

The host has 16 physical/32 logical CPU cores and about 31 GiB RAM. CI sets
`CMAKE_BUILD_PARALLEL_LEVEL=16` **per lane** for project builds and
`VCPKG_MAX_CONCURRENCY=16` for underlying dependency build systems; test
presets run CTest with 16 jobs. These limit build/test parallelism, not all
host processes or memory. Two lanes can thus use up to 32 workers (the logical
core count) while other work competes for CPU and RAM, disk and installed
tools. Raised from 8 on 2026-12-03 after run 47108554025 showed each build
job compiling and testing serially-bounded on an otherwise idle host.
Do not share `_work`, build trees or mutable vcpkg checkouts between lanes.
vcpkg binary packages are cached per lane in
`%RUNNER_TOOL_CACHE%\aurore-vcpkg-binary` (`files` provider, keyed by vcpkg
ABI hashes; run-vcpkg's default `x-gha` provider was removed upstream and
cached nothing). The vcpkg tool itself is a persistent per-lane checkout of
the official repository at the commit pinned in `ci.yml`
(`%RUNNER_TOOL_CACHE%\aurore-vcpkg`, bootstrapped once per commit) instead of
a fresh clone and tool download in every job. Delete that directory to force a dependency rebuild. The
cache is not a shared compilation workspace or verification evidence.
sccache (machine-wide install, see toolchain.md) caches compiler outputs per
lane: `%RUNNER_TOOL_CACHE%\aurore-sccache`, 20 GB, its own server port
(4226 + the runner name's numeric suffix). Build logs print `sccache
--show-stats`; delete the directory to force full compilation. Each build restarts its
lane's server: one that outlived its job without its console made every later
compile fail with `Compiler not supported: ""` (run 50639381807). Defender
real-time scanning locked freshly linked executables (run 47117192897
attempt 2, `clang-release`); the human reported adding Defender exclusions for both
runners' `_work` directories and the local `build/` on 2026-12-03.

## Step 4 — Point `ci.yml` at the self-hosted runner (already applied)

Every project-state, build, analysis and formatting job in `.github/workflows/ci.yml` uses:

```yaml
runs-on: [self-hosted, Windows, X64]
```

**Important — requested labels must be a subset of the runner's labels**:
GitHub's `runs-on: [...]` requires every listed label to be present on
a runner, or the job queues forever with no error (this happened once
during setup: `ci.yml` initially asked for a fourth custom label,
`aurore-dev`, that the runner was never actually configured with).
Check the runner's real labels anytime via:
`gh api repos/etherhum/aurore-engine/actions/runners` (or the Settings
→ Actions → Runners page) and make sure `runs-on:` lists a subset of
what's shown there.

The SDK and Ninja are installed prerequisites, not workflow installation
steps. Install the required Vulkan SDK with Slang and validation layers,
full LLVM sanitizer runtimes, x64 MSVC workload, Ninja and PowerShell 7 for
the service account. Ensure clang-cl, clang-format and clang-tidy resolve to
identical versions in the same LLVM bin directory after VS shell initialization.
Configure/build/analysis commands initialize `vcvarsall.bat x64` and run
`scripts/verify_environment.ps1`; missing tools, mixed LLVM installs, old
versions and native command failures fail CI. The SDK's `vulkaninfo(SDK)
--summary` must enumerate loader/devices successfully; this does not validate
GPU rendering or the editor. All validation presets force tests/samples/
benchmarks/editor ON, and no discovered tests is an error.

The lightweight project-state job checks tracked feature documents and runs
the checker rejection fixtures. It intentionally omits `-RequireReady` so
consistent blocked/approval checkpoints remain valid. It does not authorize
starting a blocked task. Every checkout disables credential persistence and
every action is pinned; the token remains `contents: read`.

Draft PRs execute no self-hosted jobs. Ready/open non-draft PRs validate the
final commit, and later changes trigger fresh validation; manual dispatch runs
the full suite. PR/ref concurrency cancels superseded PR runs. Timeouts are
10 minutes for state, 15 for formatting, and 90 for build/analysis jobs. These
controls do not isolate the persistent host or change the trusted-code boundary.
For ASan, configure records the actual compiler's runtime directory in
`GITHUB_PATH` before the build step: Catch2 post-build discovery needs the DLL
before CTest is reached.

The host is persistent; workflow checkout/cache behavior does not guarantee
removal of effects outside the workspace. vcpkg has its configured caching,
but cache contents/lifetime are not approval or retained verification evidence.

## Step 5 — Prove real overlapping final-task CI

Use a reviewed trusted full-change PR and Ready for review, or manual full
dispatch, after integration. `gh pr checks --watch` watches checks but does
not start them. Confirm all four compiler configurations, `clang-asan`,
`clang-ubsan`, `clang-tidy`, `clang-format`, project-state and the required
aggregate actually pass. Documentation-only final PRs run mandatory state/
classifier checks and the aggregate; engine checks are explicitly not
applicable, not newly passed. Do not force engine jobs just to add receipts.
Before Ready after any draft push, observe `gh pr view <number> --json
headRefOid,isDraft` matching the reviewed local HEAD while draft. A push/
Ready race can admit a later draft synchronize event and cancel an older
Ready run; preserve the failure, settle the head, then draft/Ready again.
Retain raw `gh run view <run-id> --log` as well as downloaded artifacts:
PowerShell transcripts can omit child-process fixture stdout.

Inspect actual jobs for the selected run (replace the placeholder with its
real numeric run ID):

```powershell
$runId = <ACTUAL_RUN_ID>
gh api --hostname github.com "repos/etherhum/aurore-engine/actions/runs/$runId/jobs?per_page=100" --paginate --jq '.jobs[] | {id,name,runner_id,runner_name,started_at,completed_at,conclusion,html_url}'
if ($LASTEXITCODE -ne 0) { throw 'CI job evidence query failed.' }
```

Retain at least two executed jobs with distinct STATION/STATION-2 runner IDs
and overlapping `[started_at, completed_at]` intervals: the later start must
precede the earlier completion. Inspect native job logs for actual commands,
results and `CMAKE_BUILD_PARALLEL_LEVEL=8`. Installed services, two online
registrations, queued jobs or labels alone do **not** prove overlap. Retain
full run/job timing and host/environment evidence before claiming improvement.

Review uploaded `evidence-*` artifacts (14-day retention). Before expiry,
archive required reports in Git and record the CI run/job URL, artifact name,
exact command, revision/environment and observed result in the owning task.
Post-code-CI receipts use a separate docs-only PR for the same task; they do
not reuse/copy check statuses onto a different head. A run link or local
download alone does not preserve an expired artifact.


### Troubleshooting hit during initial setup (2026-08-27)

Two more gotchas beyond the label mismatch above, both because the
runner service runs as `NT AUTHORITY\NETWORK SERVICE`, which only sees
the **machine-wide** PATH/env vars — not anything set per-user (e.g.
via winget's default per-user install, or App Execution Aliases under
`WindowsApps`):

1. **`pwsh: command not found`** — `ci.yml`'s steps use `shell: pwsh`
   (PowerShell 7/Core), but this machine only had Windows PowerShell
   5.1 (`powershell.exe`) machine-wide. Fixed by installing PowerShell
   7 **machine-wide** (not the default per-user winget install, which
   NETWORK SERVICE can't see): download
   `PowerShell-<version>-win-x64.msi` from
   `https://github.com/PowerShell/PowerShell/releases/latest` and run
   `msiexec /i <path-to-msi> /quiet /norestart` from an **elevated**
   PowerShell, then restart the runner service (`Restart-Service -Name
   "actions.runner.<owner>-<repo>.<runner-name>" -Force`) so it picks
   up the new machine PATH entry.
2. **`clang-format`/other tools "not recognized"** — even after fixing
   `pwsh`, tools installed only to the *current user's* PATH (e.g.
   `C:\Program Files\LLVM\bin` had been added to the User PATH, not
   Machine PATH, by that tool's installer) are invisible to the
   runner. Fixed by explicitly appending such directories to the
   **Machine**-scope PATH (`[System.Environment]::SetEnvironmentVariable
   ("PATH", $currentMachinePath + ";C:\Program Files\LLVM\bin", "Machine")`,
   run elevated), then restarting the runner service again. General
   rule: any tool the workflow invokes by bare name (not a full path)
   must be on the **Machine** PATH, not just the interactive user's.

## Deliberate runner removal (not task cleanup)

Task cleanup removes only owned merged Git branches, never runner services.
Do not remove/reconfigure STATION to repair the second lane. For a separately
human-approved runner uninstall, open an elevated PowerShell in that exact
runner directory (`C:\actions-runner` or `C:\actions-runner-2`) and run
`.\config.cmd remove`. Obtain a fresh removal token from GitHub's runner
settings and supply it through the interactive masked token prompt, not a
command-line argument or transcript. Removal tokens differ from registration
tokens; deleting a folder alone does not unregister the runner/service.

## Official interface references

- [Repository runner APIs](https://docs.github.com/en/rest/actions/self-hosted-runners#list-runner-applications-for-a-repository): download metadata (including `sha256_checksum`), runner inventory and fresh registration tokens; repository administrator permissions are required.
- [Adding self-hosted runners](https://docs.github.com/en/actions/how-tos/manage-runners/self-hosted-runners/add-runners) and [Windows service configuration](https://docs.github.com/en/actions/how-tos/manage-runners/self-hosted-runners/configure-the-application): Windows service setup requires an elevated shell.
- [Official v2.337.0 CommandSettings](https://github.com/actions/runner/blob/v2.337.0/src/Runner.Listener/CommandSettings.cs) and [argument constants](https://github.com/actions/runner/blob/v2.337.0/src/Runner.Common/Constants.cs): supported unattended/service/name/work/Windows-account flags and masked `ACTIONS_RUNNER_INPUT_TOKEN` handling.
- [Official WindowsServiceControlManager](https://github.com/actions/runner/blob/v2.337.0/src/Runner.Listener/Configuration/WindowsServiceControlManager.cs): NETWORK SERVICE default, built-in account handling, directory permissions and install/start behavior. Existing services would be replaced by upstream configuration, which is why this installer refuses occupancy before invoking it.

The package API was observed on 2026-10-12 returning official Windows x64
v2.337.0, SHA256 `1150692afa94e71f872017e254ea55b6eece1eece3fe7e3a6d4c93d0a1b85cfc`.
This metadata observation is not a downloaded-package verification, installed
second runner, live CI pass or overlap measurement. The installer always
obtains current metadata and checks the actual downloaded bytes.
