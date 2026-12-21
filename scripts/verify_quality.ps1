#Requires -Version 7.2
<#
.SYNOPSIS
    Checks project formatting (and path-string conversions, check_path_strings.ps1) or runs
    clang-tidy against a Ninja clang-cl database.
.DESCRIPTION
    Run Tidy from an x64 Visual Studio developer shell after configuring and
    building clang-analysis. This script never fixes files or suppresses findings.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [ValidateSet('Format', 'Tidy')]
    [string]$Check,
    [string]$BuildDirectory = 'build/clang-analysis',
    # Concurrent clang-tidy processes. Each translation unit is independent;
    # output is buffered per file and printed in sorted file order.
    [ValidateRange(1, 256)]
    [int]$Jobs = [Environment]::ProcessorCount,
    # Tidy only: a file of repository-relative changed paths (one per line, as
    # `git diff --name-only` prints them). Analyzes the changed translation
    # units plus every unit whose recorded Ninja dependencies include a changed
    # header; a changed tool/build configuration still analyzes everything.
    # Omit it for a full analysis.
    [string]$ChangedPathsFile
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$repoRoot = Split-Path $PSScriptRoot -Parent
$sourceRoots = @('engine', 'editor', 'tools', 'runtime', 'game', 'tests', 'samples', 'benchmarks')
$failures = 0

