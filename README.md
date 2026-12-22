# Nevada Video Editor

**English** · [Español](README.es.md)

<img src="assets/logo.svg" alt="Nevada Video Editor" width="440">

**Version 0.8.4 · Windows x64 · Early development**

Download the portable Windows build from [GitHub Releases](https://github.com/stv-beep/nevada-project/releases). Extract the entire ZIP into a writable folder and run `Nevada.exe`.

Nevada is a lightweight desktop video editor for cutting and mixing footage on a multitrack timeline. Its editing workflow and keyboard shortcuts are inspired by VEGAS Pro 19. You can trim linked video and audio, blend two shots by overlapping them, and export an MP4 at up to **3840 × 2160 at 60 fps**.

Nevada uses C++17, Qt Widgets and FFmpeg. It scales down the preview to reduce processing work and renders from the original media. The interface is available in Spanish and English. Choose **Options → Language / Idioma**, then reopen Nevada. The preference is stored in `data/settings.ini` beside the executable. Native file dialogs follow the Windows language.

Project artwork is available as a [transparent horizontal logo](assets/logo.png), a [vector symbol](assets/icon.svg) and a [promotional banner](assets/banner.png).

![Nevada 0.4.1 showing a continuous strip of video thumbnails, linked audio and track handles](docs/nevada-0.4.1.png)

## Saved export presets and timeline markers

Configure the export dialog and choose **Save Preset…** to reuse those settings in other projects. Presets store the format, framing, encoder, bitrate, quality profile, and audio and decoding options. The destination and time selection are chosen for each export. If the saved encoder is unavailable, choose an available one before exporting.

Open **Insert → Markers** to name, rename, and delete markers. Press **M** to add a numbered marker at the playhead. Double-click a marker in the panel to jump to it, or use **Ctrl + Shift + Left / Right** to go to the previous or next marker. Markers are saved with the project.

## Stereo master meter

Nevada shows left and right master peaks in dBFS beside the preview while playing at normal speed. The **CLIP** indicator lights when the mix exceeds 0 dBFS and stays lit after playback stops. After adjusting the clip or track volume, click **CLIP** to clear it and play the section again.

Drag the volume slider beside **M** and **S** on an audio track to adjust its level from −60 to +24 dB. **0 dB** keeps the original level and a positive value boosts all clips on the track. Right-click the track header for **Track Volume…**, which accepts an exact value, or **Reset Track Volume** to return to 0 dB.

## Color correction per clip

Right-click a video or still-image clip and choose **Color Correction…** to adjust **Exposure**, **Contrast**, **Saturation**, and **Temperature**. The preview updates as you move the sliders. Use the timeline slider to check another frame or **Show Original** to compare. **Apply** saves the correction with that clip and includes it in exports. You can undo the edit or use **Reset All** in the dialog.

Choose **Copy Color Correction** on the source clip. To apply it to several clips, Ctrl-click to select them, then right-click one of them and choose **Paste Color Correction**. One undo restores the previous color on all the affected clips. You can still adjust each clip separately.

## Changes in 0.8.0

Add a text clip from **Edit → Add Text…** at the playhead or right-click a video track to place it at the clicked time. The new clip is five seconds long. If the chosen track already has a clip in that range, Nevada adds a **Titles** track above it.

- Enter one or more lines and choose the font, size, weight, text color, outline and shadow. Drag across the editor preview to position the text, or set X and Y as percentages of the frame.
- Right-click the title and choose **Edit Text…** to make changes. Move, split, trim or fade it with the regular timeline controls.
- Titles are saved inside the project and exported with the video or cover image. Fonts come from the computer that opens the project. Text stays in a fixed position during each clip, with fades available at the clip edges.

## Changes in 0.7.0

Choose **9:16 · Shorts**, **1:1 · Square** or **16:9 · Horizontal** above the preview to edit in the target aspect ratio. The project saves this choice. **Ctrl + Z** undoes a format change.

Nevada reads rotation metadata from phone videos, so portrait clips appear upright in previews and exports. Choose **9:16 · Shorts** if the project canvas should also be vertical.

- **Fill** fills the canvas with a centered crop. This is the default when switching to vertical or square. Use **Pan/Crop** on a clip to move the subject into view.
- **Fit** keeps the entire picture visible. Uncovered areas show lower tracks or black.

Press **Ctrl + M** to check the frame at the playhead and choose an export preset. Changing the format or framing in this dialog only affects the export.

| Output | Dimensions | Frame rate |
| --- | --- | --- |
| Vertical MP4 for Shorts | 1080 × 1920 or 2160 × 3840 | 30 or 60 fps at 1080 wide, 60 fps at 2160 wide |
| Square MP4 | 1080 × 1080 or 2160 × 2160 | 30 or 60 fps at 1080 wide, 60 fps at 2160 wide |
| Album cover PNG | 3000 × 3000 | Single frame at the playhead |
| Landscape MP4 | 1920 × 1080 or 3840 × 2160 | 30 or 60 fps at 1080p, 60 fps at 2160p |

For an album cover, position the playhead on the desired image, choose **Cover · 1:1** and save the PNG. The export uses the original media. Enlarging a small source cannot recover missing detail.

![Vertical export preview and framing controls](docs/shorts-0.7.0.png)

## Photo sequences and timelapse

1. Put the photos in one folder and set the playhead where you want the timelapse to begin.
2. Choose **File → Import Photo Sequence…**, select the folder, and enter the number of frames per photo. Nevada orders filenames numerically (`frame1`, `frame2`, `frame10`) and places the photos back to back on a new video track. **Ctrl + Z** undoes the entire import.
3. Use **1** frame per photo for the shortest duration. At 60 fps, 600 photos make a 10-second timelapse. Export at the project frame rate to retain every photo in a one-frame sequence.

The duration is also used for still images you add later. Change it from **Options → New Still Image Duration…**. Clips already on the timeline keep their existing durations.

## Multicam editing

1. Align two or three video takes on separate video tracks. Use the track audio controls to set the mix you want to hear.
2. Hold **Ctrl** and click each video clip. Choose **Edit → Multicam Editing…** or click **Multicam** in the toolbar. Camera numbers follow the timeline track order, from top to bottom.
3. Use **Space** to play or pause. Press **1**, **2**, or **3**, or click a camera preview to cut at the current frame. The position slider lets you review the cuts or make a switch on a specific frame.
4. Choose **Apply Cuts** to keep the chosen angle at each point of the shared range. Camera 1 is used at the start unless you select another. Nevada creates regular video clips you can trim on the timeline. Audio clips and video outside the shared range are preserved. **Ctrl+Z** restores the original takes.

## Changes in 0.6.0

**Pan/Crop** lets you reframe a video or still image and animate it over time. Click the crop icon near the lower-right corner of a clip, or choose **Pan/Crop…** from its context menu. The dialog shows the selected clip in isolation. Apply the edit to see it over the other tracks.

![Pan/Crop with zoom, positioning, edge cropping and keyframe controls](docs/pan-crop-0.6.0.png)

### Animate a zoom

Hold **Ctrl** and drag the image sideways in **Pan/Crop** to rotate the clip around its center. Drag right to turn clockwise or left to turn counterclockwise. Use **Rotation** to enter an exact angle. Use one key for a fixed angle, or set different angles at different times to animate the turn.

1. Move the dialog slider to the first frame and click **Add Keyframe** to keep the initial framing.
2. Move to a later frame. Use the wheel to zoom and drag the image to position it. Changing a value adds or updates a keyframe at the slider position.
3. Scrub between the two frames to check the linear interpolation. Choose a time from the dropdown to revisit a keyframe. **Delete Keyframe** removes that key and **Reset All** clears the entire animation.
4. Choose **Apply** to save the edit as one undo step or **Cancel** to discard it.

One keyframe sets a constant framing. Outside the keyed range the nearest key is held. Cuts and trims keep keys aligned with the source footage. Zoom ranges from 10% to 800%. X and Y are percentages of the output frame. Each edge can be cropped by up to 49% of the source. Cropped areas reveal lower tracks or black.

Transformed frames use software compositing before encoding, which can slow down 4K exports. Unmodified full-frame clips retain the optimized paths.

## Changes in 0.5.0

- **Clip volume and opacity** — Drag the gold line on audio or the blue line on video down to reduce the level. Drag up to restore it. The audio readout also shows the change in decibels. Linked audio and video stay linked and have independent levels.
- **Precise adjustments** — Right-click a clip to enter a percentage from 0 to 100 or reset its level. This also works on clips too narrow to show a line. Each drag adds one undo step.
- The timeline updates as you drag. Release to apply the level to preview and export. Levels are saved in the project and combine with fades.

## Changes in 0.4.2

Click the video or audio of a linked clip and press **U**. Only the part you clicked stays selected, so you can immediately move or delete it independently. Other clips stay linked. With multiple clips selected, **U** targets the last part you clicked. An empty selection or **Ctrl+A** alone leaves all links intact. **Ctrl+Z** restores the link if used immediately after **U**.

## What's new in 0.4.1

- **Track priority** — Drag a track header up or down. A blue line marks the destination. Hold near the top or bottom of the timeline to scroll. Higher video tracks appear in front of lower ones in both the preview and the export. Reordering audio tracks preserves the mix.
- **Track colors** — Nevada assigns an initial color to each track. Right-click a track header and choose **Track Color…** to change it. Right-click a linked clip and choose **Match Linked Track Colors** to apply its track color to the linked audio or video tracks. Colors follow tracks when reordered and are saved with the project.
- **Track menu** — Right-click a track header or its lane to add a video or audio track, rename, move, mute, solo or delete the selected track. Deleting a track removes its events from the timeline. Ctrl + Z restores them.
- **Timeline thumbnails** — The timeline now fits roughly twice as many thumbnails across the same width. Nevada loads the visible area first, then prepares images on both sides. A nearby cached frame can appear briefly while the requested frame loads.

## Changes in 0.4.0

- **Add tracks** with **+ Video** or **+ Audio** in the toolbar. New video tracks appear at the top and new audio tracks at the bottom. The timeline scrolls to the new track.
- **Move clips between tracks** by dragging the body of an event to another track of the same type. Linked audio and video move together in time. Moving the picture up or down leaves its audio on its existing track. Ctrl + Z undoes the entire drag.
- **Navigate the timeline** with background thumbnails, animated zoom around the pointer and middle-button dragging. Scroll over the track headers to move vertically.
- **Choose preview quality** above the monitor. Auto fits the panel up to 540p. Fixed modes offer 360p, 540p, 720p and 1080p. The FPS counter measures newly painted video frames each second during playback.
- **Recover unsaved work** after an unexpected shutdown. Nevada writes a separate recovery file every 30 seconds if the edit has changed.

### Editing 4K footage

Leave **Proxies 4K** enabled to generate smaller H.264 copies in the background. Nevada processes one source at a time, keeping the longer side at 960 pixels. The status bar shows progress. You can edit the originals immediately. If a proxy finishes during playback, pause to switch to it.

Auto, 360p and 540p use available proxies. Choose 720p or 1080p to inspect the originals. Audio and final exports always use the source files.

The cache lives in `data/proxies/` beside `Nevada.exe`. Each proxy is limited to about 768 MB. Nevada skips generation when the drive has less than 1 GiB free and uses the original if generation fails. Cached proxies are reusable across sessions. To reclaim space, close Nevada and remove the generated MP4 files in that folder.

### Recovering a project

When Nevada can't find a source file, choose **Search Folder…** and select the new location. Nevada searches the folder and its subfolders for the missing filenames. Use **Choose File…** for renamed files or when several files share the same name. Save the project to keep the updated paths.

After a crash, accept the recovery prompt or choose **File → Recover autosave…**. The recovered edit opens as an unsaved project with the playhead restored. Use **Ctrl + S** to choose a destination. **File → Create recovery copy** updates the current session's recovery file immediately.

Recovery files live in `data/recovery/` beside the executable. A normal save or an intentional discard clears the current session's backup. A recovered crash file is kept with a `restored-` prefix. Keep the original media available.

## Changes in 0.3.1

- Nevada decodes overlapping video tracks in parallel, prepares the next source ahead of playback and uses a 960 × 540 cap in Auto mode. The export still uses the original media.
- Compatible full-frame NV12 sources can now blend directly into the hardware encoder buffer. Other formats use the general compositor.
- Frame selection follows actual source timestamps. **Options → Smooth 50–65 fps Video Gaps** blends neighboring frames across short timing gaps of 30–90 ms in supported 8-bit footage. For sources averaging 50 to under 59 fps, it also blends samples that fall between exposures to reduce repeated frames. Smoothing starts off in new projects and in older files without a saved preference. Projects with a saved preference keep it.
- The export progress dialog shows processing throughput. A render running below 60 frames per second can still produce a 60 fps file.

## Changes in 0.3.0

- **Automatic crossfades** blend the picture and sound where two consecutive clips partially overlap on the same track. An X marks the transition. Drag the second clip to change its duration.
- **Project compatibility** keeps automatic crossfades off when opening older projects. New projects start with them on. Press **Ctrl + Shift + X** to toggle the setting and save the project to keep your choice.
- **Version information** appears in the title bar and under **Help → About Nevada**. The About dialog also lists the Qt and FFmpeg versions.

## Make your first edit

1. Open `build/Release/bin/Nevada.exe`. Keep the DLLs and subfolders beside the executable. If the executable is missing, see [Build from source](#build-from-source).
2. Drag a video onto the timeline. Alternatively, click **Import…** and double-click a thumbnail to insert the clip at the playhead.
3. Press **Space** to play. Press **Enter** to pause at the current frame. Press **S** to split the clip, then drag a segment to move it.
4. Drag a side edge to trim or restore footage. Aligned edges in a group move together. Hold **Shift** while trimming to bypass snapping, or enable **Ignore Groups** to edit one event independently.
5. Drag an upper corner handle to fade the picture or sound independently. To blend two shots, drag the start of the second shot over the end of the first.
6. Press **Ctrl + S** to save the project. Press **Ctrl + M** to choose an export preset, encoder, bitrate and output file.

To insert onto a new track, drop the media below the existing tracks or hold **Shift** while dropping it anywhere on the timeline. You can also right-click an item in **Project Media** and choose **Insert on New Track** to place it at the playhead. A video with audio creates two linked clips on new tracks.

A `.nevada` project references the original media. Open it with **Ctrl + O**, or use **Open with** in Windows Explorer and select the current `Nevada.exe`. If a source file has moved, select its new location when prompted and save the project to keep the updated path. Nevada cannot open VEGAS `.veg` projects.

## Keyboard and mouse controls

| Action | Control |
| --- | --- |
| New, open, save, save as | Ctrl + N, Ctrl + O, Ctrl + S, Ctrl + Shift + S |
| Import media, export MP4 or PNG | Ctrl + Shift + I, Ctrl + M |
| Play or stop and return to the starting point | Space or F12 |
| Play or pause in place | Enter |
| Reverse, pause, forward | J, K, L. Repeat J or L to increase speed |
| Step one frame, jump to an edit or marker | Left / Right, Ctrl + Left / Right |
| Go to the start or end | Ctrl + Home / End |
| Split, delete, add a marker | S, Delete, M |
| Group selected events | G |
| Detach the active event from its group | U |
| Toggle ignoring groups across the timeline without removing links | Ctrl + Shift + U |
| Trim start or end to the playhead | Alt + [ or Alt + ] |
| Move the playhead or scrub the preview | Drag the playhead line or click or drag in the ruler |
| Select a time range, trim selected events to it | Shift + drag across the ruler, Ctrl + T |
| Reorder a track, open track options | Drag its header, right-click its lane |
| Insert an audio or video track | Ctrl + Q, Ctrl + Shift + Q |
| Toggle looping, snapping, ripple delete | Q, F8, Ctrl + L |
| Pan horizontally, scroll tracks vertically | Middle-button drag, wheel over track headers |
| Toggle automatic crossfades | Ctrl + Shift + X |
| Zoom, scroll horizontally, scroll tracks | Wheel, Shift + wheel, Ctrl + wheel |
| Undo, redo | Ctrl + Z, Ctrl + Y |

The **M** and **S** buttons on a track header mute or solo that track. Waveforms are calculated in the background and shared between clips from the same source.

## Export and hardware support

Choose **Add to Queue…** in the export dialog to save a job with its destination, format, framing, and time selection or cover frame. You can close the dialog, set a different range or move the playhead, then add another job. Open **File → Export Queue…** and choose **Start Queue** to export in order. The queue stays available while Nevada is open. Cancelling leaves the unfinished jobs in the queue. Choose a new filename for each queued output.

Projects start at 1080p60. MP4 exports support optional stereo AAC audio. Hold **Shift** and drag across the ruler, then select **Time Selection Only** to export just that range.

The export dialog offers **Standard Quality** and **Fast**. The fast profile uses a faster encoder preset at the chosen dimensions, frame rate and bitrate. It can reduce detail at the same bitrate. For files played locally, turn off **Optimize MP4 for Web Playback** to skip moving the MP4 index to the front of the file.

During export, Nevada shows elapsed time, estimated time remaining, processing speed and the final MP4 writing phase. CPU usage is Nevada's share of the total CPU capacity. GPU usage is the busiest available GPU engine for the Nevada process. Encode and decode usage are shown when exposed by Windows. The remaining estimate uses recent throughput and can change as the timeline gets more or less complex.

An orange marker and timeline timecode show the most recently processed frame. **Overlap** appears when the compositor uses multiple visible video layers. An opaque full-frame clip can cover other clips at the same time and count as a single layer. **CPU composition** identifies frames that use the general image compositor, even if a hardware encoder writes the video.

The general compositor prepares up to three video layers concurrently during export and paints them in track order. This can speed up projects with visible overlays and Pan/Crop. In a three-second 4K60 test with three HEVC layers and two Pan/Crop transforms, the measured baseline was 20.7 seconds. Two runs after the change took 13.3 and 19.5 seconds on an RTX 4070 using the same H.264 NVENC settings. The resulting MP4 files were byte-identical.

For UHD-sized exports, the compositor also splits the final RGB-to-YUV conversion across four threads. A separate comparison on the same three-second section at 4K60 with H.264 NVENC took 19.0–20.2 seconds before this change and 15.4–16.9 seconds after it. The MP4 files were byte-identical across those runs.

| Encoder | Current status |
| --- | --- |
| NVIDIA NVENC | H.264 export tested at 4K60 on a GeForce RTX 4070 |
| AMD AMF | Available when detected |
| Intel Quick Sync | Available when detected. Hardware testing is pending |
| CPU | Use OpenH264 for H.264 in the portable download. x264 is available with an FFmpeg build that includes it. |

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

The portable download uses the FFmpeg build listed in [third-party software](THIRD_PARTY.md). Extract the FFmpeg archive into a folder, then pass that folder to `build.ps1 -FFmpegRoot <folder> -BuildFolder ReleaseLGPL`. Use a separate build folder when switching between FFmpeg builds. The files in `build/ReleaseLGPL/bin` contain the runtime.

## License

Nevada is licensed under the GNU General Public License, version 3 or later (GPL-3.0-or-later). See [LICENSE](LICENSE) and [third-party software](THIRD_PARTY.md).

## Run the smoke test

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\test.ps1
```

The test generates one second of synthetic 4K60 video and audio, verifies the proxy, restores an autosave, captures the editor window, checks track creation, movement, linked trims, fades, splits, undo, crossfades and project serialization, then renders and decodes the MP4. It checks the resolution, frame rate, frame count and AAC stream. It also checks Pan/Crop keyframes across a split and samples the preview and decoded export for the expected framing. It exports all six vertical and square video presets and checks the square PNG dimensions. Results are saved in a new directory under `build/`.

The default encoder is `h264_nvenc`. Append `-Encoder libx264` for CPU encoding or `-Encoder h264_amf` for AMD.

## Measure an overlap

To check a 60 fps project, replace the example paths and start time below. The final argument is the sample duration in seconds. Use a new MP4 filename each time.

```powershell
Start-Process -FilePath .\build\Release\bin\Nevada.exe -ArgumentList '--benchmark "projects\example.nevada" 25 "build\sample.mp4" 3' -Wait -RedirectStandardError .\build\benchmark.log
Get-Content .\build\benchmark.log
```

This measures initial seeking, 960 × 540 composition, playback frames delivered to the Qt event loop with audio muted, and a 4K60 H.264 NVENC export. It does not measure physical display refresh. The export stage requires NVENC.

Nevada 0.8.2 prepares up to three layers concurrently during playback. In two runs of a three-second section with three 4K HEVC clips and two Pan/Crop transforms, the 960 × 540 preview delivered 165 and 180 of 180 frames. The serial playback baseline delivered 92 and 103 frames. The exports matched byte for byte.

Use `--benchmark-render "projects\example.nevada" 0 "build\sample.mp4" 15 normal` to measure the export alone and log CPU and GPU samples. The log reports wall time spent preparing frames, converting output color, encoding and writing video, and processing audio. It also breaks down general RGB composition. Those per-layer times can overlap across threads. Choose `fast` to measure the faster encoding profile or `no-faststart` to measure standard encoding without the final MP4 rearrangement. Use a fresh output filename for each run.

## Current limitations

- The editor implements a subset of VEGAS shortcuts. Custom key bindings and an effects panel are still pending.
- Automatic crossfades cover partial overlaps between neighboring clips. A clip placed entirely inside another does not trigger a crossfade.
- Preview audio plays at normal speed only. Large imports may pause the interface while thumbnails are generated.
- The smoke test checks short exports. Long projects and sustained 4K playback still need performance testing.
