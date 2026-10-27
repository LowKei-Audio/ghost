<#
  Builds Ghost on Windows (VST3 + CLAP + standalone) and runs the test tools.

  Requirements (one-time):
    * Visual Studio (2022 or newer) or its Build Tools with "Desktop development with C++"
    * CMake 3.22+ (included with Visual Studio) and Git

  Usage (from the repo folder, in PowerShell):
    .\build-windows.ps1            # build + tests
    .\build-windows.ps1 -Install   # also copy Ghost.vst3 and Ghost.clap into C:\Program Files\Common Files\VST3 and \CLAP
                                   # (run PowerShell as Administrator for -Install)
    .\build-windows.ps1 -SkipTests
#>
param(
    [switch]$Install,
    [switch]$SkipTests
)
$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot

Write-Host "Configuring..." -ForegroundColor Cyan
# No -G: CMake picks the newest Visual Studio installed.
cmake -B build -A x64 -DGHOST_BUILD_TESTS=ON
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed" }

Write-Host "Building (first build downloads JUCE and clap-juce-extensions and takes several minutes)..." -ForegroundColor Cyan
cmake --build build --config Release --parallel --target Ghost_VST3 Ghost_CLAP Ghost_Standalone GhostTests GhostHostCheck
if ($LASTEXITCODE -ne 0) { throw "Build failed" }

$vst3 = "build\Ghost_artefacts\Release\VST3\Ghost.vst3"
$clap = "build\Ghost_artefacts\Release\CLAP\Ghost.clap"
$exe  = "build\Ghost_artefacts\Release\Standalone\Ghost.exe"

if (-not $SkipTests) {
    Write-Host "Running DSP and preset tests..." -ForegroundColor Cyan
    & build\GhostTests_artefacts\Release\GhostTests.exe
    if ($LASTEXITCODE -ne 0) { throw "GhostTests failed" }
    Write-Host "Running host check..." -ForegroundColor Cyan
    & build\GhostHostCheck_artefacts\Release\GhostHostCheck.exe $vst3
    if ($LASTEXITCODE -ne 0) { throw "GhostHostCheck failed" }
}

if ($Install) {
    $dest = "C:\Program Files\Common Files\VST3"
    Write-Host "Installing to $dest ..." -ForegroundColor Cyan
    Copy-Item -Recurse -Force $vst3 $dest
    $clapDest = "C:\Program Files\Common Files\CLAP"
    New-Item -ItemType Directory -Force $clapDest | Out-Null
    Write-Host "Installing to $clapDest ..." -ForegroundColor Cyan
    Copy-Item -Force $clap $clapDest
}

Write-Host ""
Write-Host "Done." -ForegroundColor Green
Write-Host "  VST3:       $vst3"
Write-Host "  CLAP:       $clap"
Write-Host "  Standalone: $exe"
