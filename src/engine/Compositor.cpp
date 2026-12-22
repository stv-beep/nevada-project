#include "engine/Compositor.h"
#include <QPainter>
#include <QElapsedTimer>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include <optional>
#include "media/Blend.h"

extern "C" {
#include <libavutil/frame.h>
}

QRect fitRect(int srcW, int srcH, int dstW, int dstH, bool fill, double rotation) {
    if (srcW <= 0 || srcH <= 0) return QRect(0, 0, dstW, dstH);
    if (std::remainder(rotation, 360.0) != 0) {
        QTransform turn;
        turn.rotate(rotation);
        const auto bounds = turn.mapRect(QRectF(0, 0, srcW, srcH));
        const auto canvas = turn.inverted().mapRect(QRectF(0, 0, dstW, dstH));
        const double scale = fill ? std::max(canvas.width()/srcW, canvas.height()/srcH)
                                  : std::min(dstW/bounds.width(), dstH/bounds.height());
        const int w = std::max(2, qRound(srcW * scale)), h = std::max(2, qRound(srcH * scale));
        return QRect((dstW-w)/2, (dstH-h)/2, w, h);
    }
    double sa = double(srcW) / srcH, da = double(dstW) / dstH;
    if (std::abs(sa-da)<0.01) return QRect(0, 0, dstW, dstH);
    if(fill){
        // Keep the entire canvas covered, even after rounding to even pixels.
        int w=dstW,h=dstH;
        if(sa>da) w=2*int(std::ceil(dstH*sa/2));
        else h=2*int(std::ceil(dstW/sa/2));
        return QRect((dstW-w)/2,(dstH-h)/2,w,h);
    }
    int w, h;
    if (sa > da) { w = dstW; h = int(dstW / sa + 0.5); }
    else         { h = dstH; w = int(dstH * sa + 0.5); }
    w = std::max(2, w & ~1);
    h = std::max(2, h & ~1);
    return QRect((dstW - w) / 2, (dstH - h) / 2, w, h);
}

namespace {
struct Placement { QRectF dest, visible; QTransform turn; };

Placement placement(QSize output,QRect fit,const Framing& framing){
    using F=Framing;
    const auto& v=framing.values;
    double zoom=v[F::Zoom]/100.;
    QRectF dest(0,0,fit.width()*zoom,fit.height()*zoom);
    dest.moveCenter(QPointF(output.width()*(.5+v[F::X]/100.),output.height()*(.5+v[F::Y]/100.)));
    auto visible=dest.adjusted(dest.width()*v[F::Left]/100.,dest.height()*v[F::Top]/100.,
                               -dest.width()*v[F::Right]/100.,-dest.height()*v[F::Bottom]/100.);
    QTransform turn;
    if (std::remainder(v[F::Rotation], 360.0) != 0) {
        turn.translate(dest.center().x(), dest.center().y());
        turn.rotate(v[F::Rotation]);
        turn.translate(-dest.center().x(), -dest.center().y());
    }
    return {dest,visible,turn};
}
}

void drawFramed(QPainter& painter,const QImage& image,QSize output,QRect fit,const Framing& framing){
    auto [dest,visible,turn]=placement(output,fit,framing);
    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    if (!turn.isIdentity()) painter.setWorldTransform(turn, true);
    painter.setClipRect(visible,Qt::IntersectClip);
    painter.drawImage(dest,image);
    painter.restore();
}

