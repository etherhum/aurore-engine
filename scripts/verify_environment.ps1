#Requires -Version 7.2
<#
.SYNOPSIS
    Diagnoses the mandatory development toolchain of this host without building.
.DESCRIPTION
    On macOS it runs `scripts/bootstrap_mac.sh check`, which owns the Mac toolchain.
    On Windows, run from an x64 Visual Studio developer shell. Tool absence, old versions,
    mixed LLVM installations, failed native commands, and incomplete SDKs are
    FAIL. Vulkan enumeration is not rendering/validation-layer acceptance;
    GPU inventory and RenderDoc remain optional observations.
.PARAMETER AllowNoVulkanDevice
    For CI machines without a GPU (ADR-0050): the loader must still answer, but
    finding no Vulkan driver is a WARN instead of a FAIL.
#>
[CmdletBinding()]
param([switch]$AllowNoVulkanDevice)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
if ($IsMacOS) {
    & (Join-Path $PSScriptRoot 'bootstrap_mac.sh') check
    exit $LASTEXITCODE
}
if (-not $IsWindows) { throw 'Aurore builds on Windows and macOS only.' }
$results = @()
$toolVersions = @{}

function Add-Result([string]$Name, [string]$Status, [string]$Detail) {
    $script:results += [PSCustomObject]@{ Name = $Name; Status = $Status; Detail = $Detail }
}

function Invoke-Tool([string]$Executable, [string[]]$Arguments) {
    try {
        $output = @(& $Executable @Arguments 2>&1)
        $exitCode = $LASTEXITCODE
        return [PSCustomObject]@{ ExitCode = $exitCode; Output = ($output -join "`n") }
    } catch {
        return [PSCustomObject]@{ ExitCode = -1; Output = $_.Exception.Message }
    }
}

function Test-ToolVersion([string]$Name, [string]$Executable, [string[]]$Arguments,
                          [string]$Pattern, [version]$Minimum) {
    $command = Get-Command $Executable -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $command) { Add-Result $Name 'FAIL' "$Executable not found"; return }
    $result = Invoke-Tool $command.Source $Arguments
    if ($result.ExitCode -ne 0) {
        Add-Result $Name 'FAIL' "Native exit $($result.ExitCode): $($result.Output)"
        return
    }
    $match = [regex]::Match($result.Output, $Pattern)
    if (-not $match.Success) { Add-Result $Name 'FAIL' "Could not read version: $($result.Output)"; return }
    $version = [version]$match.Groups['version'].Value
    if ($version -lt $Minimum) {
        Add-Result $Name 'FAIL' "$version is below required $Minimum"
    } else {
        Add-Result $Name 'PASS' "$version ($($command.Source))"
        $script:toolVersions[$Name] = [PSCustomObject]@{ Version = $version; Path = $command.Source }
    }
}

Test-ToolVersion 'Git' 'git' @('--version') 'git version (?<version>\d+\.\d+\.\d+)' ([version]'2.40.0')
Test-ToolVersion 'CMake' 'cmake' @('--version') 'cmake version (?<version>\d+\.\d+\.\d+)' ([version]'3.28.0')
Test-ToolVersion 'Ninja' 'ninja' @('--version') '(?<version>\d+\.\d+(?:\.\d+)?)' ([version]'1.11.0')
Test-ToolVersion 'sccache' 'sccache' @('--version') 'sccache (?<version>\d+\.\d+\.\d+)' ([version]'0.20.1')
Test-ToolVersion 'MSVC' 'cl' @('/?') 'Version (?<version>\d+\.\d+\.\d+) for x64' ([version]'19.51.0')
Test-ToolVersion 'Clang (clang-cl)' 'clang-cl' @('--version') 'clang version (?<version>\d+\.\d+\.\d+)' ([version]'20.1.8')
Test-ToolVersion 'clang-format' 'clang-format' @('--version') 'clang-format version (?<version>\d+\.\d+\.\d+)' ([version]'20.1.8')
Test-ToolVersion 'clang-tidy' 'clang-tidy' @('--version') 'LLVM version (?<version>\d+\.\d+\.\d+)' ([version]'20.1.8')

