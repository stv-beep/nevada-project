#pragma once
#include "core/Project.h"
#include <QImage>

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/avutil.h>
}

namespace MediaProbe {
// Fills a MediaInfo from a file on disk. Returns false if the file can't be used.
bool probe(const QString& path, MediaInfo& out, QString* error = nullptr);
bool isImageFile(const QString& path);
// Small thumbnail of the first video frame (or the image itself)
QImage thumbnail(const MediaInfo& m, int w, int h);
QString ffmpegErr(int code);
}
