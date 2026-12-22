#include "media/VideoDecoder.h"
#include <algorithm>
#include "media/Blend.h"
#include <QElapsedTimer>
#include <QTransform>
#include <cmath>
#include <cstring>

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>
#include <libavutil/display.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}

VideoOrientation VideoOrientation::fromCodec(const AVCodecParameters* parameters) {
    const auto* side = av_packet_side_data_get(parameters->coded_side_data, parameters->nb_coded_side_data,
                                               AV_PKT_DATA_DISPLAYMATRIX);
    int32_t matrix[9];
    if (!side || side->size < sizeof(matrix)) return {};
    std::memcpy(matrix, side->data, sizeof(matrix));
    const bool mirror = double(matrix[0]) * matrix[4] < double(matrix[1]) * matrix[3];
    if (mirror) av_display_matrix_flip(matrix, 1, 0);
    const double clockwise = -av_display_rotation_get(matrix);
    if (!std::isfinite(clockwise)) return {};
    const int turns = int(std::round(clockwise / 90.0));
    if (std::abs(clockwise - turns * 90.0) > 1.0) return {};
    return {((turns + 4) % 4) * 90, mirror};
}

static enum AVPixelFormat getHwFormat(AVCodecContext* ctx, const enum AVPixelFormat* fmts) {
    for (const enum AVPixelFormat* p = fmts; *p != AV_PIX_FMT_NONE; ++p)
        if (*p == AV_PIX_FMT_D3D11) return *p;
    // hardware path not offered for this stream: fall back to software
    (void)ctx;
    return fmts[0];
}

VideoDecoder::VideoDecoder() {}
VideoDecoder::~VideoDecoder() { close(); }

void VideoDecoder::close() {
    if (m_sws) sws_freeContext(m_sws);
    m_sws = nullptr;
    av_frame_free(&m_frame);
    av_frame_free(&m_swFrame);
    av_frame_free(&m_cur);
    av_frame_free(&m_next);
    av_frame_free(&m_nextSW);
    av_frame_free(&m_interpolated);
    av_frame_free(&m_quarter);
    m_requested = -1;
    av_packet_free(&m_pkt);
    avcodec_free_context(&m_ctx);
    av_buffer_unref(&m_hwDevice);
    if (m_fmt) avformat_close_input(&m_fmt);
    m_stream = -1;
    m_orientation = {};
    m_hasCur = false;
    m_hwActive = false;
}

int VideoDecoder::width() const { return m_ctx ? (m_orientation.swapsAxes() ? m_ctx->height : m_ctx->width) : 0; }
int VideoDecoder::height() const { return m_ctx ? (m_orientation.swapsAxes() ? m_ctx->width : m_ctx->height) : 0; }