$llvmNames = @('Clang (clang-cl)', 'clang-format', 'clang-tidy')
$llvmTools = @($llvmNames | ForEach-Object { $toolVersions[$_] } | Where-Object { $_ })
if ($llvmTools.Count -eq $llvmNames.Count) {
    $versions = @($llvmTools | ForEach-Object { $_.Version.ToString() } | Sort-Object -Unique)
    $origins = @($llvmTools | ForEach-Object { Split-Path -Path $_.Path -Parent } | Sort-Object -Unique)
    $detail = ($llvmNames | ForEach-Object { "${_}: $($toolVersions[$_].Version) ($($toolVersions[$_].Path))" }) -join '; '
    if ($versions.Count -eq 1 -and $origins.Count -eq 1) {
        Add-Result 'LLVM consistency' 'PASS' $detail
    } else {
        Add-Result 'LLVM consistency' 'FAIL' "Use matching versions from one LLVM bin directory. $detail"
    }
} else {
    Add-Result 'LLVM consistency' 'FAIL' 'Cannot verify one LLVM installation until all three LLVM version checks pass.'
}

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (Test-Path $vswhere -PathType Leaf) {
    $vs = Invoke-Tool $vswhere @('-latest', '-products', '*', '-requires', 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', '-property', 'installationPath')
    if ($vs.ExitCode -eq 0 -and $vs.Output.Trim()) {
        Add-Result 'VC++ workload' 'PASS' $vs.Output.Trim()
    } else {
        Add-Result 'VC++ workload' 'FAIL' "No VC++ x64 workload (vswhere exit $($vs.ExitCode)): $($vs.Output)"
    }
} else {
    Add-Result 'VC++ workload' 'FAIL' 'vswhere.exe not found; install the Visual Studio Desktop development with C++ workload.'
}
if ($env:VSCMD_ARG_TGT_ARCH -eq 'x64' -and $env:INCLUDE -and $env:LIB -and $env:WindowsSdkDir) {
    Add-Result 'x64 developer shell' 'PASS' "WindowsSdkDir=$env:WindowsSdkDir"
} else {
    Add-Result 'x64 developer shell' 'FAIL' 'Initialize the x64 VS developer environment (INCLUDE, LIB, WindowsSdkDir). See docs/setup/windows.md.'
}

if ($env:VCPKG_ROOT -and (Test-Path "$env:VCPKG_ROOT\vcpkg.exe" -PathType Leaf) -and
    (Test-Path "$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake" -PathType Leaf)) {
    $vcpkg = Invoke-Tool "$env:VCPKG_ROOT\vcpkg.exe" @('version')
    if ($vcpkg.ExitCode -eq 0 -and $vcpkg.Output.Trim()) {
        Add-Result 'vcpkg' 'PASS' "VCPKG_ROOT=$env:VCPKG_ROOT; $($vcpkg.Output.Trim())"
    } else {
        Add-Result 'vcpkg' 'FAIL' "Native exit $($vcpkg.ExitCode): $($vcpkg.Output)"
    }
} else {
    Add-Result 'vcpkg' 'FAIL' 'VCPKG_ROOT is unset or the bootstrapped executable/toolchain is missing. See docs/setup/toolchain.md.'
}

$header = "$env:VULKAN_SDK\Include\vulkan\vulkan_core.h"
$loader = "$env:VULKAN_SDK\Lib\vulkan-1.lib"
$layers = "$env:VULKAN_SDK\Bin\VkLayer_khronos_validation.json"
if ($env:VULKAN_SDK -and (Test-Path $header -PathType Leaf) -and
    (Test-Path $loader -PathType Leaf) -and (Test-Path $layers -PathType Leaf)) {
    $contents = Get-Content -LiteralPath $header -Raw
    $patch = [regex]::Match($contents, '(?m)^#define VK_HEADER_VERSION\s+(\d+)')
    $api = [regex]::Match($contents, '#define VK_HEADER_VERSION_COMPLETE\s+VK_MAKE_API_VERSION\(\s*0,\s*(\d+),\s*(\d+),')
    if ($patch.Success -and $api.Success) {
        $sdkVersion = [version]"$($api.Groups[1].Value).$($api.Groups[2].Value).$($patch.Groups[1].Value)"
        if ($sdkVersion -ge [version]'1.4.357') {
            Add-Result 'Vulkan SDK headers/layers' 'PASS' "$sdkVersion; VULKAN_SDK=$env:VULKAN_SDK (installation only)"
        } else {
            Add-Result 'Vulkan SDK headers/layers' 'FAIL' "$sdkVersion is below required 1.4.357"
        }
    } else {
        Add-Result 'Vulkan SDK headers/layers' 'FAIL' 'Could not determine Vulkan header version.'
    }
} else {
    Add-Result 'Vulkan SDK headers/layers' 'FAIL' 'VULKAN_SDK is unset or headers, x64 loader library, or Khronos validation manifest are missing. See docs/setup/windows.md.'
}

$vulkanInfoExe = @('vulkaninfo.exe', 'vulkaninfoSDK.exe') |
    ForEach-Object { "$env:VULKAN_SDK\Bin\$_" } |
    Where-Object { $env:VULKAN_SDK -and (Test-Path $_ -PathType Leaf) } |
    Select-Object -First 1
if ($vulkanInfoExe) {
    $info = Invoke-Tool $vulkanInfoExe @('--summary')
    if ($info.ExitCode -eq 0 -and $info.Output.Trim()) {
        Add-Result 'Vulkan loader/device query' 'PASS' "$vulkanInfoExe --summary succeeded (enumeration only, not rendering/validation acceptance):`n$($info.Output)"
    } elseif ($AllowNoVulkanDevice -and $info.Output -match 'ERROR_INCOMPATIBLE_DRIVER') {
        Add-Result 'Vulkan loader/device query' 'WARN' "The loader found no Vulkan driver (exit $($info.ExitCode)); accepted on a machine without a GPU."
    } else {
        Add-Result 'Vulkan loader/device query' 'FAIL' "Native exit $($info.ExitCode): $($info.Output)"
    }
} else {
    Add-Result 'Vulkan loader/device query' 'FAIL' 'vulkaninfo(SDK).exe is missing from the installed SDK.'
}
$slang = Get-Command slangc -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
$slangPath = if ($slang) { $slang.Source } else { "$env:VULKAN_SDK\Bin\slangc.exe" }
Test-ToolVersion 'slangc' $slangPath @('-version') '(?<version>\d{4}\.\d+\.\d+)' ([version]'2026.13.1')

# Optional inventory is deliberately not a runtime acceptance gate.
try {
    $gpus = @(Get-CimInstance Win32_VideoController | Where-Object { $_.Name -notlike '*Basic*' })
    if ($gpus.Count -gt 0) {
        Add-Result 'GPU inventory (optional)' 'INFO' (($gpus | ForEach-Object { "$($_.Name) - driver $($_.DriverVersion)" }) -join '; ')
    } else {
        Add-Result 'GPU inventory (optional)' 'WARN' 'No non-Basic adapter enumerated; this is not a Vulkan capability test.'
    }
} catch {
    Add-Result 'GPU inventory (optional)' 'WARN' $_.Exception.Message
}
$renderdoc = "${env:ProgramFiles}\RenderDoc\qrenderdoc.exe"
if (Test-Path $renderdoc -PathType Leaf) {
    Add-Result 'RenderDoc (optional)' 'INFO' "Found at $renderdoc; no capture was validated."
} else {
    Add-Result 'RenderDoc (optional)' 'WARN' 'Not found at the default install path; recommended for manual rendering verification.'
}

Write-Host "`nAurore Environment Diagnostic" -ForegroundColor Cyan
Write-Host '==============================' -ForegroundColor Cyan
foreach ($result in $results) {
    $color = switch ($result.Status) { 'PASS' { 'Green' }; 'INFO' { 'Cyan' }; 'WARN' { 'Yellow' }; 'FAIL' { 'Red' } }
    Write-Host ("[{0,-4}] {1,-28} {2}" -f $result.Status, $result.Name, $result.Detail) -ForegroundColor $color
}
$failCount = @($results | Where-Object { $_.Status -eq 'FAIL' }).Count
if ($failCount -gt 0) {
    Write-Host "`n$failCount mandatory check(s) FAILED. Resolve before development/CI." -ForegroundColor Red
    exit 1
}
Write-Host "`nMandatory toolchain and Vulkan enumeration checks passed; rendering/validation acceptance was not exercised." -ForegroundColor Green
exit 0
