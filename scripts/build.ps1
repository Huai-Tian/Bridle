param(
    [ValidateSet("Release", "Debug")]
    [string]$Config = "Release"
)

$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent $PSScriptRoot
$Cmake = "D:\Visual Studio\IDE\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if (-not (Test-Path $Cmake)) {
    $Cmake = "cmake"
}

# Let CMake auto-detect the installed Visual Studio generator (works on VS 2022, VS 2026, and GitHub Actions)
$env:CMAKE_GENERATOR = $null

Write-Host "==> Configuring & building x64 ($Config)..."
& $Cmake -S $Root -B (Join-Path $Root "build\x64") -A x64
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $Cmake --build (Join-Path $Root "build\x64") --config $Config --parallel
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "==> Configuring & building x86 / Win32 ($Config)..."
& $Cmake -S $Root -B (Join-Path $Root "build\x86") -A Win32
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $Cmake --build (Join-Path $Root "build\x86") --config $Config --parallel
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$Dist = Join-Path $Root "dist"
$DistRules = Join-Path $Dist "rules"
$DistTests = Join-Path $Dist "tests"
New-Item -ItemType Directory -Force -Path $Dist, $DistRules, $DistTests | Out-Null

Copy-Item -Force (Join-Path $Root "build\x64\$Config\bridle.exe") $Dist
if (Test-Path (Join-Path $Root "build\x64\$Config\bridlew.exe")) {
    Copy-Item -Force (Join-Path $Root "build\x64\$Config\bridlew.exe") $Dist
}
if (Test-Path (Join-Path $Root "build\x64\$Config\bridle-ui.exe")) {
    Copy-Item -Force (Join-Path $Root "build\x64\$Config\bridle-ui.exe") $Dist
}
Copy-Item -Force (Join-Path $Root "build\x64\$Config\bridle_hook64.dll") $Dist
Copy-Item -Force (Join-Path $Root "build\x86\$Config\bridle_hook32.dll") $Dist
Copy-Item -Force (Join-Path $Root "rules\*.json") $DistRules

Copy-Item -Force (Join-Path $Root "build\x64\$Config\bridle_mustang64.exe") $DistTests
Copy-Item -Force (Join-Path $Root "build\x86\$Config\bridle_mustang32.exe") $DistTests

Write-Host ""
Write-Host "Build complete -> $Dist"
Get-ChildItem $Dist -File | Select-Object Name, Length | Format-Table -AutoSize
