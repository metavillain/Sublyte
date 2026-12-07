# Finds the tools Sublyte builds with. Dot-source it:
#
#   . "$PSScriptRoot\toolchain.ps1"   ->  $CMake, $ProjectRoot, $Generator
#
# Order for CMake: $env:SUBLYTE_CMAKE, then PATH, then the installer's default
# location, then fail with install steps. Never hardcode a path and never assume
# PATH: agent shells on this PC do not have CMake on PATH, and CI runners do.
#
# The minimum CMake version is the one CMakeLists.txt asks for (3.22). It is a
# minimum, not an exact pin: the compiled plugin does not depend on CMake's
# version. What Sublyte's correctness does depend on is pinned elsewhere:
# JUCE by the submodule commit, and the chord generator by its own random
# numbers (CLAUDE.md invariant 2), so the same roll gives the same loop on
# Windows and Mac whatever compiler built it. The --test determinism golden is
# the check for that, on both CI runners.
#
# Set $env:SUBLYTE_SKIP_VERSION_CHECK=1 to try an older CMake deliberately.

$ProjectRoot = Split-Path -Parent $PSScriptRoot
$MinCMake = [version]'3.22'

function Resolve-CMake {
    if ($env:SUBLYTE_CMAKE -and (Test-Path $env:SUBLYTE_CMAKE)) { return $env:SUBLYTE_CMAKE }

    $cmd = Get-Command cmake -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }

    foreach ($p in @("$env:ProgramFiles\CMake\bin\cmake.exe",
                     "${env:ProgramFiles(x86)}\CMake\bin\cmake.exe",
                     "$env:LOCALAPPDATA\Programs\CMake\bin\cmake.exe")) {
        if ($p -and (Test-Path $p)) { return $p }
    }

    throw @"
CMake not found. Install it with:  winget install Kitware.CMake
or set `$env:SUBLYTE_CMAKE to cmake.exe. Then run .\bin\bootstrap.ps1
"@
}

function Get-CMakeVersion([string]$Exe) {
    # Capture first, index after: piping a native command into Select-Object
    # -First 1 under PowerShell 5.1 can lose $LASTEXITCODE.
    $out = & $Exe --version
    if ($LASTEXITCODE -ne 0) { return $null }
    if (@($out)[0] -match '(\d+\.\d+(\.\d+)?)') { return [version]$Matches[1] }
    return $null
}

# Visual Studio 2022 (or its Build Tools) with the C++ workload. CMake's
# "Visual Studio 17 2022" generator finds it by itself; this check only turns
# a cryptic configure error into install steps.
function Assert-VisualStudio {
    if (-not $IsWindows -and $PSVersionTable.PSEdition -eq 'Core') { return }
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $found = $null
    if (Test-Path $vswhere) {
        $found = & $vswhere -version '[17.0,18.0)' -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    }
    if (-not $found) {
        throw @"
Visual Studio 2022 with C++ was not found. Install the Build Tools with:
  winget install Microsoft.VisualStudio.2022.BuildTools --override "--quiet --wait --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
(one admin prompt). Then run .\bin\bootstrap.ps1
"@
    }
}

$CMake = Resolve-CMake
if (-not $env:SUBLYTE_SKIP_VERSION_CHECK) {
    $v = Get-CMakeVersion $CMake
    if (-not $v) { throw "Could not read a version from '$CMake'. Is it really CMake?" }
    if ($v -lt $MinCMake) {
        throw "CMake $v is older than $MinCMake, which CMakeLists.txt needs. Update it (winget upgrade Kitware.CMake) or set `$env:SUBLYTE_CMAKE."
    }
}
Assert-VisualStudio
$Generator = @('-G', 'Visual Studio 17 2022', '-A', 'x64')