if ($Check -eq 'Format') {
    # Paths meet text only through the UTF-8 helpers (ADR-0042 Decision 7).
    & (Join-Path $PSScriptRoot 'check_path_strings.ps1')
    $tool = (Get-Command clang-format -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
    $paths = @($sourceRoots | ForEach-Object { Join-Path $repoRoot $_ } | Where-Object { Test-Path $_ -PathType Container })
    $files = @(Get-ChildItem -LiteralPath $paths -Recurse -File |
        Where-Object { $_.Extension -in @('.cpp', '.hpp', '.h', '.cc', '.cxx', '.hh', '.hxx') } |
        Sort-Object FullName)
    if ($files.Count -eq 0) { throw 'No project C++ files found for clang-format.' }
    foreach ($file in $files) {
        Write-Host "clang-format: $($file.FullName)"
        & $tool --dry-run --Werror $file.FullName
        $exitCode = $LASTEXITCODE
        if ($exitCode -ne 0) {
            $failures++
            Write-Host "clang-format failed ($exitCode): $($file.FullName)"
        }
    }
} else {
    if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64' -or -not $env:INCLUDE -or -not $env:LIB) {
        throw 'clang-tidy requires the x64 Visual Studio developer environment (INCLUDE and LIB).'
    }
    $tool = (Get-Command clang-tidy -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
    if (-not [IO.Path]::IsPathRooted($BuildDirectory)) { $BuildDirectory = Join-Path $repoRoot $BuildDirectory }
    $BuildDirectory = (Resolve-Path -LiteralPath $BuildDirectory).Path
    $database = Join-Path $BuildDirectory 'compile_commands.json'
    $entries = @(Get-Content -LiteralPath $database -Raw | ConvertFrom-Json)
    $ownedPaths = @($sourceRoots | ForEach-Object { [IO.Path]::GetFullPath((Join-Path $repoRoot $_)) + [IO.Path]::DirectorySeparatorChar })
    $sourceByObject = @{}
    $files = @($entries | ForEach-Object {
        $file = $_.file
        if (-not [IO.Path]::IsPathRooted($file)) { $file = Join-Path $_.directory $file }
        $file = [IO.Path]::GetFullPath($file)
        $owned = $false
        foreach ($prefix in $ownedPaths) {
            if ($file.StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase)) { $owned = $true; break }
        }
        if ($owned) {
            $command = if ($_.command) { $_.command } else { $_.arguments -join ' ' }
            if ($command -notmatch 'clang-cl(?:\.exe)?(?:"|\s)') {
                throw "Expected a clang-cl compilation database: $file"
            }
            if ($_.output) {
                $object = if ([IO.Path]::IsPathRooted($_.output)) { $_.output } else { Join-Path $_.directory $_.output }
                $sourceByObject[[IO.Path]::GetFullPath($object).ToLowerInvariant()] = $file
            }
            $file
        }
    } | Sort-Object -Unique)
    if ($files.Count -eq 0) { throw 'No project translation units found in compile_commands.json.' }

    if ($ChangedPathsFile) {
        $changed = @(Get-Content -LiteralPath $ChangedPathsFile | ForEach-Object { $_.Trim() -replace '\\', '/' } | Where-Object { $_ })
        $fullTrigger = '(?:^|/)\.clang-tidy$|(?:^|/)CMakeLists\.txt$|\.cmake$|^CMakePresets\.json$|^vcpkg(?:-configuration)?\.json$|^vcpkg-overlays/|^scripts/verify_quality\.ps1$|^\.github/(?:workflows|actions)/'
        $triggers = @($changed | Where-Object { $_ -match $fullTrigger })
        if ($triggers.Count -gt 0) {
            Write-Host "clang-tidy: full analysis, configuration changed: $($triggers -join ', ')"
        } else {
            $changedFull = @{}
            foreach ($path in $changed) { $changedFull[[IO.Path]::GetFullPath((Join-Path $repoRoot $path)).ToLowerInvariant()] = $true }
            $selected = @{}
            foreach ($file in $files) { if ($changedFull.ContainsKey($file.ToLowerInvariant())) { $selected[$file] = 'changed' } }
            $headers = @($changed | Where-Object { $_ -match '\.(?:h|hh|hpp|hxx|inl|ipp)$' })
            if ($headers.Count -gt 0) {
                if ($sourceByObject.Count -eq 0) { throw 'compile_commands.json has no "output" fields; cannot map header dependencies.' }
                $ninja = (Get-Command ninja -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
                $deps = @(& $ninja -C $BuildDirectory -t deps)
                if ($LASTEXITCODE -ne 0) { throw "ninja -t deps failed: $LASTEXITCODE" }
                function Get-BuildPathKey([string]$Path) {
                    $full = if ([IO.Path]::IsPathRooted($Path)) { $Path } else { Join-Path $BuildDirectory $Path }
                    return [IO.Path]::GetFullPath($full).ToLowerInvariant()
                }
                $currentSource = $null
                foreach ($line in $deps) {
                    if ($line -match '^(\S.*?): #deps ') {
                        $currentSource = $sourceByObject[(Get-BuildPathKey $Matches[1])]
                    } elseif ($currentSource -and $line -match '^\s+(\S.*)$') {
                        $dep = Get-BuildPathKey $Matches[1].Trim()
                        if ($changedFull.ContainsKey($dep) -and -not $selected.ContainsKey($currentSource)) { $selected[$currentSource] = 'includes a changed header' }
                    }
                }
            }
            $files = @($selected.Keys | Sort-Object)
            Write-Host "clang-tidy: changed-file analysis, $($changed.Count) changed path(s), $($headers.Count) header(s), $($files.Count) translation unit(s) selected"
            if ($files.Count -eq 0) {
                Write-Host 'Tidy: no changed project translation unit or included header; nothing to analyze.'
                exit 0
            }
        }
    }
    Write-Host "clang-tidy: $($files.Count) translation unit(s), $Jobs parallel job(s)"
    $results = $files | ForEach-Object -ThrottleLimit $Jobs -Parallel {
        $output = & $using:tool "-p=$using:BuildDirectory" $_ 2>&1
        [pscustomobject]@{ File = $_; ExitCode = $LASTEXITCODE; Output = @($output | ForEach-Object { "$_" }) }
    }
    foreach ($result in @($results | Sort-Object File)) {
        Write-Host "clang-tidy: $($result.File)"
        foreach ($line in $result.Output) { Write-Host $line }
        if ($result.ExitCode -ne 0) {
            $failures++
            Write-Host "clang-tidy failed ($($result.ExitCode)): $($result.File)"
        }
    }
}

if ($failures -gt 0) { throw "$Check failed for $failures project file(s). See diagnostics above." }
Write-Host "$Check passed for $($files.Count) project file(s)."
