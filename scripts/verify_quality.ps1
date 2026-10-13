#Requires -Version 7.2
<#
.SYNOPSIS
    Checks project formatting or runs clang-tidy against a Ninja clang-cl database.
.DESCRIPTION
    Run Tidy from an x64 Visual Studio developer shell after configuring and
    building clang-analysis. This script never fixes files or suppresses findings.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [ValidateSet('Format', 'Tidy')]
    [string]$Check,
    [string]$BuildDirectory = 'build/clang-analysis'
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$repoRoot = Split-Path $PSScriptRoot -Parent
$sourceRoots = @('engine', 'editor', 'runtime', 'game', 'tests', 'samples', 'benchmarks')
$failures = 0

if ($Check -eq 'Format') {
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
            $file
        }
    } | Sort-Object -Unique)
    if ($files.Count -eq 0) { throw 'No project translation units found in compile_commands.json.' }
    foreach ($file in $files) {
        Write-Host "clang-tidy: $file"
        & $tool "-p=$BuildDirectory" "--config-file=$repoRoot/.clang-tidy" $file
        $exitCode = $LASTEXITCODE
        if ($exitCode -ne 0) {
            $failures++
            Write-Host "clang-tidy failed ($exitCode): $file"
        }
    }
}

if ($failures -gt 0) { throw "$Check failed for $failures project file(s). See diagnostics above." }
Write-Host "$Check passed for $($files.Count) project file(s)."
