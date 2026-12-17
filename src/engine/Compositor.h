#pragma once
#include "core/Project.h"
#include "media/VideoDecoder.h"
#include <QImage>
#include <QRect>
#include <map>
#include <memory>
#include <vector>

// Composites the video tracks of a project at a given time.
// Each instance owns its own decoders: use one per thread.
class Compositor {
public:
    explicit Compositor(bool hwDecode) : m_hw(hwDecode) {}

    struct Layer {
        const Event* event = nullptr;
        const MediaInfo* media = nullptr;
        double opacity = 1.0;
        QRect rect;  // destination rect inside the output frame
    };

    // Visible layers at time t, bottom-most first, already culled below the
    // first fully-opaque full-frame layer.
    std::vector<Layer> layersAt(const ProjectData& p, Time t, int w, int h) const;

    QImage compose(const ProjectData& p, Time t, int w, int h);

    // Decoded source frame for a layer (for zero-copy render fast path).
    AVFrame* decodedFrame(const Layer& l, Time t);
    VideoDecoder* lastDecoder() { return m_lastDecoder; }

    void clearCache();
    void setHardwareDecode(bool hw) { if (hw != m_hw) { m_hw = hw; clearCache(); } }

private:
    struct PooledDecoder {
        std::unique_ptr<VideoDecoder> dec;
        Time lastPos = -1;
        uint64_t lastUse = 0;
    };
    VideoDecoder* acquire(const MediaInfo& m, Time srcTime);
    QImage imageFor(const MediaInfo& m, int w, int h);

    bool m_hw;
    uint64_t m_stamp = 0;
    std::map<int, std::vector<PooledDecoder>> m_pool;  // by media id
    std::map<int, QImage> m_imageCache;                // by media id (original)
    std::map<int, QImage> m_scaledCache;               // by media id (last scaled)
    VideoDecoder* m_lastDecoder = nullptr;
};

QRect fitRect(int srcW, int srcH, int dstW, int dstH);
double eventFade(const Event& e, Time t);
