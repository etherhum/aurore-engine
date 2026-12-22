#Requires -Version 7.2
<#
.SYNOPSIS
    Fixtures for compare_inventories.ps1: which differences between the hosts it accepts and rejects.
.DESCRIPTION
    Runs the real script on made-up inventories and test files. Needs no build.
#>
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false

$root = Join-Path ([IO.Path]::GetTempPath()) "aurore-inventory-fixture-$PID"
$passed = 0
$failed = 0
function New-Case([string]$Name, [string]$Source, [string]$Target = 'cpu', [string]$Labels = 'core', [string]$Kind = 'ctest') {
    [pscustomobject]@{ Kind = $Kind; Name = $Name; Labels = $Labels; Target = $Target; Source = $Source }
}
# One case both hosts run, and one of each host alone in a file they share or not.
$common = New-Case 'adds; "quoted"' 'test_common.cpp'
$pipe = New-Case 'pipe' 'test_pipe.cpp'
$gpu = New-Case 'draws' 'test_pipe.cpp' 'cpu' '[.][gpu]' 'hidden'
$quality = New-Case 'quality' 'test_common.cpp'
$reasons = @(
    @{ host = 'windows'; source = 'test_pipe.cpp'; reason = 'r'; check = 'c' }
    @{ host = 'mac'; source = 'test_common.cpp'; cases = @('quality'); reason = 'r'; check = 'c' })

# An empty -Rejection means that the script must accept.
function Assert-Comparison([string]$Name, [object[]]$Windows, [object[]]$Mac, [string]$Rejection, [object[]]$Entries = $reasons,
    [string[]]$Files = @('test_common.cpp', 'test_pipe.cpp')) {
    if (Test-Path $root) { Remove-Item -Recurse -Force $root }
    New-Item -ItemType Directory -Path (Join-Path $root 'tests') | Out-Null
    foreach ($file in $Files) { New-Item -ItemType File -Path (Join-Path $root "tests/$file") | Out-Null }
    ConvertTo-Json -Depth 4 -InputObject $Entries | Set-Content -LiteralPath (Join-Path $root 'tests/platform_cases.json')
    $Windows | Export-Csv -LiteralPath (Join-Path $root 'windows.csv')
    $Mac | Export-Csv -LiteralPath (Join-Path $root 'mac.csv')
    $output = @(& pwsh -NoProfile -File (Join-Path $PSScriptRoot 'compare_inventories.ps1') -Windows (Join-Path $root 'windows.csv') `
            -Mac (Join-Path $root 'mac.csv') -Tests (Join-Path $root 'tests') 2>&1) -join "`n"
    $code = $LASTEXITCODE
    $accepted = if ($Rejection) { $code -ne 0 -and $output.Contains($Rejection) } else { $code -eq 0 }
    if ($accepted) { $script:passed++; Write-Host "PASS: $Name"; return }
    $script:failed++
    Write-Host "FAIL: $Name - expected [$Rejection], got exit $code`n$output"
}

try {
    Assert-Comparison 'explained-differences' @($common, $pipe, $gpu) @($common, $quality) ''
    Assert-Comparison 'portable-case-omitted-on-mac' @($common, (New-Case 'other' 'test_common.cpp'), $pipe) @($common, $quality) `
        'Only on windows, without a reason in platform_cases.json: ctest | other'
    Assert-Comparison 'portable-case-omitted-on-windows' @($common, $pipe) @($common, $quality, (New-Case 'other' 'test_common.cpp')) `
        'Only on mac, without a reason in platform_cases.json: ctest | other'
    Assert-Comparison 'hidden-case-omitted' @($common, $pipe, (New-Case 'generator' 'test_common.cpp' 'cpu' '[.]' 'hidden')) @($common, $quality) `
        'hidden | generator'
    Assert-Comparison 'reason-of-the-other-host' @($common, $pipe, $quality) @($common) 'Only on windows, without a reason'
    Assert-Comparison 'empty-inventory' @($common, $pipe) @() 'Empty mac inventory'
    Assert-Comparison 'two-cases-with-one-name' @($common, $pipe, $pipe) @($common, $quality) 'Two windows cases with one name: ctest | pipe'
    Assert-Comparison 'test-file-not-built' @($common, $pipe) @($common, $quality) 'No case of test_forgotten.cpp' `
        -Files 'test_common.cpp', 'test_pipe.cpp', 'test_forgotten.cpp'
    Assert-Comparison 'stale-file-entry' @($common) @($common, $quality) 'Stale platform_cases.json entry: windows test_pipe.cpp' -Files 'test_common.cpp'
    Assert-Comparison 'stale-case-entry' @($common, $pipe) @($common) 'Stale platform_cases.json entry: mac test_common.cpp quality'
    Assert-Comparison 'other-labels' @($common, $pipe) @((New-Case $common.Name 'test_common.cpp' 'cpu' 'editor'), $quality) 'Different target or labels'
    Assert-Comparison 'other-target' @($common, $pipe) @((New-Case $common.Name 'test_common.cpp' 'gpu'), $quality) 'Different target or labels'
    Assert-Comparison 'entry-without-reason' @($common, $pipe) @($common, $quality) 'has no reason' `
        -Entries @(@{ host = 'windows'; source = 'test_pipe.cpp'; reason = ''; check = 'c' })
    Assert-Comparison 'unknown-host' @($common, $pipe) @($common, $quality) 'Unknown host' `
        -Entries @(@{ host = 'linux'; source = 'test_pipe.cpp'; reason = 'r'; check = 'c' })
} finally {
    if (Test-Path $root) { Remove-Item -Recurse -Force $root }
}
Write-Host "Inventory-comparison fixtures: $passed passed, $failed failed"
if ($failed -gt 0) { exit 1 }
