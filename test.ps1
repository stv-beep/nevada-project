param([string]$Encoder="h264_nvenc")
$ErrorActionPreference="Stop"
if ($Encoder -notmatch '^[a-zA-Z0-9_]+$') { throw "Invalid encoder" }
$env:TEMP=$env:TMP=(New-Item -ItemType Directory -Force "$PSScriptRoot\build\tmp").FullName
$dir=(New-Item -ItemType Directory "$PSScriptRoot\build\test-$([guid]::NewGuid())").FullName
$exe="$PSScriptRoot\build\Release\bin\Nevada.exe"
$tools="$PSScriptRoot\deps\ffmpeg\bin"
& "$tools\ffmpeg.exe" -loglevel error -f lavfi -i testsrc2=size=3840x2160:rate=60 -f lavfi -i sine=frequency=440:sample_rate=48000 -t 1 -c:v libx264 -preset ultrafast -c:a aac "$dir\input.mp4"
if ($LASTEXITCODE) { throw "Failed to generate source" }
function Invoke-NevadaTest([string]$Arguments) {
    $process=Start-Process -FilePath $exe -WorkingDirectory $dir -WindowStyle Hidden -ArgumentList $Arguments -Wait -PassThru
    if ($process.ExitCode) { throw "Nevada $Arguments failed ($($process.ExitCode))" }
}
Invoke-NevadaTest "--ui-test input.mp4 window.png"
Invoke-NevadaTest "--smoke-test input.mp4 output.mp4 $Encoder"
$info = & "$tools\ffprobe.exe" -v error -show_streams -of json "$dir\output.mp4" | ConvertFrom-Json
$v=$info.streams[0]
if ($v.width -ne 3840 -or $v.height -ne 2160 -or $v.avg_frame_rate -ne "60/1" -or $v.nb_frames -ne "60" -or $info.streams[1].codec_name -ne "aac") {
    throw "Unexpected render format"
}
& "$tools\ffmpeg.exe" -v error -xerror -i "$dir\output.mp4" -f null -
if ($LASTEXITCODE) { throw "Output decode failed" }
Write-Host "OK 3840x2160 60 fps + AAC ($Encoder) -> $dir"
