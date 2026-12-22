#pragma once
#include "core/Project.h"
#include "engine/TitleGraphic.h"
#include "media/VideoDecoder.h"
#include <QImage>
#include <QRect>
#include <map>
#include <QFuture>
#include <QThreadPool>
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
        Framing framing;
        QRect rect;  // destination rect inside the output frame
    };

    // Visible layers at time t, bottom-most first, already culled below the
    // first fully-opaque full-frame layer.
    std::vector<Layer> layersAt(const ProjectData& p, Time t, int w, int h) const;

    QImage compose(const ProjectData& p, Time t, int w, int h, QThreadPool* layerWorkers=nullptr);
    struct CompositionTiming {
        qint64 decodeNs=0, scaleNs=0, paintNs=0;
        int frames=0;
    };
    void composeInto(const std::vector<Layer>& layers, Time t, QImage& out,
                     CompositionTiming* timing=nullptr, QThreadPool* renderPool=nullptr);

    // Directly composite full-frame NV12 sources into an encoder buffer.
    bool composeNV12(const std::vector<Layer>& layers, Time t, AVFrame* dst);

    // Decoded source frame for a layer (for zero-copy render fast path).
    AVFrame* decodedFrame(const Layer& l, Time t);
    VideoDecoder* lastDecoder() { return m_lastDecoder; }

    void setSmoothGaps(bool enabled) { m_smoothGaps=enabled; }
    void preload(const ProjectData& p, Time t);
    void clearCache();
    void setHardwareDecode(bool hw) { if (hw != m_hw) { m_hw = hw; clearCache(); } }

private:
    struct PooledDecoder {
        std::shared_ptr<VideoDecoder> dec;
        Time lastPos = -1;
        uint64_t lastUse = 0;
    };
    VideoDecoder* acquire(const MediaInfo& m, Time srcTime);
    QImage imageFor(const MediaInfo& m, int w, int h);

    QFuture<std::shared_ptr<VideoDecoder>> m_preload;
    int m_preloadId = 0;
    bool m_hw;
    bool m_smoothGaps=false;
    uint64_t m_stamp = 0;
    std::map<int, std::vector<PooledDecoder>> m_pool;  // by media id
    std::map<int, QImage> m_imageCache;                // by media id (original)
    std::map<int, QImage> m_scaledCache;               // by media id (last scaled)
    struct CachedTitle { TitleStyle style; QSize canvas; TitleGraphic graphic; };
    std::map<int, CachedTitle> m_titleCache;
    VideoDecoder* m_lastDecoder = nullptr;
};

class QPainter;
void drawFramed(QPainter& painter,const QImage& image,QSize output,QRect fit,const Framing& framing);
void applyClipColor(QImage& image, const ClipColor& color);
QRect fitRect(int srcW, int srcH, int dstW, int dstH, bool fill=false, double rotation=0);
double eventFade(const Event& e, Time t);
