#Requires -Version 7.2
<#
.SYNOPSIS
    Fixtures for the clang-tidy result cache and parts of verify_quality.ps1.
.DESCRIPTION
    Runs the real script on a small project with stub clang-tidy and ninja
    commands, and checks which units reach clang-tidy. Needs no compiler.
#>
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false

$root = Join-Path ([IO.Path]::GetTempPath()) "aurore-tidy-fixture-$PID"
$passed = 0
$failed = 0
$savedPath = $env:PATH
function Write-Fixture([string]$Path, [string]$Text) {
    $full = Join-Path $root $Path
    New-Item -ItemType Directory -Force -Path (Split-Path $full -Parent) | Out-Null
    [IO.File]::WriteAllText($full, $Text)
}
function Invoke-Tidy([string[]]$Arguments) {
    $log = Join-Path $root 'calls.log'
    if (Test-Path $log) { Remove-Item $log }
    $output = @(& pwsh -NoProfile -File (Join-Path $root 'scripts/verify_quality.ps1') -Check Tidy -BuildDirectory build -Jobs 1 @Arguments 2>&1)
    $code = $LASTEXITCODE
    $units = @(if (Test-Path $log) { Get-Content $log | ForEach-Object { [IO.Path]::GetFileName($_.Trim()) } | Sort-Object })
    [pscustomobject]@{ Code = $code; Units = $units -join ','; Output = $output -join "`n" }
}
function Assert-Run([string]$Name, $Run, [string]$Units, [int]$Code = 0) {
    if ($Run.Units -ceq $Units -and $Run.Code -eq $Code) { $script:passed++; Write-Host "PASS: $Name"; return }
    $script:failed++
    Write-Host "FAIL: $Name - expected [$Units] exit $Code, got [$($Run.Units)] exit $($Run.Code)`n$($Run.Output)"
}

