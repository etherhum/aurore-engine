#Requires -Version 7.2
[CmdletBinding()]
param()

# Consumer-visible scenarios use real commits, trees and native Git, never mocks. The repositories
# are prepared one after the other; the classifier then runs on all of them at once, in this process.
# The malformed deltas run it in a process of its own and check the exit code there.
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$classifier = Join-Path $PSScriptRoot 'ci_change_scope.ps1'
$pwsh = Join-Path $PSHOME $(if ($IsWindows) { 'pwsh.exe' } else { 'pwsh' })
$fixtureRoot = Join-Path ([System.IO.Path]::GetTempPath()) ('aurore-ci-scope-' + [guid]::NewGuid().ToString('N'))
$failures = [System.Collections.Generic.List[string]]::new()
$cases = [System.Collections.Generic.List[object]]::new()
$passed = 0

function Invoke-FixtureGit([string]$Root, [string[]]$Arguments) {
    $text = @(& git -C $Root @Arguments 2>&1)
    if ($LASTEXITCODE -ne 0) { throw "Native Git fixture failed: $($text -join ' ')" }
    return ($text -join "`n")
}

function Write-FixtureFile([string]$Root, [string]$Path, [string]$Text = "fixture`n") {
    $fullPath = Join-Path $Root $Path
    [void][System.IO.Directory]::CreateDirectory((Split-Path -Parent $fullPath))
    [System.IO.File]::WriteAllText($fullPath, $Text)
}

function Save-FixtureCommit([string]$Root) {
    [void](Invoke-FixtureGit $Root @('add', '--all'))
    [void](Invoke-FixtureGit $Root @('commit', '--quiet', '--allow-empty', '-m', 'native fixture change'))
    return (Invoke-FixtureGit $Root @('rev-parse', 'HEAD')).Trim()
}

