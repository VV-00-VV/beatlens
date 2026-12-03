# Build BeatLens VST3 + Windows installer on Windows.
# Requirements: Visual Studio 2022 Build Tools (C++), CMake, Python 3, Inno Setup 6 (optional).
# Run from the repository root in PowerShell:
#   powershell -ExecutionPolicy Bypass -File scripts\build_windows.ps1

param(
    [switch]$SkipInstaller,
    [switch]$SkipDeps
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
Set-Location $Root

Write-Host "== Configure =="
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DBEATLENS_BUILD_TESTS=ON -DBEATLENS_BUILD_PLUGIN=ON
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed" }

Write-Host "== Build =="
cmake --build build --config Release --parallel
if ($LASTEXITCODE -ne 0) { throw "Build failed" }

Write-Host "== Tests =="
ctest --test-dir build -C Release --output-on-failure
if ($LASTEXITCODE -ne 0) { throw "Tests failed" }

if (-not $SkipDeps) {
    Write-Host "== Fetch helper tools =="
    python scripts/fetch_deps.py --out vendor
    if ($LASTEXITCODE -ne 0) { throw "Dependency download failed" }
}

if (-not $SkipInstaller) {
    $iscc = @(
        "$env:ProgramFiles(x86)\Inno Setup 6\ISCC.exe",
        "$env:ProgramFiles\Inno Setup 6\ISCC.exe"
    ) | Where-Object { Test-Path $_ } | Select-Object -First 1

    if (-not $iscc) {
        Write-Warning "Inno Setup 6 not found. Install it (choco install innosetup) or build with -SkipInstaller."
        exit 0
    }
    Write-Host "== Installer =="
    & $iscc installer\BeatLens.iss
    if ($LASTEXITCODE -ne 0) { throw "Installer compile failed" }
    Write-Host "Installer: installer\Output\BeatLens-Setup-0.1.0.exe"
}

Write-Host "VST3 bundle: build\BeatLens_artefacts\Release\VST3\BeatLens.vst3"
