#pragma once
#include "core/Types.h"
#include <QImage>
#include <QString>

struct AVFormatContext;
struct AVCodecContext;
struct AVFrame;
struct AVPacket;
struct SwsContext;
struct AVBufferRef;

// Sequential-friendly FFmpeg video decoder with seeking and optional
// hardware decoding (D3D11VA works on NVIDIA, AMD and Intel).
class VideoDecoder {
public:
    VideoDecoder();
    ~VideoDecoder();
    VideoDecoder(const VideoDecoder&) = delete;
    VideoDecoder& operator=(const VideoDecoder&) = delete;

    bool open(const QString& path, bool hwAccel);
    void close();
    bool isOpen() const { return m_fmt != nullptr; }
    bool usingHardware() const { return m_hwActive; }

    // Returns the decoded (software) frame that covers source time t.
    // The frame stays valid until the next call. nullptr on failure.
    AVFrame* decodedFrameAt(Time t);

    // Convenience: decoded frame scaled to w x h as QImage (Format_ARGB32).
    QImage frameAt(Time t, int w, int h);

    // Scale the current decoded frame into dst (dst must be allocated: format/width/height/data).
    bool scaleInto(AVFrame* src, AVFrame* dst);

    int width() const;
    int height() const;

private:
    bool seekTo(Time t);
    int decodeNext();  // 0 = got frame, <0 error/EOF
    Time framePts(AVFrame* f) const;

    AVFormatContext* m_fmt = nullptr;
    AVCodecContext* m_ctx = nullptr;
    AVBufferRef* m_hwDevice = nullptr;
    AVFrame* m_frame = nullptr;     // raw (may be hw)
    AVFrame* m_swFrame = nullptr;   // transferred from hw
    AVFrame* m_cur = nullptr;       // current software frame (owned ref)
    AVPacket* m_pkt = nullptr;
    SwsContext* m_sws = nullptr;
    int m_stream = -1;
    bool m_hwActive = false;
    bool m_eof = false;
    bool m_hasCur = false;
    Time m_curPts = 0;
    Time m_frameDur = 16666;
    Time m_startTime = 0;
};
