param([string]$Encoder="h264_nvenc", [ValidatePattern('^[a-zA-Z0-9_-]+$')][string]$BuildFolder="Release")
$ErrorActionPreference="Stop"
if ($Encoder -notmatch '^[a-zA-Z0-9_]+$') { throw "Invalid encoder" }
$env:TEMP=$env:TMP=(New-Item -ItemType Directory -Force "$PSScriptRoot\build\tmp").FullName
$dir=(New-Item -ItemType Directory "$PSScriptRoot\build\test-$([guid]::NewGuid())").FullName
$exe="$PSScriptRoot\build\$BuildFolder\bin\Nevada.exe"
$tools="$PSScriptRoot\deps\ffmpeg\bin"
& "$tools\ffmpeg.exe" -loglevel error -f lavfi -i testsrc2=size=3840x2160:rate=60 -f lavfi -i sine=frequency=440:sample_rate=48000 -t 1 -c:v libx264 -preset ultrafast -c:a aac "$dir\input.mp4"
if ($LASTEXITCODE) { throw "Failed to generate source" }
& "$tools\ffmpeg.exe" -loglevel error -f lavfi -i color=red:size=320x180:rate=60:duration=1 -f lavfi -i color=blue:size=320x180:rate=60:duration=1 -map 0:v -c:v libx264 "$dir\camera-red.mp4" -map 1:v -c:v libx264 "$dir\camera-blue.mp4"
if ($LASTEXITCODE) { throw "Failed to generate multicam sources" }
function Invoke-NevadaTest([string]$Arguments, [string]$WorkingDirectory=$dir) {
    $process=Start-Process -FilePath $exe -WorkingDirectory $WorkingDirectory -WindowStyle Hidden -ArgumentList $Arguments -Wait -PassThru
    if ($process.ExitCode) { throw "Nevada $Arguments failed ($($process.ExitCode))" }
}
Invoke-NevadaTest "--ui-test input.mp4 window.png"
$queued = @(
    @{ Path = 'queue-4k.mp4'; Width = 3840; Height = 2160; Rate = '60/1'; Frames = 12 }
    @{ Path = 'queue-short.mp4'; Width = 1080; Height = 1920; Rate = '30/1'; Frames = 9 }
)
foreach ($job in $queued) {
    $streams = (& "$tools\ffprobe.exe" -v error -show_streams -of json (Join-Path $dir $job.Path) | ConvertFrom-Json).streams
    $v = $streams[0]
    if ($v.width -ne $job.Width -or $v.height -ne $job.Height -or $v.avg_frame_rate -ne $job.Rate -or
        [int]$v.nb_frames -ne $job.Frames -or $streams[1].codec_name -ne "aac") {
        throw "Unexpected queued export format in $($job.Path)"
    }
}
Write-Host "OK queued 4K60, Shorts, and cover"
$proxy=Get-ChildItem "$dir\data\proxies" -Filter *.mp4 | Select-Object -First 1
if (!$proxy) { throw "Missing 4K proxy" }
$streams=(& "$tools\ffprobe.exe" -v error -show_streams -of json $proxy.FullName | ConvertFrom-Json).streams
if ($streams.Count -ne 1 -or $streams[0].width -ne 960 -or $streams[0].height -ne 540 -or $streams[0].nb_frames -ne "60") {
    throw "Unexpected proxy format"
}
$backup=Get-ChildItem "$dir\data\recovery" -Filter *.nevada | Select-Object -First 1
$project=Get-Content $backup.FullName -Raw -Encoding UTF8 | ConvertFrom-Json
if ($project.tracks.Count -ne 2 -or $project.recoveryCursor -ne 500000 -or
    (Get-Item -LiteralPath $project.media[0].path).FullName -ne (Join-Path $dir "input.mp4")) {
    throw "Invalid recovery project"
}
$english=(New-Item -ItemType Directory -Path "$dir\english").FullName
New-Item -ItemType Directory -Path "$english\data" | Out-Null
Copy-Item -LiteralPath "$dir\data\settings.ini" -Destination "$english\data\settings.ini"
Copy-Item -LiteralPath "$dir\input.mp4" -Destination "$english\input.mp4"
Copy-Item -LiteralPath "$dir\camera-red.mp4","$dir\camera-blue.mp4" -Destination $english
Invoke-NevadaTest "--ui-test input.mp4 window.png en" $english
if (!(Select-String -LiteralPath "$english\data\settings.ini" -SimpleMatch "language=es")) {
    throw "Language preference did not switch back to Spanish"
}
Invoke-NevadaTest "--smoke-test input.mp4 output.mp4 $Encoder"
$info = & "$tools\ffprobe.exe" -v error -show_streams -of json "$dir\output.mp4" | ConvertFrom-Json
$v=$info.streams[0]
if ($v.width -ne 3840 -or $v.height -ne 2160 -or $v.avg_frame_rate -ne "60/1" -or $v.nb_frames -ne "60" -or $info.streams[1].codec_name -ne "aac") {
    throw "Unexpected render format"
}
& "$tools\ffmpeg.exe" -v error -xerror -i "$dir\output.mp4" -f null -
if ($LASTEXITCODE) { throw "Output decode failed" }
$samples=Get-ChildItem -LiteralPath $dir -Filter 'output.mp4.*.mp4'
if ($samples.Count -ne 6) { throw "Missing vertical or square samples" }
foreach ($sample in $samples) {
    if ($sample.Name -notmatch 'output\.mp4\.(\d+)x(\d+)-(\d+)\.mp4$') { throw "Unexpected sample name" }
    $w=[int]$Matches[1]; $h=[int]$Matches[2]; $rate=[int]$Matches[3]
    $streams=(& "$tools\ffprobe.exe" -v error -show_streams -of json $sample.FullName | ConvertFrom-Json).streams
    $v=$streams[0]
    if ($v.width -ne $w -or $v.height -ne $h -or $v.avg_frame_rate -ne "$rate/1" -or [int]$v.nb_frames -ne ($rate/5) -or $streams[1].codec_name -ne "aac") {
        throw "Unexpected format in $sample"
    }
    Write-Host "OK ${w}x${h} $rate fps + AAC"
}
Write-Host "OK 3840x2160 60 fps + AAC ($Encoder) -> $dir"
& "$tools\ffmpeg.exe" -v error -display_rotation 90 -i "$dir\input.mp4" -map 0:v:0 -c copy "$dir\portrait.mp4"
if ($LASTEXITCODE) { throw "Failed to write portrait orientation metadata" }
& "$tools\ffmpeg.exe" -v error -i "$dir\portrait.mp4" -vf scale=216:384 -frames:v 1 -update 1 "$dir\upright.png"
if ($LASTEXITCODE) { throw "Failed to create upright reference" }
Invoke-NevadaTest "--orientation-test portrait.mp4 upright.png portrait-export.mp4 $Encoder input.mp4"
Write-Host "OK portrait display orientation and manual Pan/Crop rotation"
