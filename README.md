# Nevada Video Editor

**Version 0.3.1 · Windows x64 · Early development**

Nevada is a lightweight desktop video editor for cutting and mixing footage on a multitrack timeline. Its editing workflow and keyboard shortcuts are inspired by VEGAS Pro 19. You can trim linked video and audio, blend two shots by overlapping them, and export an MP4 at up to **3840 × 2160 at 60 fps**.

Nevada uses C++17, Qt Widgets and FFmpeg. It scales down the preview to reduce processing work and renders from the original media. The current interface is in Spanish.

![Nevada 0.3.0 showing a video preview, linked tracks, an audio waveform and a crossfade marked with an X](docs/nevada-0.3.0.png)

## What's new in 0.3.1

- Nevada decodes overlapping video tracks in parallel, prepares the next source ahead of playback and caps the preview at 960 × 540. The export still uses the original media.
- Compatible full-frame NV12 sources can now blend directly into the hardware encoder buffer. Other formats use the general compositor.
- Frame selection follows actual source timestamps. **Opciones → Suavizar huecos de vídeo de 50–65 fps** blends neighboring frames across short timing gaps of 30–90 ms in supported 8-bit footage. For sources averaging 50 to under 59 fps, it also blends samples that fall between exposures to reduce repeated frames. This is enabled by default, including for previously saved projects. Disable it if you see ghosting on fast motion. It cannot recover missing camera frames.
- The export progress dialog shows processing throughput. A render running below 60 frames per second can still produce a 60 fps file.

## Changes in 0.3.0

- **Automatic crossfades** blend the picture and sound where two consecutive clips partially overlap on the same track. An X marks the transition. Drag the second clip to change its duration.
- **Project compatibility** keeps automatic crossfades off when opening older projects. New projects start with them on. Press **Ctrl + Shift + X** to toggle the setting and save the project to keep your choice.
- **Version information** appears in the title bar and under **Ayuda → Acerca de Nevada**. The About dialog also lists the Qt and FFmpeg versions.

## Make your first edit

1. Open `build/Release/bin/Nevada.exe`. Keep the DLLs and subfolders beside the executable. If the executable is missing, see [Build from source](#build-from-source).
2. Drag a video onto the timeline. Alternatively, click **Importar…** and double-click a thumbnail to insert the clip at the playhead.
3. Press **Space** to play. Press **Enter** to pause at the current frame. Press **S** to split the clip, then drag a segment to move it.
4. Drag a side edge to trim or restore footage. Aligned edges in a group move together. Hold **Shift** while trimming to bypass snapping, or enable **Ignorar grupos** to edit one event independently.
5. Drag an upper corner handle to fade the picture or sound independently. To blend two shots, drag the start of the second shot over the end of the first.
6. Press **Ctrl + S** to save the project. Press **Ctrl + M** to choose an export preset, encoder, bitrate and output file.

A `.nevada` project is a JSON file that references the original media. Keep the source files in place. Nevada cannot open VEGAS `.veg` projects.

## Keyboard and mouse controls

| Action | Control |
| --- | --- |
| New, open, save, save as | Ctrl + N, Ctrl + O, Ctrl + S, Ctrl + Shift + S |
| Import media, render MP4 | Ctrl + Shift + I, Ctrl + M |
| Play or stop and return to the starting point | Space or F12 |
| Play or pause in place | Enter |
| Reverse, pause, forward | J, K, L. Repeat J or L to increase speed |
| Step one frame, jump to an edit or marker | Left / Right, Ctrl + Left / Right |
| Go to the start or end | Ctrl + Home / End |
| Split, delete, add a marker | S, Delete, M |
| Group, ungroup, ignore grouping | G, U, Ctrl + Shift + U |
| Trim start or end to the playhead | Alt + [ or Alt + ] |
| Select a time range, trim selected events to it | Drag across the ruler, Ctrl + T |
| Insert an audio or video track | Ctrl + Q, Ctrl + Shift + Q |
| Toggle looping, snapping, ripple delete | Q, F8, Ctrl + L |
| Toggle automatic crossfades | Ctrl + Shift + X |
| Zoom, scroll horizontally, scroll tracks | Wheel, Shift + wheel, Ctrl + wheel |
| Undo, redo | Ctrl + Z, Ctrl + Y |

The **M** and **S** buttons on a track header mute or solo that track. Waveforms are calculated in the background and shared between clips from the same source.

## Export and hardware support

Projects start at 1080p60. MP4 presets include 2160p60, 1080p60 and 1080p30, with optional stereo AAC audio. Drag across the ruler and select **Solo la selección de tiempo** to export just that range.

| Encoder | Current status |
| --- | --- |
| NVIDIA NVENC | H.264 export tested at 4K60 on a GeForce RTX 4070 |
| AMD AMF | Available when detected. Radeon hardware testing is pending |
| Intel Quick Sync | Available when detected. Hardware testing is pending |
| CPU | Use x264 for H.264 if hardware encoding is unavailable |

The export dialog probes hardware encoders at 1080p. Support at 4K depends on the GPU, driver and codec. The selected frame rate describes the output video. Export speed varies with the source material and timeline.

## Build from source

Close Nevada before rebuilding. The Windows build uses a portable toolchain under `deps/`, which is excluded from Git. A fresh clone needs the following directories before the build script will work.

| Directory | Required files |
| --- | --- |
| `deps/cmake/bin` | CMake 3.16 or later |
| `deps/ninja` | Ninja executable |
| `deps/mingw810_64/bin` | MinGW-w64 GCC 8.1 and runtime DLLs |
| `deps/Qt/5.15.2/mingw81_64` | Qt Core, Gui, Widgets, Concurrent and Windows platform plugins |
| `deps/ffmpeg` | FFmpeg 8 shared build with headers, runtime DLLs, MinGW import libraries, ffmpeg and ffprobe |

Run this command in PowerShell from the project root.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -Run
```

Omit `-Run` to build without launching. The script puts build files under `build/Release` and temporary files under `build/tmp`.

## Run the smoke test

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\test.ps1
```

The test generates one second of synthetic 4K60 video and audio, captures the editor window, checks linked trims, fades, splits, undo, crossfades and project serialization, then renders and decodes the MP4. It checks the resolution, frame rate, frame count and AAC stream. Results are saved in a new directory under `build/`.

The default encoder is `h264_nvenc`. Append `-Encoder libx264` for CPU encoding or `-Encoder h264_amf` for AMD.

## Measure an overlap

To check a 60 fps project, replace the example paths and start time below. The final argument is the sample duration in seconds. Use a new MP4 filename each time.

```powershell
Start-Process -FilePath .\build\Release\bin\Nevada.exe -ArgumentList '--benchmark "projects\example.nevada" 25 "build\sample.mp4" 3' -Wait -RedirectStandardError .\build\benchmark.log
Get-Content .\build\benchmark.log
```

This measures initial seeking, 960 × 540 composition, playback frames delivered to the Qt event loop with audio muted, and a 4K60 H.264 NVENC export. It does not measure physical display refresh. The export stage requires NVENC.

## Current limitations

- The editor implements a subset of VEGAS shortcuts. Custom key bindings and an effects panel are still pending.
- Automatic crossfades cover partial overlaps between neighboring clips. A clip placed entirely inside another does not trigger a crossfade.
- Preview audio plays at normal speed only. Large imports may pause the interface while thumbnails are generated.
- The smoke test checks short exports. Long projects and sustained 4K playback still need performance testing.