void applyClipColor(QImage& image, const ClipColor& color) {
    if (image.isNull() || color.isNeutral()) return;
    if (image.format() != QImage::Format_ARGB32_Premultiplied)
        image.convertTo(QImage::Format_ARGB32_Premultiplied);

    // Work in display RGB with a gamma approximation for exposure.
    // Scale the contrast pivot by alpha to keep transparent edges premultiplied.
    const double gain = std::exp2(color.exposure / 220.0);
    const double warmth = color.temperature * 0.0035;
    const double contrast = 1.0 + color.contrast / 100.0;
    const int temperature = qRound(256 * warmth);
    const int level = qRound(4096 * gain * contrast);
    const int pivot = qRound(2048 * (1.0 - contrast));
    const int saturation = qRound(256 * (1.0 + color.saturation / 100.0));

    for (int y = 0; y < image.height(); ++y) {
        auto* row = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const QRgb pixel = row[x];
            const int r = (qRed(pixel) * (256 + temperature) + 128) >> 8;
            const int g = qGreen(pixel);
            const int b = (qBlue(pixel) * (256 - temperature) + 128) >> 8;
            const int a = qAlpha(pixel);
            const int gray = ((54 * r + 183 * g + 19 * b + 128) >> 8) * (256 - saturation);
            const int offset = (pivot * a + 2048) * 256;
            auto channel = [&](int value) {
                return std::clamp(((value * saturation + gray) * level + offset) >> 20, 0, a);
            };
            row[x] = qRgba(channel(r), channel(g), channel(b), a);
        }
    }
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
        const auto after = std::upper_bound(tr.events.begin(), tr.events.end(), t,
            [](Time at, const Event& event) { return at < event.start; });
        auto top = std::find_if(std::make_reverse_iterator(after), tr.events.rend(),
            [t](const Event& e) { return t < e.end(); });
        if (top == tr.events.rend()) continue;
        auto addLayer = [&](const Event& e, double weight) {
            double alpha = std::clamp(e.gain * tr.level * eventFade(e,t) * weight, 0.0, 1.0);
            if (alpha <= 0.001) return false;
            if(e.title){
                if(!e.title->text.trimmed().isEmpty())
                    layers.push_back({&e,nullptr,alpha,{},QRect(0,0,w,h)});
                return false;
            }
            const MediaInfo* m = p.findMedia(e.mediaId);
            if (!m || !m->hasVideo || m->width <= 0) return false;
            auto framing=e.pan.empty()?Framing{}:e.framingAt(snapToFrame(e.offset+t-e.start,p.fps));
            QRect rect = fitRect(m->width, m->height, w, h, p.fillFrame, framing.values[Framing::Rotation]);
            QRectF canvas(0,0,w,h);
            bool coversCanvas = rect.contains(QRect(0,0,w,h));
            if(!(framing==Framing{})){
                const auto placed = placement({w,h},rect,framing);
                if (!placed.turn.mapRect(placed.visible).intersects(canvas)) return false;
                // A rotated bounding box can cover the canvas while leaving corners exposed.
                coversCanvas = placed.visible.contains(placed.turn.inverted().mapRect(canvas));
            }
            layers.push_back({&e, m, alpha, framing, rect});
            return !m->isImage && alpha >= 0.999 && coversCanvas;
        };
        // Text is a transparent overlay even when dropped onto a footage track.
        while(top!=tr.events.rend() && top->title){
            addLayer(*top,1.);
            top=std::find_if(std::next(top),tr.events.rend(),[t](const Event& e){
                return e.start<=t && t<e.end();
            });
        }
        if(top==tr.events.rend()) continue;
        auto prev = std::next(top);
        Time fade = p.autoCrossfade && prev != tr.events.rend() && !prev->title ? overlapDuration(*prev,*top) : 0;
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
        const auto after = std::upper_bound(track.events.begin(), track.events.end(), t,
            [](Time at, const Event& event) { return at < event.start; });
        for (auto event = after; event != track.events.end(); ++event) {
            if (event->start > t + kSecond || (next && event->start >= next->start)) break;
            if (!event->title && !m_pool.count(event->mediaId)) { next = &*event; break; }
        }
    }
    if (!next || next->mediaId==m_preloadId) return;
    auto media=p.findMedia(next->mediaId);
    if (!media || media->isImage) return;
    m_preloadId=media->id;
    m_preload=QtConcurrent::run([path=media->videoPath(),hw=m_hw,start=next->offset]{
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
                if (!pd.dec->open(m.videoPath(), m_hw)) return nullptr;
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
        if (!layer.media || !layer.event->color.isNeutral() || !(layer.framing==Framing{}) ||
            layer.media->hasVideoOrientation ||
            layer.media->isImage || layer.media->width!=dst->width || layer.media->height!=dst->height ||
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

QImage Compositor::compose(const ProjectData& p, Time t, int w, int h, QThreadPool* layerWorkers) {
    setSmoothGaps(p.smoothGaps);
    QImage out(w, h, QImage::Format_ARGB32_Premultiplied);
    composeInto(layersAt(p, t, w, h), t, out, nullptr, layerWorkers);
    return out;
}

void Compositor::composeInto(const std::vector<Layer>& layers, Time t, QImage& out,
                             CompositionTiming* timing, QThreadPool* renderPool) {
    ++m_stamp;
    const int w = out.width(), h = out.height();
    out.fill(Qt::black);
    if (layers.empty()) return;
    // Resolve both decoders on the owner thread. Each works on its own
    // codec, scaling context and output image until the join below.
    if (layers.size()==2 && layers[0].media && layers[1].media &&
        layers[0].framing==Framing{} && layers[1].framing==Framing{} &&
        layers[0].event->color.isNeutral() && layers[1].event->color.isNeutral() &&
        !layers[0].media->isImage && !layers[1].media->isImage &&
        layers[0].opacity>=0.999 && layers[0].rect==out.rect() && layers[1].rect==out.rect()) {
        auto source=[t](const Layer& l){return l.event->offset + t - l.event->start;};
        Time ta=source(layers[0]), tb=source(layers[1]);
        auto a=acquire(*layers[0].media,ta);
        auto b=acquire(*layers[1].media,tb);
        if (a && b) {
            auto decodeBackground=[=]{return a->frameAt(ta,w,h);};
            auto pending=renderPool?QtConcurrent::run(renderPool,decodeBackground):QtConcurrent::run(decodeBackground);
            auto foreground=b->frameAt(tb,w,h);
            auto background=pending.result();
            pending=QFuture<QImage>();
            if (!background.isNull()) out=std::move(background);
            QPainter blend(&out);
            blend.setOpacity(layers[1].opacity);
            blend.drawImage(0,0,foreground);
            blend.end();
            return;
        }
    }
    struct SourceFrame {
        QImage image;
        QPoint origin;
        qint64 decodeNs=0, scaleNs=0;
    };
    auto prepare=[&](const Layer& layer, VideoDecoder* decoder, bool transformed) {
        QElapsedTimer stage;
        if(timing) stage.start();
        SourceFrame result;
        if(layer.event->title){
            const auto& style=*layer.event->title;
            const QSize size(w,h);
            auto cached=m_titleCache.find(layer.event->id);
            if(cached==m_titleCache.end() || !(cached->second.style==style) || cached->second.canvas!=size){
                if(cached==m_titleCache.end() && m_titleCache.size()>=4) m_titleCache.erase(m_titleCache.begin());
                cached=m_titleCache.insert_or_assign(layer.event->id,CachedTitle{style,size,makeTitleGraphic(style,size)}).first;
            }
            result.image=cached->second.graphic.image;
            result.origin=cached->second.graphic.origin;
        } else if (layer.media->isImage) {
            const int iw=transformed?layer.media->width:layer.rect.width();
            const int ih=transformed?layer.media->height:layer.rect.height();
            result.image=imageFor(*layer.media,iw,ih);
        } else if (decoder) {
            int iw=layer.rect.width(), ih=layer.rect.height();
            if (transformed && (w>960 || h>540 || decoder->width()<=iw || decoder->height()<=ih)) {
                iw=decoder->width();
                ih=decoder->height();
            }
            const Time source=layer.event->offset+t-layer.event->start;
            result.image=decoder->frameAt(source,iw,ih,timing?&result.decodeNs:nullptr);
        }
        if (layer.media) applyClipColor(result.image, layer.event->color);
        if(timing) result.scaleNs=stage.nsecsElapsed()-result.decodeNs;
        return result;
    };
    QPainter painter(&out);
    if(timing) ++timing->frames;
    auto paint=[&](const Layer& layer, const SourceFrame& source, bool transformed){
        if(timing){
            timing->decodeNs+=source.decodeNs;
            timing->scaleNs+=source.scaleNs;
        }
        if(source.image.isNull()) return;
        QElapsedTimer stage;
        if(timing) stage.start();
        painter.setOpacity(layer.opacity);
        if(layer.event->title) painter.drawImage(source.origin,source.image);
        else if(transformed) drawFramed(painter,source.image,out.size(),layer.rect,layer.framing);
        else painter.drawImage(layer.rect.topLeft(),source.image);
        if(timing) timing->paintNs+=stage.nsecsElapsed();
    };
    const auto canvas=out.rect();
    struct LayerWork {
        bool transformed=false;
        SourceFrame source;
        std::optional<QFuture<SourceFrame>> pending;
    };
    // At most two workers plus the render thread prepare separate layers.
    // Acquire decoders and paint in timeline order on the owner thread.
    for(size_t begin=0;begin<layers.size();){
        const auto count=std::min(layers.size()-begin,renderPool?size_t(3):size_t(1));
        LayerWork batch[3];
        for(size_t i=0;i<count;++i){
            const auto& layer=layers[begin+i];
            auto& work=batch[i];
            work.transformed=!(layer.framing==Framing{}) || !canvas.contains(layer.rect);
            VideoDecoder* decoder=nullptr;
            if(layer.media && !layer.media->isImage) decoder=acquire(*layer.media,layer.event->offset+t-layer.event->start);
            if(i+1<count && decoder){
                work.pending=QtConcurrent::run(renderPool,prepare,layer,decoder,work.transformed);
            }else work.source=prepare(layer,decoder,work.transformed);
        }
        for(size_t i=0;i<count;++i){
            auto& work=batch[i];
            if(work.pending) work.source=work.pending->result();
            paint(layers[begin+i],work.source,work.transformed);
        }
        begin+=count;
    }
}

void Compositor::clearCache() {
    m_preloadId=0;
    m_preload={};
    m_pool.clear();
    m_imageCache.clear();
    m_scaledCache.clear();
    m_titleCache.clear();
    m_lastDecoder = nullptr;
}
