#include "engine/Renderer.h"
#include "engine/Compositor.h"
#include "engine/AudioMixer.h"
#include "media/MediaProbe.h"
#include <QElapsedTimer>
#include <vector>
#include <functional>

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/opt.h>
#include <libavutil/imgutils.h>
#include <libavutil/channel_layout.h>
#include <libswscale/swscale.h>
}

namespace {
struct Guard {
    std::function<void()> f;
    ~Guard() { if (f) f(); }
};

bool isHwEncoder(const QString& n) {
    return n.contains("nvenc") || n.contains("amf") || n.contains("qsv");
}

void applyEncoderOptions(const QString& name, AVDictionary** opts) {
    if (name.contains("nvenc")) {
        av_dict_set(opts, "preset", "p5", 0);
        av_dict_set(opts, "tune", "hq", 0);
        av_dict_set(opts, "rc", "vbr", 0);
        av_dict_set(opts, "spatial-aq", "1", 0);
    } else if (name.contains("amf")) {
        av_dict_set(opts, "quality", "quality", 0);
        av_dict_set(opts, "rc", "vbr_peak", 0);
    } else if (name.contains("qsv")) {
        av_dict_set(opts, "preset", "medium", 0);
    } else if (name == "libx264") {
        av_dict_set(opts, "preset", "medium", 0);
    } else if (name == "libx265") {
        av_dict_set(opts, "preset", "fast", 0);
    } else if (name == "libsvtav1") {
        av_dict_set(opts, "preset", "8", 0);
    }
}

AVCodecContext* makeVideoEncoder(const QString& name, int w, int h, Rational fps, int64_t bitrate, bool globalHeader, QString* err) {
    const AVCodec* codec = avcodec_find_encoder_by_name(name.toUtf8().constData());
    if (!codec) { if (err) *err = "Encoder not found: " + name; return nullptr; }
    AVCodecContext* c = avcodec_alloc_context3(codec);
    c->width = w;
    c->height = h;
    c->time_base = {fps.den, fps.num};
    c->framerate = {fps.num, fps.den};
    c->pix_fmt = isHwEncoder(name) ? AV_PIX_FMT_NV12 : AV_PIX_FMT_YUV420P;
    c->bit_rate = bitrate;
    c->rc_max_rate = bitrate * 3 / 2;
    c->rc_buffer_size = int(std::min<int64_t>(bitrate * 2, INT32_MAX));
    c->gop_size = std::max(1, int(fps.value() * 2 + 0.5));
    c->color_range = AVCOL_RANGE_MPEG;
    c->colorspace = AVCOL_SPC_BT709;
    c->color_primaries = AVCOL_PRI_BT709;
    c->color_trc = AVCOL_TRC_BT709;
    c->sample_aspect_ratio = {1, 1};
    if (globalHeader) c->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    AVDictionary* opts = nullptr;
    applyEncoderOptions(name, &opts);
    int r = avcodec_open2(c, codec, &opts);
    av_dict_free(&opts);
    if (r < 0) {
        if (err) *err = QString("Cannot open encoder %1: %2").arg(name, MediaProbe::ffmpegErr(r));
        avcodec_free_context(&c);
        return nullptr;
    }
    return c;
}
}  // namespace

const QList<EncoderOption>& Renderer::allEncoders() {
    static const QList<EncoderOption> list = {
        {"h264_nvenc", "NVIDIA NVENC - H.264", "H.264", true},
        {"hevc_nvenc", "NVIDIA NVENC - HEVC (H.265)", "HEVC", true},
        {"av1_nvenc", "NVIDIA NVENC - AV1 (RTX 40+)", "AV1", true},
        {"h264_amf", "AMD AMF - H.264", "H.264", true},
        {"hevc_amf", "AMD AMF - HEVC (H.265)", "HEVC", true},
        {"av1_amf", "AMD AMF - AV1 (RX 7000+)", "AV1", true},
        {"h264_qsv", "Intel QuickSync - H.264", "H.264", true},
        {"hevc_qsv", "Intel QuickSync - HEVC (H.265)", "HEVC", true},
        {"libx264", "CPU x264 - H.264", "H.264", false},
        {"libx265", "CPU x265 - HEVC (H.265)", "HEVC", false},
        {"libsvtav1", "CPU SVT-AV1 - AV1", "AV1", false},
    };
    return list;
}

QList<EncoderOption> Renderer::availableEncoders() {
    static QList<EncoderOption> cache;
    static bool done = false;
    if (done) return cache;
    av_log_set_level(AV_LOG_QUIET);
    for (const auto& e : allEncoders()) {
        if (!e.hardware) {
            if (avcodec_find_encoder_by_name(e.name.toUtf8().constData())) cache.append(e);
            continue;
        }
        AVCodecContext* c = makeVideoEncoder(e.name, 1920, 1080, {60, 1}, 10000000, false, nullptr);
        if (c) {
            cache.append(e);
            avcodec_free_context(&c);
        }
    }
    av_log_set_level(AV_LOG_ERROR);
    done = true;
    return cache;
}

