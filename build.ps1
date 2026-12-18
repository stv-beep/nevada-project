# Builds Nevada using ONLY the portable toolchain in .\deps (nothing installed on C:)
#   .\build.ps1            -> Release build
#   .\build.ps1 -Debug     -> Debug build
#   .\build.ps1 -Run       -> build and launch
param([switch]$Debug, [switch]$Run, [switch]$Clean, [ValidatePattern('^[a-zA-Z0-9_-]+$')][string]$BuildFolder, [string]$FFmpegRoot)

$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
$env:TEMP = $env:TMP = (New-Item -ItemType Directory -Force -Path "$root\build\tmp").FullName
$deps = Join-Path $root "deps"
$qt   = Join-Path $deps "Qt\5.15.2\mingw81_64"
$ffmpeg = if ($FFmpegRoot) { (Resolve-Path -LiteralPath $FFmpegRoot).Path } else { Join-Path $deps "ffmpeg" }
$env:PATH = "$deps\mingw810_64\bin;$deps\cmake\bin;$deps\ninja;$qt\bin;$env:SystemRoot\System32;$env:SystemRoot"

$type  = if ($Debug) { "Debug" } else { "Release" }
$build = Join-Path $root "build\$(if ($BuildFolder) { $BuildFolder } else { $type })"
if ($Clean) { $cleanArgs = @("--clean-first") } else { $cleanArgs = @() }

cmake -S $root -B $build -G Ninja "-DCMAKE_BUILD_TYPE=$type" `
      -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ "-DFFMPEG_DIR=$ffmpeg"
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed" }

cmake --build $build --parallel 6 @cleanArgs
if ($LASTEXITCODE -ne 0) { throw "Build failed" }

$exe = Join-Path $build "bin\Nevada.exe"
$bin = Join-Path $build "bin"
foreach ($folder in "platforms","imageformats") {
    New-Item -ItemType Directory -Force -Path "$bin\$folder" | Out-Null
}
Copy-Item "$qt\plugins\platforms\qwindows.dll" "$bin\platforms"
Copy-Item "$qt\plugins\imageformats\*.dll" "$bin\imageformats"
foreach ($module in "Core","Gui","Widgets","Concurrent") {
    Copy-Item "$qt\bin\Qt5$module.dll" $bin
}
foreach ($dll in "libgcc_s_seh-1.dll","libstdc++-6.dll","libwinpthread-1.dll") {
    Copy-Item "$deps\mingw810_64\bin\$dll" $bin
}
Copy-Item "$ffmpeg\bin\ffmpeg.exe" $bin
Write-Host "OK -> $exe" -ForegroundColor Green
if ($Run) { Start-Process -FilePath $exe }
