#Requires -Version 7.2
<#
.SYNOPSIS
  List discovered CTest cases and hidden Catch2 cases without executing them.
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
    }
}
foreach ($required in 'aurore_cpu_tests','aurore_asset_tests') {
    if (!$executables.ContainsKey($required)) { throw "Missing suite: $required" }
}
if ($IsWindows -and (!$executables.ContainsKey('aurore_tests') -or !$executables.ContainsKey('aurore_shader_tests'))) {
    throw 'Missing Windows backend or shader tests'
}

# Include even the opt-in generators and benchmark. Listing them must never
# write a scene or submit GPU work. Catch tags serve as labels outside CTest.
$hidden = foreach ($target in $executables.Keys) {
    $xml = & $executables[$target] '[.]' --list-tests --reporter xml
    if ($LASTEXITCODE) { throw "Hidden discovery failed for $target" }
    foreach ($case in ([xml]($xml -join "`n")).SelectNodes('/MatchingTests/TestCase')) {
        [pscustomobject]@{
            Kind = 'hidden'
            Name = $case.Name
            Labels = $case.Tags
            Target = $target
        }
    }
}
if ($IsWindows -and !($hidden | Where-Object { $_.Labels -match '\[gpu\]' })) {
    throw 'Missing hidden GPU suite'
}
$cases = @($rows; $hidden) | Sort-Object Kind, Name -CaseSensitive
if ($Compare) {
    $before = Import-Csv -LiteralPath $Compare
    $delta = Compare-Object $before $cases -Property Kind,Name,Labels,Target -CaseSensitive
    if ($delta) { throw "Test inventory changed:`n$($delta | ConvertTo-Csv | Out-String)" }
}
$cases