try {
    New-Item -ItemType Directory -Force -Path (Join-Path $root 'scripts'), (Join-Path $root 'build'), (Join-Path $root 'bin') | Out-Null
    Copy-Item (Join-Path $PSScriptRoot 'verify_quality.ps1'), (Join-Path $PSScriptRoot 'path_platform.ps1') (Join-Path $root 'scripts')
    Write-Fixture '.clang-tidy' 'Checks: a'
    Write-Fixture 'tests/.clang-tidy' 'Checks: b'
    Write-Fixture 'engine/shared.hpp' 'int shared;'
    $names = @('a', 'b', 'c', 'd', 'e')
    foreach ($name in $names) { Write-Fixture "engine/$name.cpp" "int $name;" }
    $compiler, $otherCompiler = if ($IsWindows) { 'clang-cl', 'cl' } else { 'clang++', 'g++' }
    function Write-Database([string]$Flag, [string]$Compiler = $compiler) {
        $entries = @($names | ForEach-Object {
            @{ directory = (Join-Path $root 'build'); file = (Join-Path $root "engine/$_.cpp"); output = "$_.obj"; command = "$Compiler $Flag -c $_.cpp" } })
        Write-Fixture 'build/compile_commands.json' (ConvertTo-Json $entries)
    }
    Write-Database '/O2'
    # a and b read the shared header; the headers of d and e are unknown: d has no entry and e an
    # empty one, as after an sccache hit in direct mode.
    $deps = "a.obj: #deps 2, deps mtime 1 (VALID)`n    ../engine/a.cpp`n    ../engine/shared.hpp`n`n" +
        "b.obj: #deps 2, deps mtime 1 (VALID)`n    ../engine/b.cpp`n    ../engine/shared.hpp`n`n" +
        "c.obj: #deps 1, deps mtime 1 (VALID)`n    ../engine/c.cpp`n`ne.obj: #deps 0, deps mtime 1 (VALID)`n"
    Write-Fixture 'deps.txt' $deps
    # The stubs: clang-tidy logs its unit and fails when the unit contains BAD.
    # The unit is the last argument: cmd splits -p=<folder> at the equals sign when it has no space.
    if ($IsWindows) {
        Write-Fixture 'bin/ninja.cmd' "@type `"$root\deps.txt`"`r`n"
        Write-Fixture 'bin/clang-tidy.cmd' ("@if `"%1`"==`"--version`" (type `"$root\version.txt`" & exit /b 0)`r`n" +
            "@for %%a in (%*) do @set `"unit=%%~a`"`r`n" +
            "@echo %unit%>> `"$root\calls.log`"`r`n@findstr /c:BAD `"%unit%`" >nul && exit /b 1`r`n@exit /b 0`r`n")
    } else {
        Write-Fixture 'bin/ninja' "#!/bin/sh`ncat '$root/deps.txt'`n"
        Write-Fixture 'bin/clang-tidy' ("#!/bin/sh`nif [ `"`$1`" = --version ]; then cat '$root/version.txt'; exit 0; fi`n" +
            "echo `"`$2`" >> '$root/calls.log'`nif grep -q BAD `"`$2`"; then exit 1; fi`n")
        chmod +x (Join-Path $root 'bin/ninja') (Join-Path $root 'bin/clang-tidy')
    }
    Write-Fixture 'version.txt' "LLVM version 1.0.0`n  Host CPU: one`n"
    $env:PATH = (Join-Path $root 'bin') + [IO.Path]::PathSeparator + $env:PATH
    if ($IsWindows) { $env:VSCMD_ARG_TGT_ARCH = 'x64'; $env:INCLUDE = 'x'; $env:LIB = 'x' }
    $cache = @('-ResultCacheDirectory', (Join-Path $root 'results'))

    Assert-Run 'without-cache-everything-runs' (Invoke-Tidy @()) 'a.cpp,b.cpp,c.cpp,d.cpp,e.cpp'
    Assert-Run 'empty-cache-everything-runs' (Invoke-Tidy $cache) 'a.cpp,b.cpp,c.cpp,d.cpp,e.cpp'
    Assert-Run 'same-inputs-are-skipped-unless-unknown' (Invoke-Tidy $cache) 'd.cpp,e.cpp'
    Assert-Run 'ignore-cached-results' (Invoke-Tidy ($cache + '-IgnoreCachedResults')) 'a.cpp,b.cpp,c.cpp,d.cpp,e.cpp'
    Write-Fixture 'version.txt' "LLVM version 1.0.0`n  Host CPU: two`n"
    Assert-Run 'another-processor-keeps-results' (Invoke-Tidy $cache) 'd.cpp,e.cpp'
    Write-Fixture 'engine/shared.hpp' 'long shared;'
    Assert-Run 'header-change-runs-its-readers' (Invoke-Tidy $cache) 'a.cpp,b.cpp,d.cpp,e.cpp'
    Write-Fixture 'engine/c.cpp' 'BAD'
    Assert-Run 'failure-is-reported' (Invoke-Tidy $cache) 'c.cpp,d.cpp,e.cpp' 1
    Assert-Run 'failure-is-not-kept' (Invoke-Tidy $cache) 'c.cpp,d.cpp,e.cpp' 1
    Write-Fixture 'engine/c.cpp' 'int c;'
    Assert-Run 'restored-source-reuses-its-result' (Invoke-Tidy $cache) 'd.cpp,e.cpp'
    Write-Fixture 'tests/.clang-tidy' 'Checks: c'
    Assert-Run 'configuration-change-runs-everything' (Invoke-Tidy $cache) 'a.cpp,b.cpp,c.cpp,d.cpp,e.cpp'
    Write-Database '/Od'
    Assert-Run 'command-change-runs-everything' (Invoke-Tidy $cache) 'a.cpp,b.cpp,c.cpp,d.cpp,e.cpp'
    Write-Database '/Od' $otherCompiler
    Assert-Run 'another-compiler-is-refused' (Invoke-Tidy $cache) '' 1
    Write-Database '/Od'
    Write-Fixture 'version.txt' "LLVM version 2.0.0`n"
    Assert-Run 'tool-change-runs-everything' (Invoke-Tidy $cache) 'a.cpp,b.cpp,c.cpp,d.cpp,e.cpp'
    Write-Fixture 'changed.txt' "engine/shared.hpp`n"
    Assert-Run 'changed-header-selects-its-readers' (Invoke-Tidy @('-ChangedPathsFile', (Join-Path $root 'changed.txt'))) 'a.cpp,b.cpp,d.cpp,e.cpp'
    Write-Fixture 'changed.txt' "engine/c.cpp`n"
    Assert-Run 'changed-source-selects-itself' (Invoke-Tidy @('-ChangedPathsFile', (Join-Path $root 'changed.txt'))) 'c.cpp'
    # Before the build: no database or tool is necessary, and only paths that select nothing answer 3.
    $database = Join-Path $root 'build/compile_commands.json'
    Move-Item $database "$database.away"
    foreach ($case in @(
            @{ Paths = 'docs/a.md', 'tests/golden/a.png', 'shaders/a.slang', 'scripts/deliver.ps1'; Code = 3 },
            @{ Paths = 'docs/a.md', 'engine/c.cpp'; Code = 0 }, @{ Paths = , 'engine/shared.hpp'; Code = 0 },
            @{ Paths = , 'engine/platform/mac/src/f.mm'; Code = 0 }, @{ Paths = , 'engine/CMakeLists.txt'; Code = 0 },
            @{ Paths = , 'tests/.clang-tidy'; Code = 0 }, @{ Paths = , '.github/workflows/ci.yml'; Code = 0 })) {
        Write-Fixture 'changed.txt' ($case.Paths -join "`n")
        Assert-Run "preflight-$($case.Code)-$($case.Paths[-1])" (Invoke-Tidy @('-Preflight', '-ChangedPathsFile', (Join-Path $root 'changed.txt'))) '' $case.Code
    }
    Assert-Run 'preflight-needs-the-changed-paths' (Invoke-Tidy @('-Preflight')) '' 1
    Move-Item "$database.away" $database
    # A finding that a header causes fails again on the next run, whatever the compiler cache answers.
    Write-Fixture 'engine/e.cpp' 'BAD'
    Write-Fixture 'changed.txt' "engine/shared.hpp`n"
    foreach ($attempt in 1, 2) {
        Assert-Run "unknown-headers-never-hide-a-failure-$attempt" (Invoke-Tidy ($cache + '-ChangedPathsFile', (Join-Path $root 'changed.txt'))) 'd.cpp,e.cpp' 1
    }
    Write-Fixture 'engine/e.cpp' 'int e;'
    $parts = @(1..3 | ForEach-Object { (Invoke-Tidy @('-Shard', "$_/3")).Units -split ',' } | Where-Object { $_ } | Sort-Object) -join ','
    Assert-Run 'parts-cover-each-unit-once' ([pscustomobject]@{ Units = $parts; Code = 0; Output = '' }) 'a.cpp,b.cpp,c.cpp,d.cpp,e.cpp'
    # The units that Windows does not cover: f is for the Mac alone, and c takes another branch there.
    $portable = $names
    $names = $portable + 'platform/mac/src/f'
    Write-Fixture 'engine/platform/mac/src/f.cpp' 'int f;'
    Write-Fixture 'engine/c.cpp' "#if defined(_WIN32)`nint c;`n#endif"
    Write-Fixture 'engine/d.cpp' "// __APPLE__ in a comment`nint d;"
    Write-Database '/Od'
    Assert-Run 'only-units-windows-does-not-cover' (Invoke-Tidy @('-SkipWindowsUnits')) 'c.cpp,f.cpp'
    Write-Fixture 'changed.txt' "engine/a.cpp`nengine/c.cpp`n"
    $changedOnly = @('-SkipWindowsUnits', '-ChangedPathsFile', (Join-Path $root 'changed.txt'))
    Assert-Run 'only-the-changed-ones' (Invoke-Tidy ($cache + $changedOnly)) 'c.cpp'
    Write-Fixture 'changed.txt' "engine/a.cpp`n"
    Assert-Run 'nothing-left-passes' (Invoke-Tidy ($cache + $changedOnly)) ''
    Write-Fixture 'changed.txt' "engine/CMakeLists.txt`n"
    Assert-Run 'a-build-change-adds-no-windows-unit' (Invoke-Tidy $changedOnly) 'c.cpp,f.cpp'
    Write-Fixture 'engine/platform/mac/src/f.cpp' 'BAD'
    Assert-Run 'a-mac-failure-is-reported' (Invoke-Tidy @('-SkipWindowsUnits')) 'c.cpp,f.cpp' 1
    $names = $portable
    Write-Fixture 'engine/c.cpp' 'int c;'
    Write-Database '/Od'
    if ($IsMacOS) {
        # CMake records the accent of a folder as one character, and macOS can return it as two.
        $recorded = Join-Path $root "projet `u{E9}t`u{E9}"
        New-Item -ItemType Directory -Force -Path $recorded | Out-Null
        foreach ($name in 'scripts', 'engine', 'build') { Copy-Item -Recurse -LiteralPath (Join-Path $root $name) $recorded }
        $database = (Get-Content -Raw (Join-Path $root 'build/compile_commands.json') | ConvertFrom-Json)
        foreach ($entry in $database) {
            $entry.directory = Join-Path $recorded 'build'
            $entry.file = Join-Path $recorded "engine/$([IO.Path]::GetFileName($entry.file))"
        }
        [IO.File]::WriteAllText((Join-Path $recorded 'build/compile_commands.json'), (ConvertTo-Json $database))
        Write-Fixture 'changed.txt' "engine/shared.hpp`n"
        foreach ($case in @(
                @{ Name = 'accented-folder'; Home = $recorded; Units = 'a.cpp,b.cpp,d.cpp,e.cpp'; Code = 0 },
                @{ Name = 'another-source-folder-is-refused'; Home = $root; Units = ''; Code = 1 })) {
            [IO.File]::WriteAllText((Join-Path $recorded 'build/CMakeCache.txt'), "CMAKE_HOME_DIRECTORY:INTERNAL=$($case.Home)`n")
            $log = Join-Path $root 'calls.log'
            if (Test-Path $log) { Remove-Item $log }
            $script = Join-Path $recorded.Normalize([Text.NormalizationForm]::FormD) 'scripts/verify_quality.ps1'
            $output = @(& pwsh -NoProfile -File $script -Check Tidy -BuildDirectory build -Jobs 1 -ChangedPathsFile (Join-Path $root 'changed.txt') 2>&1)
            $code = $LASTEXITCODE
            $units = @(if (Test-Path $log) { Get-Content $log | ForEach-Object { [IO.Path]::GetFileName($_.Trim()) } | Sort-Object }) -join ','
            Assert-Run $case.Name ([pscustomobject]@{ Units = $units; Code = $code; Output = $output -join "`n" }) $case.Units $case.Code
        }
    }
    # One LLVM formats and analyzes on both hosts, so the two pins change together.
    $pins = @(@('.github/actions/setup-windows/install.ps1', "(?m)^\`$llvmVersion = '([0-9.]+)'"), @('scripts/bootstrap_mac.sh', '(?m)^llvm_version=([0-9.]+)') |
        ForEach-Object { [regex]::Match((Get-Content -Raw -LiteralPath (Join-Path $PSScriptRoot "../$($_[0])")), $_[1]).Groups[1].Value })
    if ($pins[0] -and $pins[0] -ceq $pins[1]) { $passed++; Write-Host 'PASS: both-hosts-pin-one-llvm' }
    else { $failed++; Write-Host "FAIL: both-hosts-pin-one-llvm - Windows [$($pins[0])], macOS [$($pins[1])]" }
} finally {
    $env:PATH = $savedPath
    if (Test-Path $root) { Remove-Item -Recurse -Force $root }
}
Write-Host "Verify-quality fixtures: $passed passed, $failed failed"
if ($failed -gt 0) { exit 1 }
