# Windows Development Toolchain (Aurore)

This is the reference for the Windows development and trusted self-hosted CI
installation. Protocol amendment: 2026-10-06. The gates below are executable
requirements, not a claim that newly added checks have already passed.

| Tool | Required minimum / installation | Purpose |
|---|---|---|
| Windows | 11, x64 | Primary target (ADR-0001) |
| Visual Studio | 2026, Desktop development with C++ workload; 18.6+ recommended | MSVC, Windows SDK, x64 developer environment |
| MSVC | Toolset 14.51+ (compiler 19.51+) | C++23 `/std:c++23preview`; project `/W4 /WX` |
| LLVM | clang-cl, clang-format and clang-tidy 20.1.8+, identical versions from one full LLVM installation | Secondary compiler, formatting and analysis |
| CMake | 3.28+ | Repository CMake/preset requirements |
| Ninja | 1.11+ | Generator used by every preset |
| Git | 2.40+ | Repository maintenance baseline |
| vcpkg | Bootstrapped checkout; dependencies pinned by `vcpkg.json` builtin-baseline | `VCPKG_ROOT`; CI bootstrap commit is pinned in `ci.yml` |
| Vulkan SDK | LunarG 1.4.357.0+ (headers 1.4.357+) | x64 loader library, headers, validation layers, SDK tools |
| slangc | 2026.13.1+; bundled in the above SDK | Build-time Slang -> SPIR-V compilation (ADR-0007) |
| PowerShell | 7.2+ (`pwsh`); use a currently supported release | Native stderr redirection semantics required by probes and CI |
| Catch2 | 3.7.1, pinned in `tests/CMakeLists.txt` | Fetched by CMake; no separate installation |
| RenderDoc | Recommended, optional for toolchain diagnosis | Manual frame captures when required by a feature |
| GPU/vendor driver | Working Vulkan ICD for loader/device diagnosis; real GPU for interactive rendering evidence | Use current vendor driver; WMI inventory is not Vulkan validation |
| Tracy / vendor profiling tools | Optional until a feature needs them | Profiling; not an existing CI regression gate |

Use the [Windows setup instructions](windows.md) for installation. LLVM must
include its `compiler-rt` x64 sanitizer libraries, not just clang-cl.exe.
Standalone LLVM 22.1.8 was inspected on 2026-10-06 and contains the ASan DLL/
import library/thunks and UBSan standalone/C++ libraries; this is installation
research, not an executed sanitizer pass. Python and Node.js are not required
by these quality gates.

## Required environment

- `VCPKG_ROOT`: chosen bootstrapped checkout, reselected after VS initialization
  if it replaced the value with Visual Studio's bundled vcpkg. CI explicitly
  preserves the action's pinned checkout rather than selecting that bundled copy.
- `VULKAN_SDK`: installed LunarG SDK; recent releases may name the diagnostic
  tool `vulkaninfoSDK.exe` rather than `vulkaninfo.exe`.
- An **x64 Visual Studio developer shell**, including `cl`, `INCLUDE`, `LIB`,
  `WindowsSdkDir` and `VSCMD_ARG_TGT_ARCH=x64`. Ninja and clang-tidy do not
  replace the MSVC/Windows SDK environment.
- LLVM tools on PATH, with identical reported versions and executable directories
  from the same full installation used for the analysis/sanitizer builds. Select
  it **after** initializing the VS shell; see [windows.md](windows.md).

```powershell
./scripts/verify_environment.ps1
```

All mandatory checks must pass: missing/old tools, native nonzero statuses,
unreadable versions, mixed LLVM versions/install origins, or incomplete SDKs
exit 1. Each tool is resolved to the first application in PATH order; its exact
version and executable path are reported, and the three LLVM tools must match.
The script checks SDK installation and runs `vulkaninfo(SDK) --summary`, retaining
the reported loader/device information. This needs a functioning Vulkan ICD;
it does **not** establish renderer-required device capabilities, clean validation
layers during rendering, a rendered frame, or editor save/reload. Help output
is not a health probe (some Vulkan SDK tools legitimately exit 1 for `--help`);
no native nonzero status is ignored. Optional GPU inventory and RenderDoc
presence are explicitly INFO/WARN, never runtime proof.

