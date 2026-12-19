#Requires -Version 7.2
<#
.SYNOPSIS
  Generate the measured part of docs/architecture/code-map.md (ADR-0039 Decision 8).
.DESCRIPTION
  Rewrites the block between the `code-map:generated` markers from the source tree:
  - the engine modules, their direct links (from each module's CMakeLists.txt
    target_link_libraries), file and line counts and approximate tokens;
  - the editor, tools, samples, tests and shaders trees;
  - the most-included project headers;
  - the largest source files.
  Tokens are bytes / 3.5, rounded. Text outside the markers is hand-written and
  kept. -Check reports whether the committed block is current without writing.
.EXAMPLE
  pwsh -NoProfile -File scripts/update_code_map.ps1
#>
[CmdletBinding()]
param(
    [string]$Root = (Split-Path -Parent $PSScriptRoot),
    [switch]$Check
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$mapPath = Join-Path $Root 'docs/architecture/code-map.md'
$begin = '<!-- code-map:generated:begin (scripts/update_code_map.ps1; do not edit by hand) -->'
$end = '<!-- code-map:generated:end -->'
$codeExtensions = @('.cpp', '.hpp', '.h', '.inl', '.slang')

function Get-RelativePath([string]$Path) { [System.IO.Path]::GetRelativePath($Root, $Path).Replace('\', '/') }
function Get-CodeFiles([string]$Directory) {
    if (-not (Test-Path -LiteralPath $Directory)) { return @() }
    @(Get-ChildItem -LiteralPath $Directory -Recurse -File |
        Where-Object { $_.Extension -in $codeExtensions } | Sort-Object FullName)
}
function Measure-Files([object[]]$Files) {
    $lines = 0; $bytes = 0
    foreach ($file in $Files) {
        $text = [System.IO.File]::ReadAllText($file.FullName)
        $lines += ([regex]::Matches($text, "`n")).Count
        $bytes += $file.Length
    }
    [pscustomobject]@{ Files = $Files.Count; Lines = $lines; Tokens = [math]::Round($bytes / 3.5 / 1000, 1) }
}
function Format-Tokens([double]$Thousands) { if ($Thousands -lt 1) { '<1k' } else { "$([math]::Round($Thousands))k" } }

# Direct links of a module: every target_link_libraries(aurore_<m> ...) body,
# split into PUBLIC/PRIVATE/INTERFACE groups; compile options are omitted.
function Get-ModuleLinks([string]$CMakeFile, [string]$Target) {
    $text = [System.IO.File]::ReadAllText($CMakeFile)
    $text = [regex]::Replace($text, '#[^\r\n]*', '')
    $public = [System.Collections.Generic.List[string]]::new()
    $private = [System.Collections.Generic.List[string]]::new()
    foreach ($match in [regex]::Matches($text, "target_link_libraries\(\s*$Target\b([^)]*)\)")) {
        $group = $public
        foreach ($token in ($match.Groups[1].Value -split '\s+' | Where-Object { $_ })) {
            switch -Regex ($token) {
                '^(PUBLIC|INTERFACE)$' { $group = $public; continue }
                '^PRIVATE$' { $group = $private; continue }
                '^aurore_compiler_options$' { continue }
                default {
                    $name = $token -replace '^aurore_', '' -replace '^\$<[^:]+:(.*)>$', '$1'
                    $name = ($name -split '::')[-1]
                    if (-not $group.Contains($name)) { $group.Add($name) }
                }
            }
        }
    }
    $parts = @()
    if ($public.Count) { $parts += ($public -join ', ') }
    if ($private.Count) { $parts += "private: $($private -join ', ')" }
    if ($parts.Count) { $parts -join '; ' } else { '-' }
}

$rows = [System.Collections.Generic.List[string]]::new()
$rows.Add($begin)
$rows.Add('')
$rows.Add('### Modules (`engine/<m>`, target `aurore_<m>`)')
$rows.Add('')
$rows.Add('| Module | Direct links | Files | Lines | Tokens |')
$rows.Add('|---|---|---|---|---|')
foreach ($module in (Get-ChildItem -LiteralPath (Join-Path $Root 'engine') -Directory | Sort-Object Name)) {
    $cmake = Join-Path $module.FullName 'CMakeLists.txt'
    if (-not (Test-Path -LiteralPath $cmake)) { continue }
    $links = Get-ModuleLinks $cmake "aurore_$($module.Name)"
    $size = Measure-Files @(Get-CodeFiles $module.FullName) # none in a generated module
    $rows.Add("| ``$($module.Name)`` | $links | $($size.Files) | $($size.Lines) | $(Format-Tokens $size.Tokens) |")
}
$rows.Add('')
$rows.Add('### Other trees')
$rows.Add('')
$rows.Add('| Tree | Files | Lines | Tokens |')
$rows.Add('|---|---|---|---|')
foreach ($tree in @('editor', 'tools', 'samples', 'tests', 'shaders')) {
    $size = Measure-Files (Get-CodeFiles (Join-Path $Root $tree))
    $rows.Add("| ``$tree/`` | $($size.Files) | $($size.Lines) | $(Format-Tokens $size.Tokens) |")
}

# Includers per project header, over engine, editor, tools, samples and tests.
$sources = @('engine', 'editor', 'tools', 'samples', 'tests') | ForEach-Object { Get-CodeFiles (Join-Path $Root $_) } |
    Where-Object { $_.Extension -ne '.slang' }
$includers = @{}
foreach ($file in $sources) {
    $seen = [System.Collections.Generic.HashSet[string]]::new()
    foreach ($line in [System.IO.File]::ReadLines($file.FullName)) {
        if ($line -match '^\s*#\s*include\s*[<"](?:\.\./)*((?:aurore|editor|tools)/[A-Za-z0-9_/]+\.hpp)[>"]') {
            [void]$seen.Add($Matches[1])
        } elseif ((Get-RelativePath $file.FullName) -match '^(editor|tools)/' -and $line -match '^\s*#\s*include\s*"([A-Za-z0-9_]+\.hpp)"') {
            [void]$seen.Add((Get-RelativePath (Join-Path $file.DirectoryName $Matches[1])))
        }
    }
    foreach ($header in $seen) { $includers[$header] = 1 + [int]($includers[$header] ?? 0) }
}
$rows.Add('')
$rows.Add('### Most-included project headers')
$rows.Add('')
$rows.Add('Changing one needs a grep of its includers.')
$rows.Add('')
$rows.Add('| Header | Including files |')
$rows.Add('|---|---|')
foreach ($entry in ($includers.GetEnumerator() | Sort-Object @{ Expression = 'Value'; Descending = $true }, Name | Select-Object -First 12)) {
    $rows.Add("| ``$($entry.Name)`` | $($entry.Value) |")
}

$rows.Add('')
$rows.Add('### Largest source files')
$rows.Add('')
$rows.Add('Read these in ranges.')
$rows.Add('')
$rows.Add('| File | Lines |')
$rows.Add('|---|---|')
$all = @('engine', 'editor', 'tools', 'samples', 'shaders') | ForEach-Object { Get-CodeFiles (Join-Path $Root $_) }
$largest = $all | ForEach-Object {
    [pscustomobject]@{ Path = Get-RelativePath $_.FullName; Lines = ([regex]::Matches([System.IO.File]::ReadAllText($_.FullName), "`n")).Count }
} | Sort-Object @{ Expression = 'Lines'; Descending = $true }, Path | Select-Object -First 12
foreach ($file in $largest) { $rows.Add("| ``$($file.Path)`` | $($file.Lines) |") }
$rows.Add('')
$rows.Add($end)
$block = $rows -join "`n"

if (-not (Test-Path -LiteralPath $mapPath)) { throw "Missing $mapPath (its hand-written part holds the markers)." }
$current = [System.IO.File]::ReadAllText($mapPath).Replace("`r`n", "`n")
$start = $current.IndexOf($begin)
$stop = $current.IndexOf($end)
if ($start -lt 0 -or $stop -lt $start) { throw "code-map.md lacks the generated-block markers." }
$updated = $current.Substring(0, $start) + $block + $current.Substring($stop + $end.Length)
if ($Check) {
    if ($updated -ceq $current) { Write-Output 'Code map: up to date'; exit 0 }
    Write-Output 'Code map: stale (run scripts/update_code_map.ps1)'; exit 1
}
if ($updated -cne $current) {
    [System.IO.File]::WriteAllText($mapPath, $updated, [System.Text.UTF8Encoding]::new($false))
    Write-Output 'Code map updated: docs/architecture/code-map.md'
} else { Write-Output 'Code map: up to date' }
