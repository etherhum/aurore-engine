# Self-hosted GitHub Actions runner (Windows dev machine)

Status: guide only — not yet wired into `.github/workflows/ci.yml`
(that change is a small, separate step at the end of this guide, applied
once the runner is confirmed online).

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

## Step 4 — Point `ci.yml` at the self-hosted runner

Once Step 3 shows "Idle", change `.github/workflows/ci.yml`'s
`runs-on:` lines from `windows-latest` to the self-hosted label set.
Two jobs need updating (`build` matrix job and `format-check`):

```yaml
  build:
    name: ${{ matrix.compiler }}-${{ matrix.config }}
    runs-on: [self-hosted, Windows, X64]
    ...
  format-check:
    name: clang-format
    runs-on: [self-hosted, Windows, X64]
```

Everything else in `ci.yml` (Vulkan SDK install step, vcpkg setup,
Ninja install, `cmake --preset`/`cmake --build`/`ctest` invocations)
can stay as-is initially — they'll just run against your machine's
already-installed tools/PATH instead of a fresh GitHub-hosted VM. Two
follow-ups worth doing once this is confirmed working (not required
for the first green run):
- Remove the `Install Vulkan SDK`/`Setup Ninja` steps (redundant –
  already installed on this machine per `docs/setup/toolchain.md`) to
  speed up runs.
- `vcpkg`/CMake build caches will now persist between runs (unlike
  GitHub-hosted VMs, which start clean every time) — expect much
  faster CI after the first run per branch.

Do not apply this `ci.yml` change until Step 3's "Idle" status is
confirmed — otherwise every subsequent PR's CI will queue forever
waiting for an offline runner.

## Step 5 — Confirm

Push any small commit (or re-run the failed PR #22 checks via
`gh pr checks --watch` or the Actions UI's "Re-run jobs") and confirm
the `build`/`format-check` jobs pick up the self-hosted runner (visible
in the Actions run's job details: "Job is about to start running on
the self-hosted runner: <name>") and go green.

## Uninstalling / removing the runner later

```powershell
cd C:\actions-runner
.\config.cmd remove --token <NEW_REMOVAL_TOKEN_FROM_GITHUB_UI>
```

(Get a fresh removal token from the same Settings → Actions → Runners
page if the original registration token has expired — it's a
different, short-lived token generated per-action.)