Renderer::Renderer(ProjectSnapshot project, RenderSettings s, QObject* parent)
    : QThread(parent), m_project(std::move(project)), m_s(std::move(s)) {}

void Renderer::run() {
    QString err;
    bool ok = render(err);
    if (m_cancel) emit done(false, "Render cancelled");
    else emit done(ok, ok ? QString("Rendered to %1").arg(m_s.path) : err);
}

bool Renderer::render(QString& err) {
    const ProjectData& p = *m_project;
    const int W = m_s.width & ~1, H = m_s.height & ~1;
    const Rational fps = m_s.fps;
    int64_t startFrame = timeToFrame(m_s.start, fps);
    int64_t endFrame = timeToFrame(m_s.end, fps);
    int64_t total = endFrame - startFrame;
    if (total <= 0) { err = "Nothing to render (empty range)"; return false; }

    AVFormatContext* oc = nullptr;
    AVCodecContext* vctx = nullptr;
    AVCodecContext* actx = nullptr;
    AVFrame* vframe = nullptr;
    AVFrame* aframe = nullptr;
    AVPacket* pkt = av_packet_alloc();
    SwsContext* rgb2yuv = nullptr;
    bool headerWritten = false;
    Guard cleanup{[&] {
        if (headerWritten) av_write_trailer(oc);
        if (oc && !(oc->oformat->flags & AVFMT_NOFILE)) avio_closep(&oc->pb);
        avformat_free_context(oc);
        avcodec_free_context(&vctx);
        avcodec_free_context(&actx);
        av_frame_free(&vframe);
        av_frame_free(&aframe);
        av_packet_free(&pkt);
        sws_freeContext(rgb2yuv);
    }};

    QByteArray path = m_s.path.toUtf8();
    if (avformat_alloc_output_context2(&oc, nullptr, nullptr, path.constData()) < 0 || !oc) {
        err = "Unsupported output container";
        return false;
    }
    bool globalHeader = oc->oformat->flags & AVFMT_GLOBALHEADER;
    vctx = makeVideoEncoder(m_s.encoder, W, H, fps, int64_t(m_s.bitrateMbps) * 1000000, globalHeader, &err);
    if (!vctx) return false;
    AVStream* vst = avformat_new_stream(oc, nullptr);
    avcodec_parameters_from_context(vst->codecpar, vctx);
    vst->time_base = vctx->time_base;
    vst->avg_frame_rate = vctx->framerate;

    bool hasAudio = false;
    for (const auto& t : p.tracks)
        if (t.type == TrackType::Audio && !t.events.empty()) hasAudio = true;
    hasAudio = hasAudio && m_s.audio;
    AVStream* ast = nullptr;
    const int rate = p.sampleRate > 0 ? p.sampleRate : 48000;
    if (hasAudio) {
        const AVCodec* ac = avcodec_find_encoder(AV_CODEC_ID_AAC);
        actx = avcodec_alloc_context3(ac);
        actx->sample_fmt = AV_SAMPLE_FMT_FLTP;
        actx->sample_rate = rate;
        AVChannelLayout st = AV_CHANNEL_LAYOUT_STEREO;
        av_channel_layout_copy(&actx->ch_layout, &st);
        actx->bit_rate = int64_t(m_s.audioKbps) * 1000;
        actx->time_base = {1, rate};
        if (globalHeader) actx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
        if (avcodec_open2(actx, ac, nullptr) < 0) { err = "Cannot open AAC encoder"; return false; }
        ast = avformat_new_stream(oc, nullptr);
        avcodec_parameters_from_context(ast->codecpar, actx);
        ast->time_base = actx->time_base;
        aframe = av_frame_alloc();
        aframe->format = AV_SAMPLE_FMT_FLTP;
        aframe->sample_rate = rate;
        av_channel_layout_copy(&aframe->ch_layout, &st);
        aframe->nb_samples = actx->frame_size > 0 ? actx->frame_size : 1024;
        av_frame_get_buffer(aframe, 0);
    }

    if (!(oc->oformat->flags & AVFMT_NOFILE)) {
        int r = avio_open(&oc->pb, path.constData(), AVIO_FLAG_WRITE);
        if (r < 0) { err = "Cannot write file: " + MediaProbe::ffmpegErr(r); return false; }
    }
    AVDictionary* mux = nullptr;
    av_dict_set(&mux, "movflags", "+faststart", 0);
    int r = avformat_write_header(oc, &mux);
    av_dict_free(&mux);
    if (r < 0) { err = "Cannot write header: " + MediaProbe::ffmpegErr(r); return false; }
    headerWritten = true;

    vframe = av_frame_alloc();
    vframe->format = vctx->pix_fmt;
    vframe->width = W;
    vframe->height = H;
    vframe->color_range = AVCOL_RANGE_MPEG;
    vframe->colorspace = AVCOL_SPC_BT709;
    av_frame_get_buffer(vframe, 0);

    auto writePackets = [&](AVCodecContext* c, AVStream* s) -> bool {
        for (;;) {
            int rr = avcodec_receive_packet(c, pkt);
            if (rr == AVERROR(EAGAIN) || rr == AVERROR_EOF) return true;
            if (rr < 0) return false;
            av_packet_rescale_ts(pkt, c->time_base, s->time_base);
            pkt->stream_index = s->index;
            if (av_interleaved_write_frame(oc, pkt) < 0) return false;
        }
    };

    Compositor comp(m_s.hwDecode);
    comp.setSmoothGaps(p.smoothGaps);
    AudioMixer mixer(rate);
    std::vector<float> abuf;
    int64_t audioWritten = 0;
    const int64_t audioStart = int64_t(double(frameToTime(startFrame, fps)) * rate / kSecond);

    auto encodeAudioUntil = [&](int64_t sampleTarget) -> bool {
        if (!actx) return true;
        const int n = aframe->nb_samples;
        abuf.resize(size_t(n) * 2);
        while (audioWritten < sampleTarget) {
            mixer.mix(p, audioStart + audioWritten, n, abuf.data());
            av_frame_make_writable(aframe);
            float* L = reinterpret_cast<float*>(aframe->data[0]);
            float* R = reinterpret_cast<float*>(aframe->data[1]);
            for (int i = 0; i < n; ++i) { L[i] = abuf[size_t(i) * 2]; R[i] = abuf[size_t(i) * 2 + 1]; }
            aframe->pts = audioWritten;
            audioWritten += n;
            if (avcodec_send_frame(actx, aframe) < 0 || !writePackets(actx, ast)) return false;
        }
        return true;
    };

    QElapsedTimer timer;
    timer.start();
    qint64 lastReport = 0;
    for (int64_t n = 0; n < total && !m_cancel; ++n) {
        Time t = frameToTime(startFrame + n, fps);
        av_frame_make_writable(vframe);
        auto layers = comp.layersAt(p, t, W, H);
        bool done = false;
        if (layers.empty()) {
            ptrdiff_t ls[4] = {vframe->linesize[0], vframe->linesize[1], vframe->linesize[2], vframe->linesize[3]};
            av_image_fill_black(vframe->data, ls, AVPixelFormat(vframe->format), AVCOL_RANGE_MPEG, W, H);
            done = true;
        } else if (comp.composeNV12(layers,t,vframe)) {
            done = true;
        } else if (layers.size() == 1 && !layers[0].media->isImage && layers[0].opacity >= 0.999 &&
                   layers[0].framing==Framing{} && layers[0].rect == QRect(0, 0, W, H)) {
            // Fast path: decode -> scale/convert straight into the encoder frame
            AVFrame* src = comp.decodedFrame(layers[0], t);
            if (src && comp.lastDecoder()) done = comp.lastDecoder()->scaleInto(src, vframe);
        }
        if (!done) {
            QImage img = comp.compose(p, t, W, H);
            rgb2yuv = sws_getCachedContext(rgb2yuv, W, H, AV_PIX_FMT_BGRA, W, H, AVPixelFormat(vframe->format),
                                           SWS_BICUBIC, nullptr, nullptr, nullptr);
            const int* coefRgb = sws_getCoefficients(SWS_CS_DEFAULT);
            const int* coef709 = sws_getCoefficients(SWS_CS_ITU709);
            sws_setColorspaceDetails(rgb2yuv, coefRgb, 1, coef709, 0, 0, 1 << 16, 1 << 16);
            const uint8_t* srcData[4] = {img.constBits(), nullptr, nullptr, nullptr};
            int srcLs[4] = {int(img.bytesPerLine()), 0, 0, 0};
            sws_scale(rgb2yuv, srcData, srcLs, 0, H, vframe->data, vframe->linesize);
        }
        vframe->pts = n;
        if (avcodec_send_frame(vctx, vframe) < 0 || !writePackets(vctx, vst)) {
            err = "Video encoding failed";
            return false;
        }
        int64_t audioTarget = int64_t(double(frameToTime(n + 1, fps)) * rate / kSecond);
        if (!encodeAudioUntil(audioTarget)) { err = "Audio encoding failed"; return false; }

        qint64 ms = timer.elapsed();
        if (ms - lastReport > 200 || n == total - 1) {
            lastReport = ms;
            emit progress(int(n + 1), int(total), ms > 0 ? (n + 1) * 1000.0 / ms : 0.0);
        }
    }
    if (m_cancel) return false;
    if (avcodec_send_frame(vctx, nullptr) < 0 || !writePackets(vctx, vst) ||
        (actx && (avcodec_send_frame(actx, nullptr) < 0 || !writePackets(actx, ast)))) {
        err = "Error al escribir los últimos fotogramas.";
        return false;
    }
    headerWritten = false;
    int trailer = av_write_trailer(oc);
    int closed = avio_closep(&oc->pb);
    if (trailer < 0 || closed < 0) {
        err = MediaProbe::ffmpegErr(trailer < 0 ? trailer : closed);
        return false;
    }
    return true;
}
