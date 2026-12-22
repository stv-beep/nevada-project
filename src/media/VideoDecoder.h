#pragma once
#include "core/Types.h"
#include <QImage>
#include <QString>

struct AVFormatContext;
struct AVCodecContext;
struct AVFrame;
struct AVPacket;
struct AVCodecParameters;
struct SwsContext;
struct AVBufferRef;

struct VideoOrientation {
    int clockwise = 0;
    bool mirror = false;
    bool swapsAxes() const { return clockwise == 90 || clockwise == 270; }
    bool isIdentity() const { return clockwise == 0 && !mirror; }
    static VideoOrientation fromCodec(const AVCodecParameters* parameters);
};

// Sequential-friendly FFmpeg video decoder with seeking and optional
// hardware decoding (D3D11VA works on NVIDIA, AMD and Intel).
class VideoDecoder {
public:
    VideoDecoder();
    ~VideoDecoder();
    VideoDecoder(const VideoDecoder&) = delete;
    VideoDecoder& operator=(const VideoDecoder&) = delete;

    bool open(const QString& path, bool hwAccel, int threads=0);
    void close();
    bool isOpen() const { return m_fmt != nullptr; }
    bool usingHardware() const { return m_hwActive; }

    // Returns the decoded (software) frame that covers source time t.
    // The frame stays valid until the next call. nullptr on failure.
    AVFrame* decodedFrameAt(Time t);
    void setSeekThreshold(Time gap){m_seekThreshold=gap;}

    // Convenience: decoded frame scaled to w x h as QImage (Format_ARGB32).
    QImage frameAt(Time t, int w, int h, qint64* decodeNs=nullptr);

    // Scale the current decoded frame into dst (dst must be allocated: format/width/height/data).
    bool scaleInto(AVFrame* src, AVFrame* dst);

    void setSmoothGaps(bool value) { m_smoothGaps=value; }
    int width() const;
    int height() const;

private:
    bool seekTo(Time t);
    int decodeNext();  // fill m_next without downloading skipped GPU frames
    Time framePts(AVFrame* f) const;

    AVFormatContext* m_fmt = nullptr;
    AVCodecContext* m_ctx = nullptr;
    AVBufferRef* m_hwDevice = nullptr;
    AVFrame* m_frame = nullptr;     // raw (may be hw)
    AVFrame* m_swFrame = nullptr;   // transferred from hw
    AVFrame* m_cur = nullptr;       // current frame, possibly GPU-backed
    AVFrame* m_next = nullptr;
    AVFrame* m_nextSW = nullptr;
    AVFrame* m_interpolated = nullptr;
    AVFrame* m_quarter = nullptr;
    AVFrame* quarterNV12(AVFrame* src);
    bool m_smoothGaps = false;
    double m_averageRate = 0;
    AVFrame* readPixels(AVFrame* raw, AVFrame* cache);
    AVFrame* blendGap(Time t);
    Time m_nextPts = 0, m_requested = -1;
    AVPacket* m_pkt = nullptr;
    SwsContext* m_sws = nullptr;
    int m_stream = -1;
    VideoOrientation m_orientation;
    bool m_hwActive = false;
    bool m_eof = false;
    bool m_hasCur = false;
    Time m_curPts = 0;
    Time m_frameDur = 16666;
    Time m_seekThreshold=3*kSecond;
    Time m_startTime = 0;
};
