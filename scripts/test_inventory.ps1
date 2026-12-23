#Requires -Version 7.2
<#
.SYNOPSIS
  List discovered CTest cases and hidden Catch2 cases without executing them, with the source
  file of each. compare_inventories.ps1 checks the lists of the two hosts against each other.
.EXAMPLE
  ./scripts/test_inventory.ps1 | Export-Csv build/cases.csv
.EXAMPLE
  ./scripts/test_inventory.ps1 -Compare build/cases.csv
#>
[CmdletBinding()]
param(
    [string]$Build = (Join-Path $PSScriptRoot '../build/msvc-debug'),
    [string]$Compare
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
# Both hosts must read the same names.
[Console]::OutputEncoding = [Text.Encoding]::UTF8

$listing = & ctest --test-dir $Build --show-only=json-v1
if ($LASTEXITCODE) { throw "CTest discovery failed in $Build" }
$tests = ($listing | ConvertFrom-Json).tests
if (!$tests.Count) { throw "Empty CTest inventory in $Build" }
$executables = @{}
$rows = foreach ($test in $tests) {
    $labels = @($test.properties | Where-Object name -eq LABELS | ForEach-Object value)
    if (!$labels.Count) { throw "Unlabelled or unbuilt test: $($test.name)" }
    $exe = $test.command[0]
    $target = [IO.Path]::GetFileNameWithoutExtension($exe)
    # Not Catch2 suites: a script and the Mac window sample, listed as CTest cases only.
    if ($target -notin 'cmake', 'mac_platform_demo') { $executables[$target] = $exe }
    [pscustomobject]@{
        Kind = 'ctest'
        Name = $test.name
        Labels = ($labels | Sort-Object) -join ';'
        Target = $target
        Source = ''
    }
}
$suites = @('aurore_cpu_tests', 'aurore_asset_tests', 'aurore_shader_tests', 'aurore_ui_tests', 'aurore_automation_tests')
$suites += if ($IsWindows) { 'aurore_tests', 'aurore_gpu_tests' } else { 'aurore_platform_tests' }
foreach ($required in $suites) {
    if (!$executables.ContainsKey($required)) { throw "Missing suite: $required" }
}

function Get-CatchCase([string]$Target, [string[]]$Filter) {
    $xml = & $executables[$Target] @Filter --list-tests --reporter xml
    if ($LASTEXITCODE) { throw "Discovery failed for $Target" }
    ([xml]($xml -join "`n")).SelectNodes('/MatchingTests/TestCase')
}
$sources = [hashtable]::new([StringComparer]::Ordinal)
foreach ($target in $executables.Keys) {
    foreach ($case in Get-CatchCase $target @()) {
        $sources["$target|$($case.Name)"] = Split-Path ($case.SourceInfo.File -replace '\\', '/') -Leaf
    }
}
foreach ($row in $rows) {
    # The command stands for the source of a case that is not a Catch2 one.
    $row.Source = if ($executables.ContainsKey($row.Target)) { $sources["$($row.Target)|$($row.Name)"] } else { $row.Target }
    if (!$row.Source) { throw "No source file for the $($row.Target) case: $($row.Name)" }
}

# Include even the opt-in generators and benchmark. Listing them must never
# write a scene or submit GPU work. Catch tags serve as labels outside CTest.
$hidden = foreach ($target in $executables.Keys) {
    foreach ($case in Get-CatchCase $target @('[.]')) {
        [pscustomobject]@{
            Kind = 'hidden'
            Name = $case.Name
            Labels = $case.Tags
            Target = $target
            Source = Split-Path ($case.SourceInfo.File -replace '\\', '/') -Leaf
        }
    }
}
if ($IsWindows -and !($hidden | Where-Object { $_.Target -eq 'aurore_gpu_tests' -and $_.Labels -match '\[gpu\]' })) {
    throw 'Missing hidden GPU suite'
}
$cases = @($rows; $hidden) | Sort-Object Kind, Name -CaseSensitive
if ($Compare) {
    $before = Import-Csv -LiteralPath $Compare
    $delta = Compare-Object $before $cases -Property Kind,Name,Labels,Target -CaseSensitive
    if ($delta) { throw "Test inventory changed:`n$($delta | ConvertTo-Csv | Out-String)" }
}
$cases
