#include "media/VideoDecoder.h"
#include <algorithm>

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}

static const Time kUs = 1000000;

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
    av_packet_free(&m_pkt);
    avcodec_free_context(&m_ctx);
    av_buffer_unref(&m_hwDevice);
    if (m_fmt) avformat_close_input(&m_fmt);
    m_stream = -1;
    m_hasCur = false;
    m_hwActive = false;
}

int VideoDecoder::width() const { return m_ctx ? m_ctx->width : 0; }
int VideoDecoder::height() const { return m_ctx ? m_ctx->height : 0; }

bool VideoDecoder::open(const QString& path, bool hwAccel) {
    close();
    QByteArray p = path.toUtf8();
    if (avformat_open_input(&m_fmt, p.constData(), nullptr, nullptr) < 0) return false;
    if (avformat_find_stream_info(m_fmt, nullptr) < 0) { close(); return false; }
    const AVCodec* codec = nullptr;
    m_stream = av_find_best_stream(m_fmt, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
    if (m_stream < 0 || !codec) { close(); return false; }
    AVStream* st = m_fmt->streams[m_stream];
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
        m_ctx->thread_count = 0;  // auto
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
    m_eof = false;
    m_hasCur = false;
    return true;
}

// Decodes the next frame into m_cur. Returns 0 on success.
int VideoDecoder::decodeNext() {
    for (;;) {
        int r = avcodec_receive_frame(m_ctx, m_frame);
        if (r == 0) {
            AVFrame* src = m_frame;
            if (m_frame->format == AV_PIX_FMT_D3D11) {
                av_frame_unref(m_swFrame);
                if (av_hwframe_transfer_data(m_swFrame, m_frame, 0) < 0) {
                    av_frame_unref(m_frame);
                    continue;
                }
                av_frame_copy_props(m_swFrame, m_frame);
                src = m_swFrame;
            }
            Time pts = framePts(m_frame);
            av_frame_unref(m_cur);
            av_frame_move_ref(m_cur, src);
            if (src != m_frame) av_frame_unref(m_frame);
            m_curPts = pts;
            m_hasCur = true;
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
    // Already showing the right frame?
    if (m_hasCur && t >= m_curPts && (t < m_curPts + m_frameDur || m_eof)) return m_cur;

    // Seek if going backwards or jumping far ahead
    if (!m_hasCur || t < m_curPts || t > m_curPts + 3 * kUs) {
        seekTo(t);
    }
    int guard = 0;
    for (;;) {
        if (m_eof) break;
        if (decodeNext() < 0) break;
        if (m_curPts + m_frameDur > t) break;
        if (++guard > 2000) break;
    }
    return m_hasCur ? m_cur : nullptr;
}

bool VideoDecoder::scaleInto(AVFrame* src, AVFrame* dst) {
    if (!src || !dst) return false;
    m_sws = sws_getCachedContext(m_sws, src->width, src->height, AVPixelFormat(src->format),
                                 dst->width, dst->height, AVPixelFormat(dst->format),
                                 SWS_BILINEAR, nullptr, nullptr, nullptr);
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

QImage VideoDecoder::frameAt(Time t, int w, int h) {
    AVFrame* f = decodedFrameAt(t);
    if (!f || w <= 0 || h <= 0) return QImage();
    QImage img(w, h, QImage::Format_ARGB32);
    AVFrame dst;
    memset(&dst, 0, sizeof(dst));
    dst.width = w;
    dst.height = h;
    dst.format = AV_PIX_FMT_BGRA;  // == QImage::Format_ARGB32 on little-endian
    dst.data[0] = img.bits();
    dst.linesize[0] = int(img.bytesPerLine());
    if (!scaleInto(f, &dst)) return QImage();
    return img;
}
