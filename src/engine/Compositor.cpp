#include "engine/Compositor.h"
#include <QPainter>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include "media/Blend.h"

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
        auto top = std::find_if(tr.events.rbegin(), tr.events.rend(),
            [t](const Event& e) { return e.start <= t && t < e.end(); });
        if (top == tr.events.rend()) continue;
        auto addLayer = [&](const Event& e, double weight) {
            const MediaInfo* m = p.findMedia(e.mediaId);
            if (!m || !m->hasVideo || m->width <= 0) return false;
            double alpha = std::clamp(e.gain * tr.level * eventFade(e,t) * weight, 0.0, 1.0);
            if (alpha <= 0.001) return false;
            QRect rect = fitRect(m->width, m->height, w, h);
            layers.push_back({&e, m, alpha, rect});
            return alpha >= 0.999 && rect == QRect(0, 0, w, h);
        };
        auto prev = std::next(top);
        Time fade = p.autoCrossfade && prev != tr.events.rend() ? overlapDuration(*prev,*top) : 0;
        if (fade && t < prev->end()) {
            // Source-over already attenuates the lower layer by (1 - alpha).
            if (addLayer(*top, double(t - top->start) / fade) || addLayer(*prev, 1.0)) break;
        } else if (addLayer(*top, 1.0)) break;
    }
    std::reverse(layers.begin(), layers.end());
    return layers;
}

void Compositor::preload(const ProjectData& p, Time t) {
    // Prepare at most one new source, without delaying the current frame.
    if (m_preloadId && m_preload.isRunning()) return;
    const Event* next=nullptr;
    for (const auto& track:p.tracks) {
        if (track.type!=TrackType::Video || track.mute) continue;
        for (const auto& e:track.events) {
            if (e.start>t+kSecond) break;
            if (e.start>t && !m_pool.count(e.mediaId) && (!next || e.start<next->start)) next=&e;
        }
    }
    if (!next || next->mediaId==m_preloadId) return;
    auto media=p.findMedia(next->mediaId);
    if (!media || media->isImage) return;
    m_preloadId=media->id;
    m_preload=QtConcurrent::run([path=media->path,hw=m_hw,start=next->offset]{
        auto decoder=std::make_shared<VideoDecoder>();
        if (!decoder->open(path,hw) || !decoder->decodedFrameAt(start)) decoder.reset();
        return decoder;
    });
}

VideoDecoder* Compositor::acquire(const MediaInfo& m, Time srcTime) {
    // Keep active layers, evict the least recently used idle source.
    if (m_pool.size() >= 4 && !m_pool.count(m.id)) {
        auto oldest = m_pool.end();
        uint64_t stamp = m_stamp;
        for (auto it=m_pool.begin(); it!=m_pool.end(); ++it) {
            uint64_t used = 0;
            for (const auto& entry : it->second) used = std::max(used,entry.lastUse);
            if (used < stamp) { oldest=it; stamp=used; }
        }
        if (oldest != m_pool.end()) m_pool.erase(oldest);
    }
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
        for (auto& pd : pool)
            if (pd.lastUse != m_stamp && (!best || pd.lastUse < best->lastUse)) best = &pd;
    }
    if (!best) {
        if (pool.size() < 3) {
            PooledDecoder pd;
            if (m.id==m_preloadId) {
                pd.dec=m_preload.result();
                m_preloadId=0;
                m_preload={};
            }
            if (!pd.dec) {
                pd.dec=std::make_shared<VideoDecoder>();
                if (!pd.dec->open(m.path, m_hw)) return nullptr;
            }
            pool.push_back(std::move(pd));
            best = &pool.back();
        } else return nullptr;
    }
    best->lastPos = srcTime;
    best->lastUse = m_stamp;
    best->dec->setSmoothGaps(m_smoothGaps);
    return best->dec.get();
}

QImage Compositor::imageFor(const MediaInfo& m, int w, int h) {
    auto it = m_scaledCache.find(m.id);
    if (it != m_scaledCache.end() && it->second.width() == w && it->second.height() == h) return it->second;
    if (m_imageCache.size() >= 4 && !m_imageCache.count(m.id)) {
        auto key = m_imageCache.begin()->first;
        m_scaledCache.erase(key);
        m_imageCache.erase(key);
    }
    QImage& orig = m_imageCache[m.id];
    if (orig.isNull()) orig = QImage(m.path).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (orig.isNull()) return QImage();
    QImage s = orig.scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    m_scaledCache[m.id] = s;
    return s;
}

