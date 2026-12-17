# Builds Nevada using ONLY the portable toolchain in .\deps (nothing installed on C:)
#   .\build.ps1            -> Release build
#   .\build.ps1 -Debug     -> Debug build
#   .\build.ps1 -Run       -> build and launch
param([switch]$Debug, [switch]$Run, [switch]$Clean)

$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
$deps = Join-Path $root "deps"
$qt   = Join-Path $deps "Qt\5.15.2\mingw81_64"
$env:PATH = "$deps\mingw810_64\bin;$deps\cmake\bin;$deps\ninja;$qt\bin;$env:SystemRoot\System32;$env:SystemRoot"

$type  = if ($Debug) { "Debug" } else { "Release" }
$build = Join-Path $root "build\$type"
if ($Clean -and (Test-Path $build)) { Remove-Item $build -Recurse -Force }

cmake -S $root -B $build -G Ninja -DCMAKE_BUILD_TYPE=$type `
      -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed" }

cmake --build $build --parallel
if ($LASTEXITCODE -ne 0) { throw "Build failed" }

$exe = Join-Path $build "bin\Nevada.exe"
# Deploy Qt runtime once (platform plugin, styles, MinGW runtime)
if (-not (Test-Path (Join-Path $build "bin\platforms\qwindows.dll"))) {
    windeployqt --no-translations --no-system-d3d-compiler --no-opengl-sw --no-angle --no-quick-import $exe | Out-Null
}
Write-Host "OK -> $exe" -ForegroundColor Green
if ($Run) { Start-Process $exe }
