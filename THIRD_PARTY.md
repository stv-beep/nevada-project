# Third-party software

The Windows x64 download includes the shared FFmpeg and Qt libraries and the MinGW runtime. Each dependency retains its own license. The `licenses` directory in the download contains the GPL, LGPL and MinGW runtime license notices.

## FFmpeg

This release uses the LGPL shared Windows x64 build **n8.1.4-42-g989534991c-20261217**, with the original DLLs and `ffmpeg.exe` from the vendor archive. The archive SHA-256 is `330d6bb675635c53b0299469906856aa063ee1fc353b285898003f571ee6d2db`.

- [FFmpeg source at revision 989534991c](https://github.com/FFmpeg/FFmpeg/commit/989534991c)
- [Build scripts and dependency recipes at revision 0b392d4](https://github.com/FFmpeg-Builds/FFmpeg-Builds/commit/0b392d4)
- [Upstream build and checksum](https://github.com/FFmpeg-Builds/FFmpeg-Builds/releases/tag/autobuild-2026-12-17-12-44)
- [FFmpeg license information](https://ffmpeg.org/legal.html)

The component recipes identify the source and build options for the libraries included in the FFmpeg binaries, including OpenH264 and SVT-AV1. The published Nevada build uses OpenH264 for CPU H.264 export. The GPL builds of FFmpeg include additional encoders such as x264 and x265.

## Qt and MinGW runtime

- [Qt 5.15.2 source](https://download.qt.io/archive/qt/5.15/5.15.2/single/)
- [Qt license information](https://www.qt.io/development/open-source-lgpl-obligations)
- [GCC 8.1.0 source](https://gcc.gnu.org/pub/gcc/releases/gcc-8.1.0/)
- [MinGW-w64 6.0.0 source](https://sourceforge.net/projects/mingw-w64/files/mingw-w64/mingw-w64-release/mingw-w64-v6.0.0.tar.bz2/download)

Nevada loads the shared libraries from its application folder. Extract the ZIP to a writable folder if you want to test a modified compatible build of a library. Close Nevada before replacing its DLLs.
