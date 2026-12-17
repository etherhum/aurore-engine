#Requires -Version 7.2
<#
.SYNOPSIS
    Rejects path-to-text conversions through the Windows code page in product code.
.DESCRIPTION
    std::filesystem::path::string() and generic_string() convert through the active code page on
    Windows and throw or lose characters for a name outside it (KI-0023). Product code converts
    with aurore::core::to_utf8, to_generic_utf8 and path_from_utf8 instead (ADR-0042 Decision 7).
    Scans engine, editor, tools, runtime, game and samples; tests may use ASCII scratch paths.
    Run by verify_quality.ps1 -Check Format, so the CI format job enforces it.
#>
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path $PSScriptRoot -Parent
$roots = @('engine', 'editor', 'tools', 'runtime', 'game', 'samples') |
    ForEach-Object { Join-Path $repoRoot $_ } | Where-Object { Test-Path -LiteralPath $_ -PathType Container }
$files = @(Get-ChildItem -LiteralPath $roots -Recurse -File |
    Where-Object { $_.Extension -in @('.cpp', '.hpp', '.h', '.cc', '.cxx', '.hh', '.hxx') })
$hits = @($files | Select-String -Pattern '\.(generic_)?string\(\)' -CaseSensitive)
foreach ($hit in $hits) {
    $relative = [IO.Path]::GetRelativePath($repoRoot, $hit.Path)
    Write-Host "${relative}:$($hit.LineNumber): path text through the code page; use core::to_utf8 / to_generic_utf8: $($hit.Line.Trim())"
}
if ($hits.Count -gt 0) { throw "Path-string check failed: $($hits.Count) call(s) of .string() or .generic_string()." }
Write-Host "Path-string check passed for $($files.Count) product file(s)."