bool VideoDecoder::open(const QString& path, bool hwAccel, int threads) {
    close();
    QByteArray p = path.toUtf8();
    if (avformat_open_input(&m_fmt, p.constData(), nullptr, nullptr) < 0) return false;
    if (avformat_find_stream_info(m_fmt, nullptr) < 0) { close(); return false; }
    const AVCodec* codec = nullptr;
    m_stream = av_find_best_stream(m_fmt, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
    if (m_stream < 0 || !codec) { close(); return false; }
    AVStream* st = m_fmt->streams[m_stream];
    m_orientation = VideoOrientation::fromCodec(st->codecpar);
    // discard everything we don't decode (saves demux work on multi-stream files)
    for (unsigned i = 0; i < m_fmt->nb_streams; ++i)
        if (int(i) != m_stream) m_fmt->streams[i]->discard = AVDISCARD_ALL;

    m_ctx = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(m_ctx, st->codecpar);
    m_ctx->pkt_timebase = st->time_base;

    if (hwAccel) {
        bool supported = false;
        for (int i = 0;; ++i) {
            const AVCodecHWConfig* cfg = avcodec_get_hw_config(codec, i);
            if (!cfg) break;
            if ((cfg->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX) && cfg->device_type == AV_HWDEVICE_TYPE_D3D11VA) {
                supported = true;
                break;
            }
        }
        if (supported && av_hwdevice_ctx_create(&m_hwDevice, AV_HWDEVICE_TYPE_D3D11VA, nullptr, nullptr, 0) == 0) {
            m_ctx->hw_device_ctx = av_buffer_ref(m_hwDevice);
            m_ctx->get_format = getHwFormat;
            m_hwActive = true;
        }
    }
    if (!m_hwActive) {
        m_ctx->thread_count = threads;  // 0 lets FFmpeg decide
        m_ctx->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
    }
    if (avcodec_open2(m_ctx, codec, nullptr) < 0) {
        if (m_hwActive) {  // retry in software
            close();
            return open(path, false);
        }
        close();
        return false;
    }
    AVRational fr = av_guess_frame_rate(m_fmt, st, nullptr);
    if (fr.num > 0 && fr.den > 0) m_frameDur = av_rescale_q(1, av_inv_q(fr), {1, 1000000});
    m_startTime = st->start_time != AV_NOPTS_VALUE ? av_rescale_q(st->start_time, st->time_base, {1, 1000000}) : 0;

    m_frame = av_frame_alloc();
    m_swFrame = av_frame_alloc();
    m_cur = av_frame_alloc();
    m_next = av_frame_alloc();
    m_nextSW = av_frame_alloc();
    m_interpolated = av_frame_alloc();
    m_averageRate = av_q2d(st->avg_frame_rate);
    m_pkt = av_packet_alloc();
    m_eof = false;
    return true;
}

Time VideoDecoder::framePts(AVFrame* f) const {
    int64_t pts = f->best_effort_timestamp;
    if (pts == AV_NOPTS_VALUE) pts = f->pts;
    if (pts == AV_NOPTS_VALUE) return m_hasCur ? m_curPts + m_frameDur : 0;
    return av_rescale_q(pts, m_fmt->streams[m_stream]->time_base, {1, 1000000}) - m_startTime;
}

bool VideoDecoder::seekTo(Time t) {
    AVStream* st = m_fmt->streams[m_stream];
    int64_t ts = av_rescale_q(t + m_startTime, {1, 1000000}, st->time_base);
    if (av_seek_frame(m_fmt, m_stream, ts, AVSEEK_FLAG_BACKWARD) < 0)
        av_seek_frame(m_fmt, m_stream, ts, AVSEEK_FLAG_BACKWARD | AVSEEK_FLAG_ANY);
    avcodec_flush_buffers(m_ctx);
    av_frame_unref(m_next);
    av_frame_unref(m_nextSW);
    av_frame_unref(m_cur);
    av_frame_unref(m_swFrame);
    m_eof = false;
    m_hasCur = false;
    return true;
}

// Keep one frame ahead to sample variable frame rates by actual timestamps.
int VideoDecoder::decodeNext() {
    for (;;) {
        int r = avcodec_receive_frame(m_ctx, m_frame);
        if (r == 0) {
            m_nextPts = framePts(m_frame);
            av_frame_move_ref(m_next, m_frame);
            return 0;
        }
        if (r == AVERROR_EOF) { m_eof = true; return r; }
        if (r != AVERROR(EAGAIN)) return r;

        // need more input
        r = av_read_frame(m_fmt, m_pkt);
        if (r < 0) {
            avcodec_send_packet(m_ctx, nullptr);  // drain
            continue;
        }
        if (m_pkt->stream_index == m_stream) avcodec_send_packet(m_ctx, m_pkt);
        av_packet_unref(m_pkt);
    }
}

AVFrame* VideoDecoder::decodedFrameAt(Time t) {
    if (!m_fmt) return nullptr;
    if (t < 0) t = 0;
    // A selected frame can be slightly ahead of t. Only a backwards request
    // should rewind the demuxer, never jitter in the source timestamps.
    if ((!m_hasCur && t > 0) || t < m_requested || t > m_requested + m_seekThreshold)
        seekTo(t);
    m_requested = t;
    while (!m_eof) {
        if (!m_next->data[0] && decodeNext() < 0) break;
        if (m_hasCur && m_curPts < t && m_nextPts > t && m_smoothGaps &&
            m_averageRate>=50 && m_averageRate<=65) {
            const Time gap=m_nextPts-m_curPts;
            // A sub-60 fps camera drifts through the output frame grid.
            // Avoid blending near an actual exposure or across a long discontinuity.
            const Time distance=std::min(t-m_curPts,m_nextPts-t);
            if (gap<=90000 && (gap>=30000 || (m_averageRate<59 && distance>=4000))) {
                if (auto blended=blendGap(t)) return blended;
            }
        }
        if (m_hasCur && m_nextPts > t && m_nextPts - t >= t - m_curPts) break;
        av_frame_unref(m_cur);
        av_frame_move_ref(m_cur, m_next);
        m_curPts = m_nextPts;
        m_hasCur = true;
        av_frame_unref(m_swFrame);
        std::swap(m_swFrame,m_nextSW);
        if (m_curPts >= t) break;
    }
    if (!m_hasCur) return nullptr;
    return readPixels(m_cur,m_swFrame);
}

AVFrame* VideoDecoder::readPixels(AVFrame* raw, AVFrame* cache) {
    if (raw->format != AV_PIX_FMT_D3D11) return raw;
    if (!cache->data[0]) {
        if (av_hwframe_transfer_data(cache, raw, 0) < 0) return nullptr;
        av_frame_copy_props(cache, raw);
    }
    return cache;
}

AVFrame* VideoDecoder::blendGap(Time t) {
    AVFrame* a=readPixels(m_cur,m_swFrame);
    AVFrame* b=readPixels(m_next,m_nextSW);
    if (!a || !b || a->format!=b->format || a->width!=b->width || a->height!=b->height ||
        (a->width&1) || (a->height&1)) return nullptr;
    const bool nv12=a->format==AV_PIX_FMT_NV12;
    if (!nv12 && a->format!=AV_PIX_FMT_YUV420P && a->format!=AV_PIX_FMT_YUVJ420P) return nullptr;
    AVFrame* dst=m_interpolated;
    if (dst->width!=a->width || dst->height!=a->height || dst->format!=a->format || !dst->data[0]) {
        av_frame_unref(dst);
        dst->format=a->format;
        dst->width=a->width;
        dst->height=a->height;
        if (av_frame_get_buffer(dst,32)<0) return nullptr;
    }
    dst->color_range=a->color_range;
    dst->colorspace=a->colorspace;
    const int weight=int((t-m_curPts)*256/(m_nextPts-m_curPts));
    for (int plane=0;plane<(nv12?2:3);++plane) {
        const int width=(!plane || nv12)?a->width:a->width/2;
        for (int y=0;y<(plane?a->height/2:a->height);++y) {
            const auto* left=a->data[plane]+y*a->linesize[plane];
            const auto* right=b->data[plane]+y*b->linesize[plane];
            auto* out=dst->data[plane]+y*dst->linesize[plane];
            blendRow(out,left,right,width,256-weight,weight,128);
        }
    }
    return dst;
}

bool VideoDecoder::scaleInto(AVFrame* src, AVFrame* dst) {
    if (!src || !dst) return false;
    m_sws = sws_getCachedContext(m_sws, src->width, src->height, AVPixelFormat(src->format),
                                 dst->width, dst->height, AVPixelFormat(dst->format),
                                 dst->format == AV_PIX_FMT_BGRA && dst->width < src->width
                                     ? SWS_FAST_BILINEAR : SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (!m_sws) return false;
    // Correct YUV->RGB matrix (BT.709 for HD/4K sources) so colours match VEGAS
    const AVPixFmtDescriptor* sd = av_pix_fmt_desc_get(AVPixelFormat(src->format));
    const AVPixFmtDescriptor* dd = av_pix_fmt_desc_get(AVPixelFormat(dst->format));
    if (sd && dd && !(sd->flags & AV_PIX_FMT_FLAG_RGB) && (dd->flags & AV_PIX_FMT_FLAG_RGB)) {
        bool bt709 = src->colorspace == AVCOL_SPC_BT709 ||
                     (src->colorspace == AVCOL_SPC_UNSPECIFIED && src->height >= 720);
        int srcRange = src->color_range == AVCOL_RANGE_JPEG ? 1 : 0;
        sws_setColorspaceDetails(m_sws, sws_getCoefficients(bt709 ? SWS_CS_ITU709 : SWS_CS_DEFAULT), srcRange,
                                 sws_getCoefficients(SWS_CS_DEFAULT), 1, 0, 1 << 16, 1 << 16);
    }
    sws_scale(m_sws, src->data, src->linesize, 0, src->height, dst->data, dst->linesize);
    return true;
}

// Reduce UHD NV12 to 960x540 before RGB conversion. Average a 4x4 box
// for every luma/chroma sample, keeping the interleaved U and V lanes apart.
AVFrame* VideoDecoder::quarterNV12(AVFrame* src) {
    if (!m_quarter) {
        m_quarter=av_frame_alloc();
        if (!m_quarter) return src;
        m_quarter->format=AV_PIX_FMT_NV12;
        m_quarter->width=960;
        m_quarter->height=540;
        if (av_frame_get_buffer(m_quarter,32)<0) {
            av_frame_free(&m_quarter);
            return src;
        }
    }
    m_quarter->color_range=src->color_range;
    m_quarter->colorspace=src->colorspace;
    const auto mask=_mm_set1_epi16(255);
    const auto ones=_mm_set1_epi16(1);
    for (int plane=0;plane<2;++plane) {
        int stride=src->linesize[plane];
        for (int y=0;y<(540>>plane);++y) {
            auto out=m_quarter->data[plane]+y*m_quarter->linesize[plane];
            const auto* row=src->data[plane]+4*y*stride;
            for (int i=0;i<3840;i+=16) {
                auto load=[&](int dy){
                    return _mm_loadu_si128(reinterpret_cast<const __m128i*>(row+i+dy*stride));
                };
                auto v=_mm_avg_epu8(_mm_avg_epu8(load(0),load(1)),_mm_avg_epu8(load(2),load(3)));
                auto even=_mm_and_si128(v,mask);
                auto odd=_mm_srli_epi16(v,8);
                __m128i sum;
                if (!plane) {
                    sum=_mm_madd_epi16(_mm_add_epi16(even,odd),ones);
                } else {
                    auto u=_mm_madd_epi16(even,ones), v2=_mm_madd_epi16(odd,ones);
                    auto pairs=_mm_packs_epi32(u,v2);
                    auto totals=_mm_madd_epi16(pairs,ones);
                    sum=_mm_unpacklo_epi32(totals,_mm_srli_si128(totals,8));
                }
                auto words=_mm_packs_epi32(_mm_srli_epi32(_mm_add_epi32(sum,_mm_set1_epi32(2)),2),sum);
                int packed=_mm_cvtsi128_si32(_mm_packus_epi16(words,words));
                memcpy(out+i/4,&packed,4);
            }
        }
    }
    return m_quarter;
}

QImage VideoDecoder::frameAt(Time t, int w, int h, qint64* decodeNs) {
    QElapsedTimer timer;
    if (decodeNs) timer.start();
    AVFrame* f = decodedFrameAt(t);
    if (decodeNs) *decodeNs += timer.nsecsElapsed();
    if (!f || w <= 0 || h <= 0) return QImage();
    if (m_orientation.swapsAxes()) std::swap(w, h);
    if (f->format==AV_PIX_FMT_NV12 && f->width==3840 && f->height==2160 && w<=960 && h<=540)
        f=quarterNV12(f);
    QImage img(w, h, QImage::Format_ARGB32);
    AVFrame dst;
    memset(&dst, 0, sizeof(dst));
    dst.width = w;
    dst.height = h;
    dst.format = AV_PIX_FMT_BGRA;  // == QImage::Format_ARGB32 on little-endian
    dst.data[0] = img.bits();
    dst.linesize[0] = int(img.bytesPerLine());
    if (!scaleInto(f, &dst)) return QImage();
    if (!m_orientation.isIdentity()) {
        QTransform rotation;
        rotation.rotate(m_orientation.clockwise);
        const QTransform mirror = QTransform::fromScale(m_orientation.mirror ? -1 : 1, 1);
        return img.transformed(rotation * mirror);
    }
    return img;
}