PowerShell 7.0/7.1 can treat redirected informational native stderr as a
terminating PowerShell error under `ErrorActionPreference=Stop`, even when
the executable exits zero. The scripts require 7.2+, where redirected native
stderr no longer inherits that preference; native exit codes are checked
explicitly. This is a compatibility correction, not permission to ignore
nonzero exits. See [Microsoft's native-error semantics](https://learn.microsoft.com/en-us/powershell/module/microsoft.powershell.core/about/about_preference_variables#%24erroractionpreference).

## Exact quality commands

Run applicable commands from the repository root in the x64 developer shell.
This is the command catalog, not a requirement to run every configuration
locally on every task. Preserve diagnostics and actual command exit statuses
in the owning task's evidence. All presets explicitly enable tests, samples,
benchmarks and the editor, and CTest fails when no tests are discovered.

Human-approved2026-10-14 local policy (0017:T007): routine source work uses
one relevant Debug configure/build (normally msvc-debug), affected behavioral
tests and an actual changed-path smoke. Use an existing CTest `-R` selector
when it covers the affected behavior; otherwise run that preset's suite.
Expand local compiler/Release/sanitizer/analysis checks for affected configuration,
memory/UB, dependency/build, diagnostic or performance risk, recording why.
Do not routinely duplicate all six presets/Tidy before final full protected CI.
CI still runs all applicable checks below before merge. Required GPU/UI scenarios,
approvals, explicit task acceptance and feature DoD are unchanged; no omitted
local command is reported as executed. Documentation-only acceptance uses
state/link/contract checks; changed instructions still trigger full protected CI.

### Compiler/test matrix

For each of `msvc-debug`, `msvc-release`, `clang-debug`, `clang-release`:

```powershell
cmake --preset msvc-debug
cmake --build --preset msvc-debug
ctest --preset msvc-debug --output-on-failure
```

Replace the preset name consistently for the other three configurations.
Strict compiler warnings apply only to project targets, not fetched/vendor
libraries. A successful build does not execute the editor or GPU demos.

### Formatting

```powershell
./scripts/verify_quality.ps1 -Check Format
```

Every invocation of `clang-format --dry-run --Werror` is checked. Engine,
editor, runtime/game if present, tests, samples and benchmarks are included;
empty input and enumeration errors fail. The script does not rewrite files.

### Static analysis

```powershell
cmake --preset clang-analysis
cmake --build --preset clang-analysis
./scripts/verify_quality.ps1 -Check Tidy -BuildDirectory build/clang-analysis
```

Ninja exports `build/clang-analysis/compile_commands.json`. Building first
provides generated headers/shaders and dependencies. The quality script runs
`clang-tidy -p=<build-directory> --config-file=<repo>/.clang-tidy <source>` for
each project translation unit, using clang-cl compile commands and the x64
SDK include environment. It excludes fetched third-party translation units,
not project code. Header filtering accepts absolute or relative project paths,
including tests/samples/benchmarks. All existing check families still run.
The 2026-10-09 human-approved policy separates **blocking** compiler,
analyzer, correctness and local-copy diagnostics (the explicit
`WarningsAsErrors` list in `.clang-tidy`) from **advisory** generic API,
layout/style suggestions. Advisory output remains in retained reports;
it is not a claim that every recommendation is harmless or resolved.
No blanket autofix, bounds-check overhead, enum ABI rewrite or suppression
is introduced to manufacture success. Revisit findings in the affected
module's scoped review and obtain approval for material API/policy changes.

`.clangd` points code intelligence at the same analysis database, rather
than parsing C++23 as a default older dialect. Configure/build analysis
first and launch the agent/IDE in the required x64 developer environment.

### Debug sanitizers (Windows x64 clang-cl)

ASan and UBSan are separate required jobs, not aliases for ordinary Debug.
For ASan, expose the matching runtime DLL **before building** because Catch2
executes the test binary during post-build discovery:

```powershell
$resource = & clang-cl /clang:-print-resource-dir
if ($LASTEXITCODE -ne 0 -or -not $resource) { throw 'Cannot locate LLVM runtime.' }
$env:PATH = "$resource\lib\windows;$env:PATH"
cmake --preset clang-asan
cmake --build --preset clang-asan
ctest --preset clang-asan --output-on-failure

cmake --preset clang-ubsan
cmake --build --preset clang-ubsan
ctest --preset clang-ubsan --output-on-failure
```

Both presets remain **Debug** (no `NDEBUG`, no optimization), but use `/MD`
and Release-compatible imported C++ libraries: LLVM ASan rejects `/MDd`,
and the installed UBSan C++ runtime has `_ITERATOR_DEBUG_LEVEL=0`. Linking
Debug-CRT/iterator-level-2 libraries is an ABI mismatch, not a warning to
suppress. Ordinary Debug jobs retain their Debug CRT/iterator coverage.
The sanitizer presets map imported Debug configurations to Release (or
configuration-less C ABI/header-only targets), and inherit the matching
vcpkg Release DLL directory on PATH for build-time discovery and CTest.
Catch2 is built locally with the same `/MD` runtime and is also instrumented
in the ASan preset so STL container annotations agree across linked objects.
No annotations or ABI-mismatch checks are disabled. `/RTC1` is not used in
these separately instrumented Debug builds; ordinary Debug/Release policy
is unchanged.

- ASan compiles project targets with `-fsanitize=address` and frame pointers.
  Since CMake/Ninja invokes the MSVC-style linker directly, CMake adds the
  matching resource library directory, ASan import library, whole-archive
  dynamic-CRT thunk, SEH interceptor, and `/INCREMENTAL:NO` explicitly.
- UBSan compiles with `-fsanitize=undefined -fno-sanitize-recover=undefined`
  and frame pointers. Windows object autolink unconditionally adds a C++
  runtime for C++ input; `/clang:-fno-rtlib-defaultlib` disables that implicit
  selection and CMake explicitly links the complete standalone runtime for
  `undefined`. Its excluded `vptr`/CFI checks would require the separate C++
  archive; no configured undefined check is removed. The preset sets
  `UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`.
- Configuration fails for missing runtime files, a non-Debug/non-Windows/
  non-x64/non-clang-cl configuration, or an incompatible CRT/import mapping.
  It does not fall back to an unsanitized build or runtime-free trap-only checks.
- LLVM explicitly supports Windows UBSan and clang-cl runtime auto-linking.
  **MSVC cl.exe has no UBSan implementation**; do not apply GCC/Clang flags to
  it or label its ordinary Debug results ASan/UBSan. Windows ASan does not
  provide LeakSanitizer coverage. `undefined` does not include `vptr`, and
  object-size checking is limited without optimization; these are upstream
  sanitizer limits, not repository suppression rules.
- Instrumentation covers project code/consumers and fetched Catch2 in the
  ASan job; prebuilt third-party DLLs are not rebuilt/instrumented here.
  Passing CTest proves exercised paths, not all behavior or GPU validity.
- Static Jolt is the scoped exception to prebuilt dependencies: the human
  approved its vcpkg ASan variant on 2026-10-12 in 0015:T002 after a real
  annotate_string mismatch. Only clang-asan selects the overlay triplet;
  only joltphysics uses the consumer's exact clang-cl compiler, /MD Release
  dependency and ASan flags. Other ports keep standard settings and other
  presets use the standard triplet. Compiler path is passed before vcpkg
  install with ABI tracking; never disable compiler tracking or annotations.
  This does not change the Debug consumer or waive real backend smoke.
- When changing LLVM installations, refresh each affected configure preset with
  `cmake --fresh --preset <preset>` and confirm `CMAKE_CXX_COMPILER` in the
  resulting CMake cache names the selected installation before building.
  Use that compiler's resource directory for ASan; do not mix cached compilers
  with runtime DLLs from another LLVM release. CI reads the configured compiler
  from the ASan cache and publishes its runtime directory through `GITHUB_PATH`
  after configure, so it is available before both build discovery and CTest.
  It also re-prepends that exact directory **after vcvars** for build/test:
  the MSVC bin directory contains a different DLL with the same ASan name.
  GITHUB_PATH alone is insufficient once developer-shell initialization
  changes ordering; otherwise Catch2 discovery can exit0xc0000139.

Primary sources: [LLVM clang-cl runtime linking](https://clang.llvm.org/docs/UsersManual.html#finding-clang-runtime-libraries),
[ASan usage/platforms](https://clang.llvm.org/docs/AddressSanitizer.html),
[UBSan checks/platforms](https://clang.llvm.org/docs/UndefinedBehaviorSanitizer.html),
[MSVC ASan support](https://learn.microsoft.com/en-us/cpp/sanitizers/asan-building).
[LLVM's Windows ASan CRT restriction](https://github.com/google/sanitizers/wiki/AddressSanitizerWindowsPort#debug-crt-incompatibility),
[CMake imported-configuration mapping](https://cmake.org/cmake/help/latest/prop_tgt/MAP_IMPORTED_CONFIG_CONFIG.html).
[MSVC STL annotation consistency](https://learn.microsoft.com/en-us/cpp/sanitizers/error-container-overflow).
[LLVM Windows runtime-defaultlib selection](https://clang.llvm.org/docs/UsersManual.html#finding-clang-runtime-libraries).

The fully instrumented reflection-error compatibility workaround and its
native before/after evidence/revisit condition are recorded in
[TD-0005](../technical-debt.md#td-0005--windows-clang-cl-asan-exception-cleanup-compatibility-workaround).
No exception contract, test or sanitizer/annotation is disabled by it.

## CI installation, trust and retained evidence

CI uses the installed Windows x64 self-hosted SDK/Ninja/MSVC/LLVM/PowerShell
baseline. It **does not install the Vulkan SDK**. Install/update it for the
runner account and restart the service as described in
[self-hosted-runner.md](self-hosted-runner.md). vcpkg bootstrap remains pinned.
Action SHAs are verified against their official repository tags; token access
is `contents: read`, and checkout does not persist credentials.

The 2026-10-12 human-approved [ADR-0014](../decisions/ADR-0014-ci-task-delivery.md)
policy uses draft PRs for intermediate pushes, then final PR CI on Ready for
review/non-draft changes; manual dispatch runs full checks. There is no
duplicate main push run. Full code/build/dependency/CI/script/instruction/
unknown change scope still runs all six compiler/test presets, clang-tidy,
formatting and state. An explicit non-executable documentation/evidence-only
allowlist runs current mandatory scope/state/fixture checks without compiling
the engine; skipped checks are not claimed as passing tests.

Main's required Actions-app `quality-gate` must actually execute and require
every applicable dependency; failed/missing/cancelled applicable results
block merging. Migrate from the historical nine unconditional required
contexts only after the actual new full gate passes; strict freshness and
no bypass remain. The state job uses `-CheckTracked` without `-RequireReady`:
consistent blocked/approval checkpoints are valid, not permission to proceed.
All actions stay SHA-pinned and the token contents:read. New PR runs cancel
superseded runs, including conversion back to draft; draft jobs do not run
on the host. Two isolated runner services share the installed toolchain,
not workspaces; CMAKE_BUILD_PARALLEL_LEVEL=8 caps project builds and
VCPKG_MAX_CONCURRENCY=8 caps underlying dependency build parallelism.
Timeouts remain 10 minutes for state, 15 for formatting, 90 for build/analysis;
new scope/gate jobs have their bounded workflow timeouts. Actual deployment/
overlap and protected publication evidence belong to 0017, not this policy.

Configure/build/test/analysis/format/state transcripts and JUnit reports where
applicable remain `evidence-*` Actions artifacts for **14 days**. These are
scratch transport, not durable acceptance storage. Preserve existing Git
archives unchanged. Under [ADR-0015](../decisions/ADR-0015-single-pr-task-delivery.md),
new final CI proof and actual terminal delivery facts are assets of a dedicated
non-product evidence release in this same private repository. A run URL, local
download or runner cache alone does not retain expired reports.

### One-PR evidence release lifecycle

Before final CI, put code/contracts and local acceptance evidence in the one
owned draft PR. Record its **actual PR number/URL** and deterministic destination
`https://github.com/<owner>/<repo>/releases/tag/evidence-<feature>-<task>` in the
task ledger (for example `evidence-0017-T006` for `0017:T006`). Prepare release
notes/destination while draft; a declared link is not published proof. Commit
only observed acceptance and a truthful `[v]` publication snapshot, never future
CI, merge, cleanup or `[x]`. Observe the remote final reviewed head before Ready.
Any changed source head requires fresh applicable CI and review.

Use existing maintainer `gh` credentials **outside CI** for all release/merge
operations. Runner permissions remain `contents: read`; no new workflow,
credential provisioning, forwarding wrapper or repository-wide immutable-release
setting is required. After required local acceptance/review, actual human/GPU
approvals and protected current-head CI succeed, perform native guarded merge
and owned cleanup under AGENTS and /next. No final human merge approval is
required; missing prerequisites, bypass and automatic rebase remain forbidden.

Collect the successful **current source-head** run's raw artifact ZIPs (11 for
full scope, 3 for documentation), workflow/job/head metadata, native workflow
logs, scope/gate proof, JUnit where applicable, local evidence and actual
source/merge/cleanup observations. `gh run view --log` is required: child pwsh
stdout can be absent from Start-Transcript. Full scope requires all six presets,
state/scope/tidy/format/gate success. Documentation requires state/scope/gate
success and explicit NOT APPLICABLE/skipped engine/analysis/format jobs, not
passing tests. Inspect all native reports and gate dependencies; successful CI
does not establish GPU/performance acceptance or discharge required approvals.

The following native PowerShell 7.4+ sequence is an operator procedure, not a
new script. Set `$repo`, `$task`, `$pr`, `$head`, `$base`, `$run`, `$branch` from
the recorded reviewed PR/run; set `$tested` from retained scope/gate and `$merge`
from the **observed MERGED PR**, never from guessed latest main. Use full SHAs.
Use a fresh staging directory outside the checkout. Every native nonzero exit
blocks publication; check `$LASTEXITCODE` immediately (including Git/gh commands).
Do not overwrite an existing published destination on recovery: fetch and verify
it first. A missing/mismatched asset remains this same task's publication work.

```powershell
$tag = 'evidence-' + ($task -replace ':', '-')
$stage = Join-Path $env:TEMP ($tag + '-' + [guid]::NewGuid())
$payload = Join-Path $stage 'payload'
New-Item -ItemType Directory -Path "$payload/raw", "$payload/local" | Out-Null
gh auth status
if ($LASTEXITCODE) { throw 'Maintainer authentication unavailable' }
gh pr view $pr --repo $repo --json number,url,state,headRefOid,baseRefOid,headRefName,mergeCommit > "$payload/pr.json"
if ($LASTEXITCODE) { throw 'PR observation failed' }
$p = Get-Content "$payload/pr.json" -Raw | ConvertFrom-Json
if ($p.number -ne $pr -or $p.state -ne 'MERGED' -or $p.headRefOid -cne $head -or
    $p.headRefName -cne $branch -or $p.mergeCommit.oid -cne $merge) { throw 'PR identity mismatch' }
gh run view $run --repo $repo --json databaseId,url,headSha,status,conclusion,event,workflowName,jobs > "$payload/run.json"
if ($LASTEXITCODE) { throw 'Run observation failed' }
$r = Get-Content "$payload/run.json" -Raw | ConvertFrom-Json
if ($r.databaseId -ne $run -or $r.headSha -cne $head -or $r.status -ne 'completed' -or
    $r.conclusion -ne 'success' -or $r.event -ne 'pull_request') { throw 'Run identity mismatch' }
gh run view $run --repo $repo --log > "$payload/workflow.log"
if ($LASTEXITCODE) { throw 'Native logs unavailable' }
gh api "repos/$repo/actions/runs/$run/artifacts?per_page=100" > "$payload/artifacts.json"
if ($LASTEXITCODE) { throw 'Artifact inventory unavailable' }
$inventory = Get-Content "$payload/artifacts.json" -Raw | ConvertFrom-Json
foreach ($a in $inventory.artifacts) {
    if ($a.expired -or $a.name -notlike 'evidence-*') { throw 'Unexpected/expired artifact' }
    gh api "repos/$repo/actions/artifacts/$($a.id)/zip" > "$payload/raw/$($a.name).zip"
    if ($LASTEXITCODE) { throw "Raw artifact download failed: $($a.name)" }
}
Expand-Archive "$payload/raw/evidence-ci-scope.zip" "$stage/scope"
Expand-Archive "$payload/raw/evidence-quality-gate.zip" "$stage/gate"
$s = Get-Content "$stage/scope/scope.json" -Raw | ConvertFrom-Json
$g = Get-Content "$stage/gate/gate.json" -Raw | ConvertFrom-Json
if ($s.scope -cnotin @('full', 'documentation') -or $s.base -cne $base -or
    $s.tested -cne $tested -or $g.tested -cne $tested -or $g.accepted -ne $true -or
    @($g.errors).Count -ne 0) { throw 'Retained scope/gate identity mismatch' }
$expected = if ($s.scope -ceq 'full') { 11 } else { 3 }
if ($inventory.total_count -ne $expected -or @($inventory.artifacts).Count -ne $expected) {
    throw 'Incomplete native artifact set'
}
```

Before packaging, inspect retained gate dependencies and all run jobs against
the applicability rules above; compare native logs/JUnit and the exact tested
merge's parents to recorded `$head`/`$base`. The PR's base ref can move after
merge: the accepted run's scope/base and tested ancestry, not today's main,
own the tested base identity. Copy the task's real local evidence into
`$payload/local`, and retain native exact-head merge output and cleanup outputs
inside `$payload`. Observe remote branch absence (`git ls-remote --heads origin
"refs/heads/$branch"`, successful with no match), owned local branch absence
(`git branch --list $branch`, no match), clean worktree and main exactly `$merge`
after native safe fast-forward/owned deletion. Record these outputs, including
native statuses, as cleanup proof; never set receipt booleans from intent.

Only after these observations, create `evidence.zip` containing all payload
files. `delivery.json` is **outside** this archive to avoid a self-hash. Its
schema-1 fields are required; `checks` contains actual job names/conclusions,
including explicit skipped nonapplicable jobs. `accepted:true` describes the
retained applicable gate, not independent requirement or approval acceptance.

```powershell
Compress-Archive -Path "$payload/*" -DestinationPath "$stage/evidence.zip"
$hash = (Get-FileHash "$stage/evidence.zip" -Algorithm SHA256).Hash.ToLowerInvariant()
$receipt = [ordered]@{
    schemaVersion = 1; repository = $repo; task = $task; pr = $pr
    head = $head; base = $base; tested = $tested; merge = $merge; run = $run
    branch = $branch; accepted = $true; scope = $s.scope
    checks = @($r.jobs | ForEach-Object { @{ name = $_.name; conclusion = $_.conclusion } })
    cleanup = @{ remoteBranchAbsent = $true; localBranchAbsent = $true; main = $merge }
    archive = @{ name = 'evidence.zip'; sha256 = $hash }
}
$receipt | ConvertTo-Json -Depth 10 | Set-Content "$stage/delivery.json" -Encoding utf8
gh release create $tag --repo $repo --draft --prerelease --latest=false --target $merge --title "$task delivery evidence" --notes "Task $task; PR #$pr; head $head; run $run; merge $merge. Non-product evidence."
if ($LASTEXITCODE) { throw 'Draft release creation failed' }
gh release upload $tag "$stage/evidence.zip" "$stage/delivery.json" --repo $repo
if ($LASTEXITCODE) { throw 'Evidence upload failed' }
gh release edit $tag --repo $repo --draft=false --prerelease --latest=false
if ($LASTEXITCODE) { throw 'Release publication failed' }
gh release view $tag --repo $repo --json tagName,targetCommitish,isDraft,isPrerelease,assets,url > "$stage/release.json"
if ($LASTEXITCODE) { throw 'Published release observation failed' }
gh api "repos/$repo/releases/tags/$tag" > "$stage/release-api.json"
if ($LASTEXITCODE) { throw 'Published asset metadata unavailable' }
gh api "repos/$repo/commits/$tag" --jq .sha > "$stage/tag-commit.txt"
if ($LASTEXITCODE) { throw 'Published tag resolution failed' }
$release = Get-Content "$stage/release.json" -Raw | ConvertFrom-Json
if ($release.isDraft -or !$release.isPrerelease -or $release.tagName -cne $tag -or
    (Get-Content "$stage/tag-commit.txt" -Raw).Trim() -cne $merge) { throw 'Published destination mismatch' }
gh release download $tag --repo $repo --dir "$stage/download" --pattern evidence.zip --pattern delivery.json
if ($LASTEXITCODE) { throw 'Published assets unavailable' }
$d = Get-Content "$stage/download/delivery.json" -Raw | ConvertFrom-Json
foreach ($field in @('schemaVersion','repository','task','pr','head','base','tested','merge','run','branch','accepted','scope')) {
    if ($d.$field -cne $receipt[$field]) { throw "Receipt mismatch: $field" }
}
if ($d.cleanup.remoteBranchAbsent -ne $true -or $d.cleanup.localBranchAbsent -ne $true -or
    $d.cleanup.main -cne $merge -or $d.archive.name -cne 'evidence.zip' -or
    $d.archive.sha256 -cne $hash -or
    (Get-FileHash "$stage/download/evidence.zip" -Algorithm SHA256).Hash.ToLowerInvariant() -cne $hash) {
    throw 'Published receipt/archive mismatch'
}
$published = Get-Content "$stage/release-api.json" -Raw | ConvertFrom-Json
foreach ($name in @('evidence.zip', 'delivery.json')) {
    $asset = @($published.assets | Where-Object name -CEQ $name)
    if ($asset.Count -ne 1) { throw "Missing/duplicate published asset: $name" }
    $downloadHash = (Get-FileHash "$stage/download/$name" -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($asset[0].digest -and $asset[0].digest -cne "sha256:$downloadHash") {
        throw "GitHub asset digest mismatch: $name"
    }
}
Expand-Archive "$stage/download/evidence.zip" "$stage/verified"
```

Verify archive CRC integrity (including all retained raw ZIPs), the re-downloaded
reports/logs and receipt `checks` against native run/job metadata and gate
dependencies, not merely upload success. Recovery also verifies the receipt
archive digest is lowercase 64-hex and all required schema fields are present.
An existing tag must already resolve to the observed exact merge; never reuse
or create a tag pointing to unknown latest main. A draft is not delivery.
Confirm the release was published as prerelease/non-latest and both assets are
present; do not change repository-wide immutability settings. Completion requires
this PUBLISHED re-download/identity/hash verification plus actual merge/cleanup.

The receipt owns only late terminal delivery facts. It cannot replace local
acceptance, human/GPU approval or the committed contracts. Keep the merged `[v]`
snapshot truthful at its revision. The next `/next` first verifies this published
receipt, its archive and native identities/gate/cleanup, then reconciles the Git
snapshot before successor readiness checks. Fold observed `[x]`/rollup/checkpoint
facts into the **next ordinary task's branch/PR**; no second receipt, closure or
recovery-bookkeeping PR, no direct main commit and no rerun of prior implementation.
Missing/mismatched proof keeps the same task in publication; no successor skips.
The state checker remains offline; network recovery belongs to /next.
For historical recovery, `cleanup.main == merge` proves main at delivery;
today's main may legitimately be later. Verify historical native PR/head/tag
associations and retained cleanup proof, not today's main equality to an old
merge. Only a committed `[v]` snapshot plus verified terminal receipt qualifies;
an unvalidated `[ ]`, `[~]` or `[!]` cannot be completed by a release alone.
After Actions runs/checks expire, hash-checked retained native run/jobs/gate/
workflow metadata supplies that historical CI proof. Native historical PR
and release/tag identities must still match. Do not require an unexpired
Actions page or convert historical proof into current-head check success.

Official references: [gh release create](https://cli.github.com/manual/gh_release_create),
[upload](https://cli.github.com/manual/gh_release_upload),
[edit](https://cli.github.com/manual/gh_release_edit),
[download](https://cli.github.com/manual/gh_release_download),
[release management](https://docs.github.com/en/repositories/releasing-projects-on-github/managing-releases-in-a-repository),
[release assets API](https://docs.github.com/en/rest/releases/assets), and
[Actions artifact retention](https://docs.github.com/en/actions/how-tos/manage-workflow-runs/download-workflow-artifacts).

## Performance baseline execution

The benchmark executable is under `benchmarks/`, not `tests/`. After a Release
build, run from the repository root:

```powershell
./build/msvc-release/benchmarks/aurore_bench_job_system.exe
```

This writes `docs/performance/job-system-baseline.json`; preserve the BEFORE
measurement and review the AFTER result before accepting a baseline update.
Do not run it in CI to overwrite the committed baseline or treat one timing
measurement as an automatic regression gate. RenderDoc captures and interactive
GPU/performance evidence require the approved feature-specific procedure.
