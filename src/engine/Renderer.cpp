#include "engine/Renderer.h"
#include "ui/Language.h"
#include "engine/Compositor.h"
#include "engine/AudioMixer.h"
#include "media/MediaProbe.h"
#include <QElapsedTimer>
#include <QFile>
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

void applyEncoderOptions(const QString& name, AVDictionary** opts, bool fast) {
    if (name.contains("nvenc")) {
        av_dict_set(opts, "preset", fast ? "p2" : "p5", 0);
        av_dict_set(opts, "tune", "hq", 0);
        av_dict_set(opts, "rc", "vbr", 0);
        av_dict_set(opts, "spatial-aq", "1", 0);
    } else if (name.contains("amf")) {
        av_dict_set(opts, "quality", fast ? "speed" : "quality", 0);
        av_dict_set(opts, "rc", "vbr_peak", 0);
    } else if (name.contains("qsv")) {
        av_dict_set(opts, "preset", fast ? "veryfast" : "medium", 0);
    } else if (name == "libx264") {
        av_dict_set(opts, "preset", fast ? "veryfast" : "medium", 0);
    } else if (name == "libx265") {
        av_dict_set(opts, "preset", fast ? "veryfast" : "fast", 0);
    } else if (name == "libsvtav1") {
        av_dict_set(opts, "preset", fast ? "10" : "8", 0);
    }
}

