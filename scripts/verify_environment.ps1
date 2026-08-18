<#
.SYNOPSIS
    Verifies the Aurore Engine development environment on Windows.

.DESCRIPTION
    Checks compiler, build tools, Vulkan SDK, GPU/driver, and other tools
    required by docs/setup/toolchain.md. Prints PASS/WARN/FAIL per check
    and a summary. Does not modify the system.
#>

$ErrorActionPreference = 'SilentlyContinue'
$results = @()

function Add-Result([string]$Name, [string]$Status, [string]$Detail) {
    $script:results += [PSCustomObject]@{ Name = $Name; Status = $Status; Detail = $Detail }
}

function Test-Command([string]$Name) {
    return (Get-Command $Name -ErrorAction SilentlyContinue) -ne $null
}

# --- Git ---
if (Test-Command git) {
    $v = (git --version)
    Add-Result "Git" "PASS" $v
} else {
    Add-Result "Git" "FAIL" "git not found on PATH"
}

# --- CMake ---
if (Test-Command cmake) {
    $v = (cmake --version | Select-Object -First 1)
    Add-Result "CMake" "PASS" $v
} else {
    Add-Result "CMake" "FAIL" "cmake not found on PATH"
}

# --- Ninja ---
if (Test-Command ninja) {
    $v = (ninja --version)
    Add-Result "Ninja" "PASS" $v
} else {
    Add-Result "Ninja" "WARN" "ninja not found on PATH (required for CMakePresets in this repo)"
}

# --- MSVC (cl.exe) via vswhere ---
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (Test-Path $vswhere) {
    $vsInstall = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if ($vsInstall) {
        Add-Result "Visual Studio / MSVC" "PASS" "Found at $vsInstall"
    } else {
        Add-Result "Visual Studio / MSVC" "WARN" "vswhere found but no VC++ workload detected"
    }
} else {
    Add-Result "Visual Studio / MSVC" "WARN" "vswhere.exe not found - is Visual Studio 2026 installed?"
}

# --- Clang ---
if (Test-Command clang-cl) {
    $v = (clang-cl --version | Select-Object -First 1)
    Add-Result "Clang (clang-cl)" "PASS" $v
} else {
    Add-Result "Clang (clang-cl)" "WARN" "clang-cl not found on PATH (optional secondary compiler)"
}

# --- vcpkg ---
if ($env:VCPKG_ROOT -and (Test-Path "$env:VCPKG_ROOT\vcpkg.exe")) {
    Add-Result "vcpkg" "PASS" "VCPKG_ROOT=$env:VCPKG_ROOT"
} else {
    Add-Result "vcpkg" "FAIL" "VCPKG_ROOT not set or vcpkg.exe missing. See docs/setup/toolchain.md"
}

# --- Vulkan SDK ---
# Newer SDK releases ship vulkaninfoSDK.exe instead of vulkaninfo.exe.
$vulkanInfoExe = $null
foreach ($candidate in @("vulkaninfo.exe", "vulkaninfoSDK.exe")) {
    $path = "$env:VULKAN_SDK\Bin\$candidate"
    if ($env:VULKAN_SDK -and (Test-Path $path)) { $vulkanInfoExe = $path; break }
}
if ($vulkanInfoExe) {
    $v = & $vulkanInfoExe --summary 2>$null | Select-String "Vulkan Instance Version" | Select-Object -First 1
    Add-Result "Vulkan SDK" "PASS" "VULKAN_SDK=$env:VULKAN_SDK; $v"
} else {
    Add-Result "Vulkan SDK" "FAIL" "VULKAN_SDK not set or vulkaninfo(SDK).exe missing. See docs/setup/vulkan.md"
}

# --- GPU / driver (best-effort via WMI) ---
$gpus = Get-CimInstance Win32_VideoController | Where-Object { $_.Name -notlike "*Basic*" }
if ($gpus) {
    foreach ($g in $gpus) {
        Add-Result "GPU" "PASS" "$($g.Name) - driver $($g.DriverVersion)"
    }
} else {
    Add-Result "GPU" "WARN" "Could not enumerate GPU via WMI"
}

# --- RenderDoc (optional) ---
$renderdoc = "${env:ProgramFiles}\RenderDoc\qrenderdoc.exe"
if (Test-Path $renderdoc) {
    Add-Result "RenderDoc" "PASS" "Found at $renderdoc"
} else {
    Add-Result "RenderDoc" "WARN" "RenderDoc not found at default install path (optional but recommended)"
}

# --- clang-format / clang-tidy ---
foreach ($tool in @("clang-format", "clang-tidy")) {
    if (Test-Command $tool) {
        $v = (& $tool --version | Select-Object -First 1)
        Add-Result $tool "PASS" $v
    } else {
        Add-Result $tool "WARN" "$tool not found on PATH"
    }
}

# --- Report ---
Write-Host ""
Write-Host "Aurore Environment Diagnostic" -ForegroundColor Cyan
Write-Host "==============================" -ForegroundColor Cyan
$results | ForEach-Object {
    $color = switch ($_.Status) {
        "PASS" { "Green" }
        "WARN" { "Yellow" }
        "FAIL" { "Red" }
    }
    Write-Host ("[{0,-4}] {1,-24} {2}" -f $_.Status, $_.Name, $_.Detail) -ForegroundColor $color
}

$failCount = @($results | Where-Object { $_.Status -eq "FAIL" }).Count
$warnCount = @($results | Where-Object { $_.Status -eq "WARN" }).Count

Write-Host ""
if ($failCount -gt 0) {
    Write-Host "$failCount critical check(s) FAILED. Resolve before starting significant development." -ForegroundColor Red
    exit 1
} elseif ($warnCount -gt 0) {
    Write-Host "$warnCount warning(s). Review docs/setup/ for details." -ForegroundColor Yellow
    exit 0
} else {
    Write-Host "All checks passed." -ForegroundColor Green
    exit 0
}