namespace {
// 8-bit fixed-point blend. SSE2 is part of the Windows x64 baseline.
// For full-range camera footage, fold conversion to studio range into the mix.
void blendPlane(AVFrame* dst, int plane, AVFrame* a, AVFrame* b, double wa, double wb) {
    const double scale = (plane ? 224. : 219.) / 255.;
    const bool fullA = a->color_range == AVCOL_RANGE_JPEG;
    const bool fullB = b->color_range == AVCOL_RANGE_JPEG;
    const double black = plane ? 128. : 16.;
    const int ka = qRound(256 * wa * (fullA ? scale : 1.));
    const int kb = qRound(256 * (wa * (fullA ? scale : 1.) + wb * (fullB ? scale : 1.))) - ka;
    const int bias = qRound(black * 256 - ka * (fullA && !plane ? 0 : black)
                                      - kb * (fullB && !plane ? 0 : black)) + 128;
    for (int y=0;y<(dst->height >> plane);++y) {
        auto out=dst->data[plane]+y*dst->linesize[plane];
        auto left=a->data[plane]+y*a->linesize[plane];
        auto right=b->data[plane]+y*b->linesize[plane];
        blendRow(out,left,right,dst->width,ka,kb,bias);
    }
}
}

bool Compositor::composeNV12(const std::vector<Layer>& layers, Time t, AVFrame* dst) {
    if (!m_hw || dst->format!=AV_PIX_FMT_NV12 || layers.empty() || layers.size()>2) return false;
    for (const auto& layer:layers) {
        if (layer.media->isImage || layer.media->width!=dst->width || layer.media->height!=dst->height ||
            layer.rect!=QRect(0,0,dst->width,dst->height)) return false;
    }
    ++m_stamp;
    Time ta=layers[0].event->offset+t-layers[0].event->start;
    auto first=acquire(*layers[0].media,ta);
    if (!first) return false;
    AVFrame *a, *b;
    double wb=0;
    if (layers.size()==2) {
        Time tb=layers[1].event->offset+t-layers[1].event->start;
        auto second=acquire(*layers[1].media,tb);
        if (!second) return false;
        auto future=QtConcurrent::run([=]{return first->decodedFrameAt(ta);});
        b=second->decodedFrameAt(tb);
        a=future.result();
        wb=layers[1].opacity;
    } else {
        a=b=first->decodedFrameAt(ta);
    }
    for (auto src:{a,b}) {
        if (!src || src->format!=AV_PIX_FMT_NV12 || src->width!=dst->width || src->height!=dst->height ||
            (src->colorspace!=AVCOL_SPC_BT709 && src->colorspace!=AVCOL_SPC_UNSPECIFIED)) return false;
    }
    double wa=layers[0].opacity*(1.-wb);
    if (wa==1. && a->color_range!=AVCOL_RANGE_JPEG) return av_frame_copy(dst,a)>=0;
    blendPlane(dst,0,a,b,wa,wb);
    blendPlane(dst,1,a,b,wa,wb);
    return true;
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
    setSmoothGaps(p.smoothGaps);
    QImage out(w, h, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::black);
    auto layers = layersAt(p, t, w, h);
    if (layers.empty()) return out;
    // Resolve both decoders on the owner thread. Each works on its own
    // codec, scaling context and output image until the join below.
    if (layers.size()==2 && !layers[0].media->isImage && !layers[1].media->isImage &&
        layers[0].opacity>=0.999 && layers[0].rect==out.rect() && layers[1].rect==out.rect()) {
        auto source=[t](const Layer& l){return l.event->offset + t - l.event->start;};
        Time ta=source(layers[0]), tb=source(layers[1]);
        auto a=acquire(*layers[0].media,ta);
        auto b=acquire(*layers[1].media,tb);
        if (a && b) {
            auto pending=QtConcurrent::run([=]{return a->frameAt(ta,w,h);});
            auto foreground=b->frameAt(tb,w,h);
            auto background=pending.result();
            pending=QFuture<QImage>();
            if (!background.isNull()) out=std::move(background);
            QPainter blend(&out);
            blend.setOpacity(layers[1].opacity);
            blend.drawImage(0,0,foreground);
            blend.end();
            return out;
        }
    }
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
    m_preloadId=0;
    m_preload={};
    m_pool.clear();
    m_imageCache.clear();
    m_scaledCache.clear();
    m_lastDecoder = nullptr;
}