AVCodecContext* makeVideoEncoder(const QString& name, int w, int h, Rational fps, int64_t bitrate, bool globalHeader, QString* err, bool fast=false) {
    const AVCodec* codec = avcodec_find_encoder_by_name(name.toUtf8().constData());
    if (!codec) { if (err) *err = Ui::text("Codificador no encontrado: ") + name; return nullptr; }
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
    applyEncoderOptions(name, &opts, fast);
    int r = avcodec_open2(c, codec, &opts);
    av_dict_free(&opts);
    if (r < 0) {
        if (err) *err = QString(Ui::text("No se pudo abrir el codificador %1: %2")).arg(name, MediaProbe::ffmpegErr(r));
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
        {"libopenh264", "CPU OpenH264 - H.264", "H.264", false},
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
    bool ok = m_s.stillImage ? renderStill(err) : render(err);
    if (m_cancel) emit done(false, Ui::text("Exportación cancelada"));
    else emit done(ok, ok ? QString(Ui::text("Vídeo exportado a %1")).arg(m_s.path) : err);
}

bool Renderer::renderStill(QString& err) {
    Compositor compositor(false);
    const auto image = compositor.compose(*m_project, m_s.start, m_s.width, m_s.height);
    if (m_cancel) return false;
    QFile file(m_s.path);
    if (file.open(QIODevice::WriteOnly) && image.save(&file, "PNG") && file.flush()) return true;
    err = file.errorString();
    return false;
}

bool Renderer::render(QString& err) {
    const ProjectData& p = *m_project;
    const int W = m_s.width & ~1, H = m_s.height & ~1;
    const Rational fps = m_s.fps;
    int64_t startFrame = timeToFrame(m_s.start, fps);
    int64_t endFrame = timeToFrame(m_s.end, fps);
    int64_t total = endFrame - startFrame;
    if (total <= 0) { err = Ui::text("No hay nada que exportar en el intervalo seleccionado."); return false; }

    AVFormatContext* oc = nullptr;
    AVCodecContext* vctx = nullptr;
    AVCodecContext* actx = nullptr;
    AVFrame* vframe = nullptr;
    AVFrame* aframe = nullptr;
    AVFrame* rgbFrame = nullptr;
    AVPacket* pkt = av_packet_alloc();
    SwsContext* rgb2yuv = nullptr;

    Guard cleanup{[&] {

        if (oc && !(oc->oformat->flags & AVFMT_NOFILE)) avio_closep(&oc->pb);
        avformat_free_context(oc);
        avcodec_free_context(&vctx);
        avcodec_free_context(&actx);
        av_frame_free(&vframe);
        av_frame_free(&aframe);
        av_frame_free(&rgbFrame);
        av_packet_free(&pkt);
        sws_freeContext(rgb2yuv);
    }};

    QByteArray path = m_s.path.toUtf8();
    if (avformat_alloc_output_context2(&oc, nullptr, nullptr, path.constData()) < 0 || !oc) {
        err = Ui::text("Contenedor de salida no compatible.");
        return false;
    }
    bool globalHeader = oc->oformat->flags & AVFMT_GLOBALHEADER;
    vctx = makeVideoEncoder(m_s.encoder, W, H, fps, int64_t(m_s.bitrateMbps) * 1000000, globalHeader, &err, m_s.fastEncode);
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
        if (avcodec_open2(actx, ac, nullptr) < 0) { err = Ui::text("No se pudo abrir el codificador AAC."); return false; }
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
        if (r < 0) { err = Ui::text("No se pudo escribir el archivo: ") + MediaProbe::ffmpegErr(r); return false; }
    }
    AVDictionary* mux = nullptr;
    if (m_s.fastStart) av_dict_set(&mux, "movflags", "+faststart", 0);
    int r = avformat_write_header(oc, &mux);
    av_dict_free(&mux);
    if (r < 0) { err = Ui::text("No se pudo escribir la cabecera: ") + MediaProbe::ffmpegErr(r); return false; }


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
    QImage composition;
    QThreadPool layerWorkers;
    layerWorkers.setMaxThreadCount(2);
    Compositor::CompositionTiming compositionTiming;
    QElapsedTimer stageClock;
    qint64 prepareNs=0, outputColorNs=0, encodeNs=0, audioNs=0;
    qint64 lastReport = 0;
    int64_t lastFrame = 0;
    double renderRate = 0;
    for (int64_t n = 0; n < total && !m_cancel; ++n) {
        if(m_s.profileStages) stageClock.start();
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
        } else if (layers.size() == 1 && layers[0].media && !layers[0].media->isImage && layers[0].opacity >= 0.999 &&
                   !layers[0].media->hasVideoOrientation &&
                   layers[0].event->color.isNeutral() && layers[0].framing==Framing{} &&
                   layers[0].rect == QRect(0, 0, W, H)) {
            // Fast path: decode -> scale/convert straight into the encoder frame
            AVFrame* src = comp.decodedFrame(layers[0], t);
            if (src && comp.lastDecoder()) done = comp.lastDecoder()->scaleInto(src, vframe);
        }
        if (!done) {
            if (composition.isNull()) composition = QImage(W, H, QImage::Format_ARGB32_Premultiplied);
            comp.composeInto(layers, t, composition, m_s.profileStages?&compositionTiming:nullptr,
                             layers.size()>1?&layerWorkers:nullptr);
            if(m_s.profileStages){
                prepareNs+=stageClock.nsecsElapsed();
                stageClock.start();
            }
            if (!rgb2yuv) {
                rgb2yuv = sws_alloc_context();
                rgbFrame = av_frame_alloc();
                if (!rgb2yuv || !rgbFrame) {
                    err = Ui::text("No se pudo preparar la conversión de color.");
                    return false;
                }
                rgbFrame->width = rgb2yuv->src_w = rgb2yuv->dst_w = W;
                rgbFrame->height = rgb2yuv->src_h = rgb2yuv->dst_h = H;
                rgbFrame->format = rgb2yuv->src_format = AV_PIX_FMT_BGRA;
                rgb2yuv->dst_format = AVPixelFormat(vframe->format);
                rgb2yuv->flags = SWS_BICUBIC;
                rgb2yuv->threads = W * int64_t(H) >= 3840 * 2160 ? 4 : 1;
                const int* coefRgb = sws_getCoefficients(SWS_CS_DEFAULT);
                const int* coef709 = sws_getCoefficients(SWS_CS_ITU709);
                if (sws_init_context(rgb2yuv, nullptr, nullptr) < 0 ||
                    sws_setColorspaceDetails(rgb2yuv, coefRgb, 1, coef709, 0, 0, 1 << 16, 1 << 16) < 0) {
                    err = Ui::text("No se pudo preparar la conversión de color.");
                    return false;
                }
            }
            // swscale borrows the image for the duration of this synchronous conversion.
            rgbFrame->data[0] = const_cast<uint8_t*>(composition.constBits());
            rgbFrame->linesize[0] = int(composition.bytesPerLine());
            rgbFrame->buf[0] = av_buffer_create(rgbFrame->data[0], composition.sizeInBytes(),
                                                [](void*, uint8_t*) {}, nullptr, AV_BUFFER_FLAG_READONLY);
            const int converted = rgbFrame->buf[0] ? sws_scale_frame(rgb2yuv, vframe, rgbFrame) : AVERROR(ENOMEM);
            av_buffer_unref(&rgbFrame->buf[0]);
            if (converted < 0) {
                err = Ui::text("No se pudo preparar la conversión de color.");
                return false;
            }
            if(m_s.profileStages) outputColorNs+=stageClock.nsecsElapsed();
        }
        else if(m_s.profileStages) prepareNs+=stageClock.nsecsElapsed();
        if(m_s.profileStages) stageClock.start();
        vframe->pts = n;
        if (avcodec_send_frame(vctx, vframe) < 0 || !writePackets(vctx, vst)) {
            err = Ui::text("Error al codificar el vídeo.");
            return false;
        }
        if(m_s.profileStages){
            encodeNs+=stageClock.nsecsElapsed();
            stageClock.start();
        }
        int64_t audioTarget = int64_t(double(frameToTime(n + 1, fps)) * rate / kSecond);
        if (!encodeAudioUntil(audioTarget)) { err = Ui::text("Error al codificar el audio."); return false; }
        if(m_s.profileStages) audioNs+=stageClock.nsecsElapsed();

        qint64 ms = timer.elapsed();
        if (n == 0 || ms - lastReport > 200 || n == total - 1) {
            const auto interval = ms - lastReport;
            if (interval > 0) {
                const double recent = (n + 1 - lastFrame) * 1000. / interval;
                const double weight = 1. - std::exp(-interval / 4000.);
                renderRate = renderRate > 0 ? renderRate + weight * (recent - renderRate) : recent;
            }
            lastFrame = n + 1;
            lastReport = ms;
            emit progress(int(n + 1), int(total), renderRate, t, int(layers.size()), !done);
        }
    }
    if (m_cancel) return false;
    if(m_s.profileStages){
        fprintf(stderr,"Stages (wall ms): prepare %.0f, convert output %.0f, encode/write video %.0f, audio %.0f\n",
                prepareNs/1e6,outputColorNs/1e6,encodeNs/1e6,audioNs/1e6);
        fprintf(stderr,"General RGB compositor (%d frames, sum across layers in ms): decode/download %.0f, prepare images %.0f, paint %.0f\n",
                compositionTiming.frames,compositionTiming.decodeNs/1e6,compositionTiming.scaleNs/1e6,compositionTiming.paintNs/1e6);
    }
    emit finalizing();
    if (avcodec_send_frame(vctx, nullptr) < 0 || !writePackets(vctx, vst) ||
        (actx && (avcodec_send_frame(actx, nullptr) < 0 || !writePackets(actx, ast)))) {
        err = Ui::text("Error al escribir los últimos fotogramas.");
        return false;
    }

    int trailer = av_write_trailer(oc);
    int closed = avio_closep(&oc->pb);
    if (trailer < 0 || closed < 0) {
        err = MediaProbe::ffmpegErr(trailer < 0 ? trailer : closed);
        return false;
    }
    return true;
}
