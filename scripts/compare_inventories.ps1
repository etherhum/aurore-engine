#Requires -Version 7.2
<#
.SYNOPSIS
    Fails when a test case runs on only one host without a recorded reason (0047:T015).
.DESCRIPTION
    Compares the lists that test_inventory.ps1 exports from a Debug build on each host, at the same
    revision. A case of one host only must have an entry in tests/platform_cases.json, by source
    file or by name, with its reason and the check that owns it. A shared case must have the same
    target and labels. Also fails for an empty list, two cases with one name in a file, an entry
    that no longer applies and a test file without any case on either host.
.EXAMPLE
    ./scripts/compare_inventories.ps1 -Windows windows-cases.csv -Mac mac-cases.csv
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Windows,
    [Parameter(Mandatory)][string]$Mac,
    [string]$Tests = (Join-Path $PSScriptRoot '../tests')
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$problems = [Collections.Generic.List[string]]::new()
$inventories = @{}
$sources = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
foreach ($list in @(@{ Name = 'windows'; Path = $Windows }, @{ Name = 'mac'; Path = $Mac })) {
    $cases = [Collections.Generic.Dictionary[string, object]]::new([StringComparer]::Ordinal)
    foreach ($row in @(Import-Csv -LiteralPath $list.Path)) {
        foreach ($column in 'Kind', 'Name', 'Labels', 'Target', 'Source') {
            if (!$row.PSObject.Properties[$column] -or !$row.$column) { throw "A $($list.Name) case has no ${column}: $row" }
        }
        # Two files may each have a case of the same name.
        $key = "$($row.Kind) | $($row.Name) | $($row.Source)"
        # CTest selects by name: one of the two could disappear unnoticed.
        if (!$cases.TryAdd($key, $row)) { $problems.Add("Two $($list.Name) cases with one name: $key") }
        [void]$sources.Add($row.Source)
    }
    if (!$cases.Count) { throw "Empty $($list.Name) inventory: $($list.Path)" }
    $inventories[$list.Name] = $cases
}

$entries = @(Get-Content -Raw -LiteralPath (Join-Path $Tests 'platform_cases.json') | ConvertFrom-Json)
foreach ($entry in $entries) {
    foreach ($field in 'host', 'source', 'reason', 'check') {
        if (!$entry.PSObject.Properties[$field] -or !$entry.$field) { throw "A platform_cases.json entry has no ${field}: $entry" }
    }
    if ($entry.host -cnotin 'windows', 'mac') { throw "Unknown host in platform_cases.json: $($entry.host)" }
}

$explained = @{ windows = 0; mac = 0 }
$used = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
foreach ($name in 'windows', 'mac') {
    $other = if ($name -eq 'windows') { 'mac' } else { 'windows' }
    foreach ($key in $inventories[$name].Keys) {
        $case = $inventories[$name][$key]
        if ($inventories[$other].ContainsKey($key)) {
            $twin = $inventories[$other][$key]
            if ($name -eq 'windows' -and ($case.Target -cne $twin.Target -or $case.Labels -cne $twin.Labels)) {
                $problems.Add("Different target or labels: $key ($($case.Target) [$($case.Labels)] on Windows, $($twin.Target) [$($twin.Labels)] on macOS)")
            }
            continue
        }
        $reasons = 0
        for ($i = 0; $i -lt $entries.Count; ++$i) {
            $entry = $entries[$i]
            if ($entry.host -cne $name -or $entry.source -cne $case.Source) { continue }
            $named = $entry.PSObject.Properties['cases']
            if ($named -and $case.Name -cnotin $entry.cases) { continue }
            [void]$used.Add($(if ($named) { "$i | $($case.Name)" } else { "$i" }))
            ++$reasons
        }
        if ($reasons) { ++$explained[$name] } else { $problems.Add("Only on ${name}, without a reason in platform_cases.json: $key") }
    }
}

for ($i = 0; $i -lt $entries.Count; ++$i) {
    $entry = $entries[$i]
    $wanted = if ($entry.PSObject.Properties['cases']) { @($entry.cases | ForEach-Object { "$i | $_" }) } else { @("$i") }
    foreach ($key in $wanted) {
        if (!$used.Contains($key)) { $problems.Add("Stale platform_cases.json entry: $($entry.host) $($entry.source) $($key -replace '^\d+( \| )?')".TrimEnd()) }
    }
}
foreach ($file in Get-ChildItem -LiteralPath $Tests -File -Filter 'test_*.cpp') {
    if (!$sources.Contains($file.Name)) { $problems.Add("No case of $($file.Name) on either host: is it in tests/CMakeLists.txt?") }
}

if ($problems.Count) {
    $problems | ForEach-Object { Write-Host $_ }
    throw "Test inventories differ: $($problems.Count) problem(s)."
}
$shared = $inventories['windows'].Count - $explained['windows']
Write-Host "Test inventories agree: $shared shared cases, $($explained['windows']) only on Windows, $($explained['mac']) only on macOS."