function Assert-ScopeFixture(
    [string]$Name, [scriptblock]$Change, [string]$Scope = 'full',
    [string]$Platforms = $(if ($Scope -eq 'full') { 'both' } else { 'none' }),
    [hashtable]$Seed = @{}, [hashtable]$SeedModes = @{}, [int]$ExitCode = 0, [string]$BaseOverride,
    [string]$TestedOverride, [switch]$EmptyBase, [switch]$EmptyTested,
    [switch]$Manual
) {
    try {
        $root = Join-Path $fixtureRoot $Name
        [void][System.IO.Directory]::CreateDirectory($root)
        [void](Invoke-FixtureGit $root @('init', '--quiet', '--initial-branch=main'))
        [System.IO.File]::AppendAllText((Join-Path $root '.git/config'), @"
[user]
	name = CI scope fixture
	email = ci-scope-fixture@example.invalid
[commit]
	gpgsign = false
[core]
	autocrlf = false
	hooksPath = disabled-hooks
"@)
        foreach ($path in $Seed.Keys) { Write-FixtureFile $root $path $Seed[$path] }
        $base = Save-FixtureCommit $root
        if ($SeedModes.Count -gt 0) {
            foreach ($path in $SeedModes.Keys) {
                $object = (Invoke-FixtureGit $root @('rev-parse', "HEAD:$path")).Trim()
                [void](Invoke-FixtureGit $root @('update-index', '--cacheinfo', $SeedModes[$path], $object, $path))
            }
            [void](Invoke-FixtureGit $root @('commit', '--quiet', '-m', 'tracked seed modes'))
            $base = (Invoke-FixtureGit $root @('rev-parse', 'HEAD')).Trim()
        }
        & $Change $root $base
        $tested = (Invoke-FixtureGit $root @('rev-parse', 'HEAD')).Trim()
        $baseRef = if ($EmptyBase) { '' } elseif ($BaseOverride) { $BaseOverride } else { $base }
        $testedRef = if ($EmptyTested) { '' } elseif ($TestedOverride) { $TestedOverride } else { $tested }
        $arguments = @{ Root = $root; TestedRef = $testedRef; GitHubOutputPath = "$root-outputs.txt" }
        if ($Manual) { $arguments.Full = $true } else { $arguments.BaseRef = $baseRef }
        $cases.Add([pscustomobject]@{ Name = $Name; Arguments = $arguments; Outputs = "$root-outputs.txt"
            Scope = $Scope; Platforms = $Platforms; ExitCode = $ExitCode })
    } catch {
        $failures.Add("${Name}: $($_.Exception.Message)")
    }
}

# One change of one new file for each path, all in one repository: the paths need no work tree.
function Add-PathFixtures([string]$Name, [string[]]$Paths, [string]$Scope = 'full', [string]$Platforms = 'both') {
    $root = Join-Path $fixtureRoot $Name
    [void](Invoke-FixtureGit $fixtureRoot @('init', '--quiet', $root))
    $author = 'committer CI scope fixture <ci-scope-fixture@example.invalid> 1700000000 +0000'
    $stream = [System.Text.StringBuilder]::new("commit refs/heads/base`nmark :1`n$author`ndata 4`nbase`n")
    for ($index = 0; $index -lt $Paths.Count; $index++) {
        [void]$stream.Append("commit refs/heads/path-$index`n$author`ndata 4`npath`nfrom :1`nM 100644 inline $($Paths[$index])`ndata 8`nfixture`n`n")
        $cases.Add([pscustomobject]@{ Name = "$Name-$index"; Outputs = "$root-$index-outputs.txt"; Scope = $Scope; Platforms = $Platforms; ExitCode = 0
            Arguments = @{ Root = $root; BaseRef = 'base'; TestedRef = "path-$index"; GitHubOutputPath = "$root-$index-outputs.txt" } })
    }
    # Git for Windows otherwise refuses a name that a commit made elsewhere may have.
    $stream.Append("done`n").ToString() | & git -C $root -c core.protectNTFS=false fast-import --quiet --done
    if ($LASTEXITCODE -ne 0) { throw "git fast-import failed for $Name" }
}

function Invoke-ScopeFixtures {
    $cases | ForEach-Object -ThrottleLimit ([Environment]::ProcessorCount) -Parallel {
        $case = $_
        $problem = try {
            $arguments = $case.Arguments
            $output = @(& $using:classifier @arguments 2>&1)
            $actualExit = $LASTEXITCODE
            if ($actualExit -ne $case.ExitCode) { throw "exit $actualExit, expected $($case.ExitCode); $($output -join ' ')" }
            $result = ($output -join "`n") | ConvertFrom-Json
            $written = if (Test-Path -LiteralPath $case.Outputs) { @(Get-Content -LiteralPath $case.Outputs) } else { @() }
            if ($case.ExitCode -ne 0) {
                if ($result.valid -or $result.scope -cne 'invalid' -or -not $result.fullRequired -or
                    $result.platforms -cne 'both' -or $written.Count) { throw 'Invalid input did not fail closed.' }
            } elseif (-not $result.valid -or $result.scope -cne $case.Scope -or $result.platforms -cne $case.Platforms -or
                $result.fullRequired -ne ($case.Scope -eq 'full') -or $written -cnotcontains "platforms=$($case.Platforms)") {
                throw "Unexpected classification, expected $($case.Scope)/$($case.Platforms): $($output -join ' ')"
            }
        } catch { $_.Exception.Message }
        [pscustomobject]@{ Name = $case.Name; Problem = $problem }
    }
}

# What the classifier answers when Git itself returns nonsense: a stub on PATH replaces it.
function Assert-MalformedDelta([string]$Name, [string]$Delta) {
    $bin = Join-Path $fixtureRoot "git-$Name"
    [void][System.IO.Directory]::CreateDirectory($bin)
    $file = Join-Path $bin 'delta'
    [System.IO.File]::WriteAllText($file, $Delta)
    $commit = 'a' * 40
    if ($IsWindows) {
        Write-FixtureFile $bin 'git.cmd' "@if `"%3`"==`"rev-parse`" (echo $commit) else (type `"$file`")`r`n"
    } else {
        Write-FixtureFile $bin 'git' "#!/bin/sh`nif [ `"`$3`" = rev-parse ]; then echo $commit; else cat '$file'; fi`n"
        chmod +x (Join-Path $bin 'git')
    }
    $path = $env:PATH
    try {
        $env:PATH = $bin + [System.IO.Path]::PathSeparator + $path
        $output = @(& $pwsh -NoProfile -NonInteractive -File $classifier -Root $bin -BaseRef base 2>&1)
        $actualExit = $LASTEXITCODE
    } finally { $env:PATH = $path }
    $result = ($output -join "`n") | ConvertFrom-Json
    if ($actualExit -eq 1 -and -not $result.valid -and $result.scope -ceq 'invalid' -and $result.platforms -ceq 'both') {
        $script:passed++
        Write-Output "PASS: malformed-$Name"
    } else { $script:failures.Add("malformed-${Name}: exit $actualExit; $($output -join ' ')") }
}

# The rules against this repository: a private file still exists where the rules look for it, and a test
# file of one host has no case on the other (tests/platform_cases.json).
function Assert-RepositoryPlatforms([hashtable]$Samples) {
    $source = Split-Path $PSScriptRoot -Parent
    $tracked = @((Invoke-FixtureGit $source @('ls-files', '-z')).Split([char]0, [StringSplitOptions]::RemoveEmptyEntries))
    $root = Join-Path $fixtureRoot 'repository'
    [void](Invoke-FixtureGit $fixtureRoot @('init', '--quiet', $root))
    foreach ($setting in 'user.name=fixture', 'user.email=ci-scope-fixture@example.invalid', 'commit.gpgsign=false', 'core.autocrlf=false') {
        [void](Invoke-FixtureGit $root (@('config') + $setting.Split('=')))
    }
    [void](Save-FixtureCommit $root)
    foreach ($path in $tracked) { Write-FixtureFile $root $path }
    [void](Save-FixtureCommit $root)
    $result = (& $pwsh -NoProfile -NonInteractive -File $classifier -Root $root -BaseRef 'HEAD~1') -join "`n" | ConvertFrom-Json
    $platform = @{}
    foreach ($change in $result.changes) { $platform[$change.path] = $change.platform }
    $problems = @(foreach ($name in $Samples.Keys) {
            foreach ($path in $Samples[$name]) { if ($platform[$path] -cne $name) { "$path is not a $name file of this repository" } }
        })
    $whole = @{}
    foreach ($entry in Get-Content -Raw -LiteralPath (Join-Path $source 'tests/platform_cases.json') | ConvertFrom-Json) {
        if (-not $entry.PSObject.Properties['cases']) { $whole["tests/$($entry.source)"] = $entry.host }
    }
    $problems += @($platform.Keys | Where-Object { $_ -cmatch '^tests/test_' -and $platform[$_] -cin 'windows', 'mac' -and $whole[$_] -cne $platform[$_] } |
        ForEach-Object { "$_ is a $($platform[$_]) file here, but platform_cases.json does not give all its cases to that host" })
    if ($problems.Count -or $platform.Count -lt 100) { $script:failures.Add("repository-platforms: $($platform.Count) files; $($problems -join '; ')") }
    else { $script:passed++; Write-Output 'PASS: repository-platforms' }
}

$exitCode = 0
try {
    [void][System.IO.Directory]::CreateDirectory($fixtureRoot)
    $documentationPaths = @(
        'PROJECT_STATUS.md', 'MILESTONES.md', 'FEATURES.md', 'ROADMAP.md', 'README.md',
        'docs/architecture/nested/contract.md',
        'docs/space and café.md',
        '.specify/specs/0017-ci-task-delivery/spec.md',
        '.specify/specs/0017-ci-task-delivery/plan.md',
        '.specify/specs/0017-ci-task-delivery/tasks.md',
        '.specify/specs/0017-ci-task-delivery/research.md',
        '.specify/specs/0017-ci-task-delivery/ci-evidence-38241199538.zip',
        '.specify/specs/0017-ci-task-delivery/validation-evidence-2026-10-12.zip',
        '.specify/specs/0017-ci-task-delivery/validation-evidence-t001-2026-10-12.zip',
        'docs/performance/renderdoc/triangle_demo_frame1257.rdc',
        'docs/performance/renderdoc/scene_demo_hierarchy_screenshot.png',
        'AGENTS.md', 'CLAUDE.md', '.agents/README.md', '.agents/protocols/next.md'
    )
    Add-PathFixtures 'documentation' $documentationPaths 'documentation' 'none'
    $fullPaths = @(
        'engine/core/source.cpp', 'tests/core/test.cpp', 'CMakeLists.txt', 'CMakePresets.json',
        'cmake/options.cmake', 'vcpkg.json', 'vcpkg-configuration.json',
        '.github/workflows/ci.yml', 'scripts/check.ps1', 'agents.md', '.agents/run.ps1',
        '.claude/commands/next.md', '.claude/agents/vulkan.md', '.claude/settings.json', '.specify/memory/constitution.md',
        '.specify/templates/task-template.md', 'docs/AGENTS.md',
        'docs/agents.md',
        '.clang-tidy', 'unknown.md', 'docs/config.json',
        '.specify/specs/0017-ci-task-delivery/arbitrary.zip',
        'docs/performance/renderdoc/run.ps1', 'docs/performance/renderdoc/arbitrary.zip'
    )
    Add-PathFixtures 'full-path' $fullPaths
    # One host compiles these files: only its checks apply.
    $platformPaths = @{
        windows = @('engine/platform/src/win32_window.cpp', 'engine/platform/win32/include/aurore/platform/win32_ui_hook.hpp',
            'engine/rhi/vulkan/src/vulkan_device.cpp', 'engine/rhi/vulkan/src/vulkan_common.hpp', 'editor/imgui_platform_win32.cpp',
            'engine/shader_system/src/directory_watcher_win32.cpp', 'tools/aurore_cli/main_win32.cpp', 'tests/test_vulkan_readback.cpp',
            'tests/test_upload_service.cpp', 'tests/vulkan_upload_bench.hpp')
        mac = @('engine/platform/mac/src/file_dialog.mm', 'engine/platform/mac/src/sdl_events.hpp',
            'engine/platform/mac/include/aurore/platform/sdl_ui_hook.hpp', 'editor/automation_transport_mac.cpp', 'editor/automation_socket.cpp',
            'engine/shader_system/src/host_process_posix.cpp', 'tools/aurore_cli/pipe_client_mac.hpp', 'samples/mac_platform_demo/main.cpp',
            'engine/rhi/metal/src/metal_device.cpp', 'engine/rhi/metal/src/metal_common.hpp', 'engine/rhi/metal/src/metal_surface.mm',
            'tests/mac_dialog_driver.mm', 'tests/mac_window_driver.hpp', 'tests/test_sdl_window.cpp', 'tests/test_imgui_platform.cpp', 'editor/imgui_platform_mac.cpp', 'tests/test_metal_device.cpp', 'tests/test_metal_pipelines.cpp', 'tests/test_metal_resources.cpp')
        # Names that look like one host's, but are shared, build rules, policy or unknown.
        both = @('engine/platform/include/aurore/platform/native_window.hpp', 'engine/platform/src/window_events.cpp',
            'engine/platform/CMakeLists.txt', 'engine/platform/mac/CMakeLists.txt', 'engine/platform/mac/src/notes.txt',
            'engine/platform/mac/src/nested/window.cpp', 'engine/rhi/vulkan/CMakeLists.txt', 'engine/rhi/include/aurore/rhi/device.hpp',
            'engine/rhi/vulkan/include/vulkan_device.hpp', 'engine/rhi/metal/CMakeLists.txt', 'engine/rhi/metal/src/nested/metal_device.cpp',
            'engine/rhi/metal/src/shader.metal', 'tests/test_metal_probe.cpp', 'samples/mac_platform_demo/CMakeLists.txt', 'tests/test_window_events.cpp',
            'tests/test_gpu_render_graph.cpp', 'tests/test_gpu_uploads.cpp', 'tests/gpu_bench.hpp', 'tests/platform_cases.json', 'scripts/bootstrap_mac.sh', 'engine/core/src/clock_win32.cpp',
            'engine/core/src/clock_mac.cpp', 'Engine/platform/src/win32_window.cpp', 'engine/platform/src/WIN32_window.cpp',
            '.github/actions/setup-macos/action.yml', 'docs/setup/bootstrap_mac.cpp', 'other/engine/platform/mac/src/sdl_window.cpp',
            '"engine/platform/mac/src/sdl_window.cpp\n"')
    }
    foreach ($platform in $platformPaths.Keys) { Add-PathFixtures "$platform-path" $platformPaths[$platform] -Platforms $platform }
    $windowsFile = 'engine/platform/src/win32_window.cpp'
    $macFile = 'engine/platform/mac/src/sdl_window.cpp'
    # Files changed together, with the checks that they need.
    $mixtures = @(
        @{ Name = 'mac-with-ledger'; Platforms = 'mac'; Paths = @($macFile, 'tests/test_sdl_window.cpp', 'PROJECT_STATUS.md',
            '.specify/specs/0047-cross-platform/tasks.md', 'docs/architecture/code-map.md') },
        @{ Name = 'metal-with-ledger'; Platforms = 'mac'; Paths = @('engine/rhi/metal/src/metal_queue.cpp', 'tests/test_metal_window.cpp', 'PROJECT_STATUS.md',
            '.specify/specs/0048-metal-backend/tasks.md') },
        @{ Name = 'metal-with-vulkan'; Platforms = 'both'; Paths = @('engine/rhi/metal/src/metal_queue.cpp', 'engine/rhi/vulkan/src/vulkan_device.cpp') },
        @{ Name = 'metal-with-rhi-header'; Platforms = 'both'; Paths = @('engine/rhi/metal/src/metal_queue.cpp', 'engine/rhi/include/aurore/rhi/device.hpp') },
        @{ Name = 'windows-with-ledger'; Platforms = 'windows'; Paths = @($windowsFile, 'PROJECT_STATUS.md', '.specify/specs/0047-cross-platform/tasks.md') },
        @{ Name = 'windows-with-mac'; Platforms = 'both'; Paths = @($windowsFile, $macFile) },
        @{ Name = 'mac-with-shared-header'; Platforms = 'both'; Paths = @($macFile, 'engine/platform/include/aurore/platform/window.hpp') },
        @{ Name = 'mac-with-build-rules'; Platforms = 'both'; Paths = @($macFile, 'engine/platform/CMakeLists.txt') },
        @{ Name = 'mac-with-manifest'; Platforms = 'both'; Paths = @($macFile, 'vcpkg.json') },
        @{ Name = 'mac-with-policy'; Platforms = 'both'; Paths = @($macFile, '.specify/memory/constitution.md') },
        @{ Name = 'mac-with-classifier'; Platforms = 'both'; Paths = @($macFile, 'scripts/ci_change_scope.ps1') },
        @{ Name = 'windows-with-workflow'; Platforms = 'both'; Paths = @($windowsFile, '.github/workflows/ci.yml') },
        @{ Name = 'windows-with-unknown'; Platforms = 'both'; Paths = @($windowsFile, 'unknown.bin') }
    )
    foreach ($mixture in $mixtures) {
        Assert-ScopeFixture $mixture.Name {
            param($root, $base)
            foreach ($path in $mixture.Paths) { Write-FixtureFile $root $path }
            [void](Save-FixtureCommit $root)
        } -Platforms $mixture.Platforms
    }
    foreach ($move in @(
            @{ Name = 'mac-edit'; To = $macFile; Platforms = 'mac' }, @{ Name = 'mac-delete'; To = ''; Platforms = 'mac' },
            @{ Name = 'mac-rename'; To = 'engine/platform/mac/src/sdl_view.cpp'; Platforms = 'mac' },
            @{ Name = 'rename-to-windows'; To = $windowsFile; Platforms = 'both' },
            @{ Name = 'rename-to-shared'; To = 'engine/platform/src/window.cpp'; Platforms = 'both' },
            @{ Name = 'rename-to-documentation'; To = 'docs/window.md'; Platforms = 'mac' })) {
        Assert-ScopeFixture $move.Name {
            param($root, $base)
            if ($move.To -eq $macFile) { Write-FixtureFile $root $macFile "changed`n" }
            else { Remove-Item -LiteralPath (Join-Path $root $macFile) }
            if ($move.To -and $move.To -ne $macFile) { Write-FixtureFile $root $move.To "window`n" }
            [void](Save-FixtureCommit $root)
        } -Seed @{ $macFile = "window`n" } -Platforms $move.Platforms
    }
    foreach ($mode in '100755', '120000') {
        Assert-ScopeFixture "mac-nonregular-$mode" {
            param($root, $base)
            $object = (Invoke-FixtureGit $root @('rev-parse', "HEAD:$macFile")).Trim()
            [void](Invoke-FixtureGit $root @('update-index', '--cacheinfo', $mode, $object, $macFile))
            [void](Invoke-FixtureGit $root @('commit', '--quiet', '-m', 'nonregular tracked source'))
        } -Seed @{ $macFile = "window`n" } -Platforms both
        Assert-ScopeFixture "mac-regular-again-$mode" {
            param($root, $base)
            $object = (Invoke-FixtureGit $root @('rev-parse', "HEAD:$macFile")).Trim()
            [void](Invoke-FixtureGit $root @('update-index', '--cacheinfo', '100644', $object, $macFile))
            [void](Invoke-FixtureGit $root @('commit', '--quiet', '-m', 'regular tracked source'))
        } -Seed @{ $macFile = "window`n" } -SeedModes @{ $macFile = $mode } -Platforms both
    }
    Assert-ScopeFixture 'documentation-edit' {
        param($root, $base)
        Write-FixtureFile $root 'README.md' "changed documentation`n"
        [void](Save-FixtureCommit $root)
    } -Seed @{ 'README.md' = "original`n" } -Scope documentation
    Assert-ScopeFixture 'documentation-delete' {
        param($root, $base)
        Remove-Item -LiteralPath (Join-Path $root 'docs/old.md')
        [void](Save-FixtureCommit $root)
    } -Seed @{ 'docs/old.md' = "old doc`n" } -Scope documentation
    Assert-ScopeFixture 'source-delete' {
        param($root, $base)
        Remove-Item -LiteralPath (Join-Path $root 'engine/old.cpp')
        [void](Save-FixtureCommit $root)
    } -Seed @{ 'engine/old.cpp' = "source`n" }
    Assert-ScopeFixture 'source-to-documentation-rename' {
        param($root, $base)
        [void][System.IO.Directory]::CreateDirectory((Join-Path $root 'docs'))
        [void](Invoke-FixtureGit $root @('mv', 'engine/old.cpp', 'docs/new.md'))
        [void](Save-FixtureCommit $root)
    } -Seed @{ 'engine/old.cpp' = "identical content`n" }
    Assert-ScopeFixture 'documentation-to-documentation-rename' {
        param($root, $base)
        [void](Invoke-FixtureGit $root @('mv', 'docs/old.md', 'docs/new.md'))
        [void](Save-FixtureCommit $root)
    } -Seed @{ 'docs/old.md' = "identical content`n" } -Scope documentation
    Assert-ScopeFixture 'entire-multiple-commit-delta' {
        param($root, $base)
        Write-FixtureFile $root 'engine/first.cpp'
        [void](Save-FixtureCommit $root)
        Write-FixtureFile $root 'docs/last.md'
        [void](Save-FixtureCommit $root)
    }
    Assert-ScopeFixture 'tested-merge-delta' {
        param($root, $base)
        [void](Invoke-FixtureGit $root @('checkout', '--quiet', '-b', 'proposal'))
        Write-FixtureFile $root 'engine/proposed.cpp'
        [void](Save-FixtureCommit $root)
        [void](Invoke-FixtureGit $root @('checkout', '--quiet', 'main'))
        Write-FixtureFile $root 'docs/base-advance.md'
        [void](Save-FixtureCommit $root)
        [void](Invoke-FixtureGit $root @('merge', '--quiet', '--no-ff', 'proposal', '-m', 'tested merge'))
    }
    Assert-ScopeFixture 'submodule-change-with-documentation' {
        param($root, $base)
        # Git's ignore-submodules configuration must not hide a gitlink
        # beside an otherwise eligible documentary change.
        [void](Invoke-FixtureGit $root @('config', 'diff.ignoreSubmodules', 'all'))
        Write-FixtureFile $root 'docs/receipt.md'
        [void](Invoke-FixtureGit $root @('add', '--', 'docs/receipt.md'))
        [void](Invoke-FixtureGit $root @('update-index', '--add', '--cacheinfo', '160000', $base, 'docs/submodule.md'))
        [void](Invoke-FixtureGit $root @('commit', '--quiet', '-m', 'gitlink and receipt'))
    }
    foreach ($mode in @('100755', '120000', '160000')) {
        Assert-ScopeFixture "nonregular-$mode" {
            param($root, $base)
            Write-FixtureFile $root 'docs/input.md' "target`n"
            $object = if ($mode -eq '160000') { $base } else { (Invoke-FixtureGit $root @('hash-object', '-w', '--', 'docs/input.md')).Trim() }
            [void](Invoke-FixtureGit $root @('update-index', '--add', '--cacheinfo', $mode, $object, 'docs/input.md'))
            # Commit the actual indexed mode; adding the worktree again would erase it on Windows.
            [void](Invoke-FixtureGit $root @('commit', '--quiet', '-m', 'nonregular tracked documentation'))
        }
    }
    Assert-ScopeFixture 'removed-executable-documentation' {
        param($root, $base)
        Remove-Item -LiteralPath (Join-Path $root 'docs/input.md')
        [void](Save-FixtureCommit $root)
    } -Seed @{ 'docs/input.md' = "input`n" } -SeedModes @{ 'docs/input.md' = '100755' }
    Assert-ScopeFixture 'empty-comparison' { param($root, $base) }
    Assert-ScopeFixture 'manual-full-without-delta' { param($root, $base) } -Manual
    Assert-ScopeFixture 'invalid-base-ref' { param($root, $base) } -BaseOverride missing-base -ExitCode 1
    Assert-ScopeFixture 'invalid-tested-ref' { param($root, $base) } -TestedOverride missing-tested -ExitCode 1
    Assert-ScopeFixture 'empty-base-input' { param($root, $base) } -EmptyBase -ExitCode 1
    Assert-ScopeFixture 'empty-tested-input' { param($root, $base) } -EmptyTested -ExitCode 1
    Assert-ScopeFixture 'invalid-manual-ref' { param($root, $base) } -Manual -TestedOverride missing-tested -ExitCode 1
    $entry = ":100644 100644 $('1' * 40) $('2' * 40)"
    Assert-MalformedDelta 'text' 'not a delta'
    Assert-MalformedDelta 'truncated' "$entry M`0docs/a.md"
    Assert-MalformedDelta 'missing-path' "$entry M`0"
    Assert-MalformedDelta 'empty-path' "$entry M`0`0"
    Assert-MalformedDelta 'unmerged' "$entry U`0docs/a.md`0"
    Assert-MalformedDelta 'rename-entry' "$entry R100`0docs/a.md`0docs/b.md`0"
    Assert-RepositoryPlatforms @{ windows = $platformPaths.windows; mac = $platformPaths.mac }
    foreach ($result in Invoke-ScopeFixtures) {
        if ($result.Problem) { $failures.Add("$($result.Name): $($result.Problem)") } else { $passed++; Write-Output "PASS: $($result.Name)" }
    }
    if ($failures.Count -gt 0) {
        foreach ($failure in $failures) { Write-Error -ErrorAction Continue $failure }
        throw "$($failures.Count) CI scope fixture(s) failed; $passed passed."
    }
    Write-Output "CI scope fixtures passed: $passed"
} catch {
    Write-Error -ErrorAction Continue $_
    $exitCode = 1
} finally {
    if (Test-Path -LiteralPath $fixtureRoot) { Remove-Item -LiteralPath $fixtureRoot -Recurse -Force }
}
exit $exitCode
