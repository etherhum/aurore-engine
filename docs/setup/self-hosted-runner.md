# Self-hosted GitHub Actions runner (Windows dev machine)

Status: APPLIED (2026-08-27). Runner `STATION` registered and online;
`.github/workflows/ci.yml`'s `build`/`format-check` jobs run on
`[self-hosted, Windows, X64]` (not `windows-latest`). All 5 CI checks
(clang-debug/release, msvc-debug/release, clang-format) verified green
on this runner (PR #22). This document remains as the setup/
troubleshooting reference (Steps 1-5 below), not a pending TODO.

## Why

`ci.yml` currently runs on `windows-latest` (GitHub-hosted runners),
which are billed per-minute and currently blocked on this account
("recent account payments have failed or your spending limit needs to
be increased" — GitHub Actions error, 2026-08-27). This machine already
has the full toolchain installed (Visual Studio 2026, Clang 20.x,
Vulkan SDK, Ninja, vcpkg, RenderDoc — see `docs/setup/toolchain.md`),
so a self-hosted runner avoids the billing problem entirely and is
free. As a side benefit, it also has a **real GPU** (AMD RX 7900 XTX),
which GitHub-hosted `windows-latest` runners do not — this does not
retroactively fix `docs/known-issues.md` KI-0001 for GitHub-hosted CI,
but it means *this machine's* self-hosted runner could, in principle,
eventually run real Vulkan device/rendering tests in CI too (a future
possibility, not part of this guide's scope).

## Security note (read first)

Self-hosted runners execute arbitrary code from workflow files in the
repo on **this physical machine**, with whatever permissions the
runner process has. This is safe here because:
- The repository is private (constitution: "Repository is currently
  private").
- Only you push to it / open PRs against it (solo-dev project).

If the repo ever becomes public, or other contributors gain push/PR
access, **stop using a self-hosted runner** (or restrict workflows to
require approval for PRs from outside collaborators) — a malicious PR
from an external contributor could otherwise run arbitrary code on
your machine. GitHub's own docs call this out explicitly for public
repos.

## Step 1 — Register the runner with the repository

1. Go to
   `https://github.com/etherhum/aurore-engine/settings/actions/runners/new`
   (Settings → Actions → Runners → "New self-hosted runner").
2. Select **Windows** / **x64**.
3. GitHub shows a set of PowerShell commands with a repo-specific
   registration token embedded — copy them, they look like this
   (yours will have a different token/URL, and the token expires after
   ~1 hour, so do this step right before running the commands):

   ```powershell
   # Create a folder and download the runner package
   mkdir C:\actions-runner ; cd C:\actions-runner
   Invoke-WebRequest -Uri https://github.com/actions/runner/releases/download/v2.<latest>/actions-runner-win-x64-2.<latest>.zip -OutFile actions-runner-win-x64.zip
   Add-Type -AssemblyName System.IO.Compression.FileSystem
   [System.IO.Compression.ZipFile]::ExtractToDirectory("$PWD\actions-runner-win-x64.zip", "$PWD")

   # Configure (paste the exact command GitHub shows you - includes your token)
   ./config.cmd --url https://github.com/etherhum/aurore-engine --token <TOKEN_FROM_GITHUB_UI>
   ```

4. During `config.cmd`, you'll be prompted for:
   - Runner group: press Enter (default).
   - Runner name: e.g. `aurore-dev-pc` (any name is fine).
   - **Labels**: press Enter to accept the default (`self-hosted`,
     `Windows`, `X64`) — with only one runner registered, no extra
     custom label is needed. (If you later register a second runner
     and want to target this specific machine, add a custom label
     then, e.g. `aurore-dev`, and update `ci.yml`'s `runs-on:` to
     match exactly — GitHub requires an exact label-set match, which
     is what caused the first attempt here to queue forever: `ci.yml`
     asked for `aurore-dev` but the registered runner only had
     `self-hosted, Windows, X64`.)
   - Work folder: press Enter (default `_work`).

## Step 2 — Run the runner as a Windows service (recommended)

So it survives reboots and doesn't need a terminal left open:

```powershell
cd C:\actions-runner
./svc.sh install   # NOTE: on Windows this is actually a .cmd, see below
```

On Windows specifically, use the service install command the runner
ships with instead:

```powershell
cd C:\actions-runner
.\config.cmd --url https://github.com/etherhum/aurore-engine --token <TOKEN> --runasservice
```

Passing `--runasservice` during configuration installs it directly as
a Windows service (`actions.runner.etherhum-aurore-engine.<name>`),
visible in `services.msc`, starting automatically on boot. If you
already configured it without that flag, re-run `config.cmd remove`
first (see Step 4), then re-configure with `--runasservice`.

Alternative (manual, no service - only runs while you keep a terminal
open): `cd C:\actions-runner; .\run.cmd`.

## Step 3 — Verify it's online

`https://github.com/etherhum/aurore-engine/settings/actions/runners`
should show your runner with a green "Idle" status.

## Step 4 — Point `ci.yml` at the self-hosted runner (already applied)

`.github/workflows/ci.yml`'s `build`/`format-check` jobs already use:

```yaml
  build:
    name: ${{ matrix.compiler }}-${{ matrix.config }}
    runs-on: [self-hosted, Windows, X64]
    ...
  format-check:
    name: clang-format
    runs-on: [self-hosted, Windows, X64]
```

**Important — label set must match the registered runner exactly**:
GitHub's `runs-on: [...]` requires every listed label to be present on
a runner, or the job queues forever with no error (this happened once
during setup: `ci.yml` initially asked for a fourth custom label,
`aurore-dev`, that the runner was never actually configured with).
Check the runner's real labels anytime via:
`gh api repos/etherhum/aurore-engine/actions/runners` (or the Settings
→ Actions → Runners page) and make sure `runs-on:` lists a subset of
what's shown there.

The `Install Vulkan SDK`/`Setup Ninja` steps were removed from `ci.yml`
(redundant — both already installed machine-wide, see
`docs/setup/toolchain.md`), which also speeds up runs. `vcpkg`/CMake
build caches now persist between runs too (unlike GitHub-hosted VMs,
which start clean every time).

## Step 5 — Confirm

Push any small commit (or re-run PR checks via `gh pr checks --watch`
or the Actions UI's "Re-run jobs") and confirm the `build`/
`format-check` jobs pick up the self-hosted runner (visible in the
Actions run's job details: "Job is about to start running on the
self-hosted runner: <name>") and go green.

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

## Uninstalling / removing the runner later

```powershell
cd C:\actions-runner
.\config.cmd remove --token <NEW_REMOVAL_TOKEN_FROM_GITHUB_UI>
```

(Get a fresh removal token from the same Settings → Actions → Runners
page if the original registration token has expired — it's a
different, short-lived token generated per-action.)
