#Requires -Version 7.2
[CmdletBinding()]
param()

# Consumer-visible scenarios use real commits, trees and native Git, never mocks.
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$classifier = Join-Path $PSScriptRoot 'ci_change_scope.ps1'
$pwsh = Join-Path $PSHOME $(if ($IsWindows) { 'pwsh.exe' } else { 'pwsh' })
$fixtureRoot = Join-Path ([System.IO.Path]::GetTempPath()) ('aurore-ci-scope-' + [guid]::NewGuid().ToString('N'))
$failures = [System.Collections.Generic.List[string]]::new()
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
    [hashtable]$Seed = @{}, [hashtable]$SeedModes = @{}, [int]$ExitCode = 0, [string]$BaseOverride,
    [string]$TestedOverride, [switch]$EmptyBase, [switch]$EmptyTested,
    [switch]$Manual
) {
    try {
        $root = Join-Path $fixtureRoot $Name
        [void][System.IO.Directory]::CreateDirectory($root)
        [void](Invoke-FixtureGit $root @('init', '--quiet', '--initial-branch=main'))
        [void](Invoke-FixtureGit $root @('config', 'user.name', 'CI scope fixture'))
        [void](Invoke-FixtureGit $root @('config', 'user.email', 'ci-scope-fixture@example.invalid'))
        [void](Invoke-FixtureGit $root @('config', 'commit.gpgsign', 'false'))
        [void](Invoke-FixtureGit $root @('config', 'core.autocrlf', 'false'))
        [void](Invoke-FixtureGit $root @('config', 'core.hooksPath', (Join-Path $root 'disabled-hooks')))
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
        $arguments = @('-NoProfile', '-NonInteractive', '-File', $classifier, '-Root', $root, '-TestedRef', $testedRef)
        if ($Manual) { $arguments += '-Full' } else { $arguments += @('-BaseRef', $baseRef) }
        $output = @(& $pwsh @arguments 2>&1)
        $actualExit = $LASTEXITCODE
        if ($actualExit -ne $ExitCode) { throw "exit $actualExit, expected $ExitCode; $($output -join ' ')" }
        $result = ($output -join "`n") | ConvertFrom-Json
        if ($ExitCode -ne 0) {
            if ($result.valid -or $result.scope -cne 'invalid' -or -not $result.fullRequired) {
                throw 'Invalid input did not fail closed.'
            }
        } else {
            if (-not $result.valid -or $result.scope -cne $Scope -or $result.fullRequired -ne ($Scope -eq 'full')) {
                throw "Unexpected classification: $($output -join ' ')"
            }
        }
        $script:passed++
        Write-Output "PASS: $Name"
    } catch {
        $script:failures.Add("${Name}: $($_.Exception.Message)")
    }
}

$exitCode = 0
try {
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
        'docs/performance/renderdoc/scene_demo_hierarchy_screenshot.png'
    )
    for ($index = 0; $index -lt $documentationPaths.Count; $index++) {
        $documentationPath = $documentationPaths[$index]
        Assert-ScopeFixture "documentation-$index" {
            param($root, $base)
            Write-FixtureFile $root $documentationPath
            [void](Save-FixtureCommit $root)
        } -Scope documentation
    }
    $fullPaths = @(
        'engine/core/source.cpp', 'tests/core/test.cpp', 'CMakeLists.txt', 'CMakePresets.json',
        'cmake/options.cmake', 'vcpkg.json', 'vcpkg-configuration.json',
        '.github/workflows/ci.yml', 'scripts/check.ps1', 'AGENTS.md',
        '.agents/protocols/next.md', '.claude/commands/next.md', '.claude/agents/vulkan.md', '.claude/settings.json', '.specify/memory/constitution.md',
        '.specify/templates/task-template.md', 'docs/AGENTS.md',
        'docs/agents.md',
        '.clang-tidy', 'unknown.md', 'docs/config.json',
        '.specify/specs/0017-ci-task-delivery/arbitrary.zip',
        'docs/performance/renderdoc/run.ps1', 'docs/performance/renderdoc/arbitrary.zip'
    )
    for ($index = 0; $index -lt $fullPaths.Count; $index++) {
        $candidatePath = $fullPaths[$index]
        Assert-ScopeFixture "full-path-$index" {
            param($root, $base)
            Write-FixtureFile $root $candidatePath
            [void](Save-FixtureCommit $root)
        }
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
