#include "engine/Compositor.h"
#include <QPainter>
#include <algorithm>

extern "C" {
#include <libavutil/frame.h>
}

QRect fitRect(int srcW, int srcH, int dstW, int dstH) {
    if (srcW <= 0 || srcH <= 0) return QRect(0, 0, dstW, dstH);
    double sa = double(srcW) / srcH, da = double(dstW) / dstH;
    if (std::abs(sa - da) < 0.01) return QRect(0, 0, dstW, dstH);
    int w, h;
    if (sa > da) { w = dstW; h = int(dstW / sa + 0.5); }
    else         { h = dstH; w = int(dstH * sa + 0.5); }
    w = std::max(2, w & ~1);
    h = std::max(2, h & ~1);
    return QRect((dstW - w) / 2, (dstH - h) / 2, w, h);
}

double eventFade(const Event& e, Time t) {
    double f = 1.0;
    Time local = t - e.start;
    if (e.fadeIn > 0 && local < e.fadeIn) f *= double(local) / e.fadeIn;
    Time toEnd = e.end() - t;
    if (e.fadeOut > 0 && toEnd < e.fadeOut) f *= double(toEnd) / e.fadeOut;
    return std::clamp(f, 0.0, 1.0);
}

std::vector<Compositor::Layer> Compositor::layersAt(const ProjectData& p, Time t, int w, int h) const {
    bool anySolo = false;
    for (const auto& tr : p.tracks)
        if (tr.type == TrackType::Video && tr.solo) anySolo = true;

    std::vector<Layer> layers;  // top-most first while collecting
    for (const auto& tr : p.tracks) {
        if (tr.type != TrackType::Video || tr.mute || (anySolo && !tr.solo)) continue;
        // last event on the track wins if overlapping (like VEGAS crossfades, simplified)
        const Event* top = nullptr;
        for (const auto& e : tr.events)
            if (t >= e.start && t < e.end()) top = &e;
        if (!top) continue;
        const MediaInfo* m = p.findMedia(top->mediaId);
        if (!m || !m->hasVideo || m->width <= 0) continue;
        Layer l;
        l.event = top;
        l.media = m;
        l.opacity = std::clamp(top->gain * tr.level * eventFade(*top, t), 0.0, 1.0);
        if (l.opacity <= 0.001) continue;
        l.rect = fitRect(m->width, m->height, w, h);
        layers.push_back(l);
        if (l.opacity >= 0.999 && l.rect == QRect(0, 0, w, h)) break;  // hides everything below
    }
    std::reverse(layers.begin(), layers.end());
    return layers;
}

VideoDecoder* Compositor::acquire(const MediaInfo& m, Time srcTime) {
    auto& pool = m_pool[m.id];
    PooledDecoder* best = nullptr;
    Time bestGap = 0;
    for (auto& pd : pool) {
        if (pd.lastUse == m_stamp) continue;  // already used for this frame
        Time gap = srcTime - pd.lastPos;
        if (pd.lastPos >= 0 && gap >= 0 && gap < 3 * kSecond && (!best || gap < bestGap)) {
            best = &pd;
            bestGap = gap;
        }
    }
    if (!best) {
        if (pool.size() < 3) {
            PooledDecoder pd;
            pd.dec.reset(new VideoDecoder);
            if (!pd.dec->open(m.path, m_hw)) return nullptr;
            pool.push_back(std::move(pd));
            best = &pool.back();
        } else {
            for (auto& pd : pool)
                if (pd.lastUse != m_stamp && (!best || pd.lastUse < best->lastUse)) best = &pd;
            if (!best) return nullptr;
        }
    }
    best->lastPos = srcTime;
    best->lastUse = m_stamp;
    return best->dec.get();
}

QImage Compositor::imageFor(const MediaInfo& m, int w, int h) {
    auto it = m_scaledCache.find(m.id);
    if (it != m_scaledCache.end() && it->second.width() == w && it->second.height() == h) return it->second;
    QImage& orig = m_imageCache[m.id];
    if (orig.isNull()) orig = QImage(m.path).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (orig.isNull()) return QImage();
    QImage s = orig.scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    m_scaledCache[m.id] = s;
    return s;
}

AVFrame* Compositor::decodedFrame(const Layer& l, Time t) {
    ++m_stamp;
    Time src = l.event->offset + (t - l.event->start);
    VideoDecoder* d = acquire(*l.media, src);
    m_lastDecoder = d;
    return d ? d->decodedFrameAt(src) : nullptr;
}

QImage Compositor::compose(const ProjectData& p, Time t, int w, int h) {
    ++m_stamp;
    QImage out(w, h, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::black);
    auto layers = layersAt(p, t, w, h);
    if (layers.empty()) return out;
    QPainter painter(&out);
    for (const auto& l : layers) {
        QImage img;
        if (l.media->isImage) {
            img = imageFor(*l.media, l.rect.width(), l.rect.height());
        } else {
            Time src = l.event->offset + (t - l.event->start);
            VideoDecoder* d = acquire(*l.media, src);
            if (d) img = d->frameAt(src, l.rect.width(), l.rect.height());
        }
        if (img.isNull()) continue;
        painter.setOpacity(l.opacity);
        painter.drawImage(l.rect.topLeft(), img);
    }
    return out;
}

void Compositor::clearCache() {
    m_pool.clear();
    m_imageCache.clear();
    m_scaledCache.clear();
    m_lastDecoder = nullptr;
}
