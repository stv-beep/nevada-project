cmake_minimum_required(VERSION 3.16)
project(Nevada VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# All dependencies are portable and live in ./deps (see build.ps1)
set(NEVADA_DEPS "${CMAKE_SOURCE_DIR}/deps" CACHE PATH "Portable dependencies folder")
set(QT_DIR_HINT "${NEVADA_DEPS}/Qt/5.15.2/mingw81_64")
set(FFMPEG_DIR  "${NEVADA_DEPS}/ffmpeg" CACHE PATH "FFmpeg shared dev build")
list(APPEND CMAKE_PREFIX_PATH "${QT_DIR_HINT}")

find_package(Qt5 REQUIRED COMPONENTS Core Gui Widgets Concurrent)

add_library(ffmpeg INTERFACE)
target_include_directories(ffmpeg INTERFACE "${FFMPEG_DIR}/include")
foreach(lib avformat avcodec avutil swscale swresample)
    target_link_libraries(ffmpeg INTERFACE "${FFMPEG_DIR}/lib/lib${lib}.dll.a")
endforeach()

set(SOURCES
    src/main.cpp
    src/core/Types.h
    src/core/Project.h          src/core/Project.cpp
    src/media/MediaProbe.h      src/media/MediaProbe.cpp
    src/media/VideoDecoder.h    src/media/VideoDecoder.cpp
    src/media/AudioDecoder.h    src/media/AudioDecoder.cpp
    src/engine/Compositor.h     src/engine/Compositor.cpp
    src/engine/AudioMixer.h     src/engine/AudioMixer.cpp
    src/engine/AudioOutput.h    src/engine/AudioOutput.cpp
    src/engine/Playback.h       src/engine/Playback.cpp
    src/engine/Renderer.h       src/engine/Renderer.cpp
    src/ui/Theme.h              src/ui/Theme.cpp
    src/ui/MainWindow.h         src/ui/MainWindow.cpp
    src/ui/TimelineWidget.h     src/ui/TimelineWidget.cpp
    src/ui/PreviewWidget.h      src/ui/PreviewWidget.cpp
    src/ui/MediaPoolWidget.h    src/ui/MediaPoolWidget.cpp
    src/ui/RenderDialog.h       src/ui/RenderDialog.cpp
    src/ui/ProjectDialog.h      src/ui/ProjectDialog.cpp
)

add_executable(Nevada WIN32 ${SOURCES})
target_include_directories(Nevada PRIVATE src)
target_link_libraries(Nevada PRIVATE Qt5::Core Qt5::Gui Qt5::Widgets Qt5::Concurrent ffmpeg winmm)
target_compile_definitions(Nevada PRIVATE NEVADA_VERSION="${PROJECT_VERSION}" __STDC_CONSTANT_MACROS)
if(MINGW)
    target_compile_options(Nevada PRIVATE -Wall -Wno-deprecated-declarations)
endif()

set_target_properties(Nevada PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

# Copy FFmpeg runtime DLLs next to the executable
file(GLOB FFMPEG_DLLS "${FFMPEG_DIR}/bin/*.dll")
add_custom_command(TARGET Nevada POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${FFMPEG_DLLS} "$<TARGET_FILE_DIR:Nevada>"
)
