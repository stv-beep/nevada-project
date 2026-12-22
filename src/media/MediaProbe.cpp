#include "media/MediaProbe.h"
#include "ui/Language.h"
#include "media/VideoDecoder.h"
#include <QFileInfo>
#include <QImageReader>

namespace MediaProbe {

QString ffmpegErr(int code) {
    char buf[AV_ERROR_MAX_STRING_SIZE] = {0};
    av_strerror(code, buf, sizeof(buf));
    return QString::fromUtf8(buf);
}

bool isImageFile(const QString& path) {
    static const QStringList exts = {"png", "jpg", "jpeg", "bmp", "gif", "tif", "tiff", "webp"};
    return exts.contains(QFileInfo(path).suffix().toLower());
}

bool probe(const QString& path, MediaInfo& out, QString* error) {
    out.path = path;
    if (isImageFile(path)) {
        QImageReader r(path);
        QSize s = r.size();
        if (!s.isValid()) {
            if (error) *error = r.errorString();
            return false;
        }
        out.hasVideo = true;
        out.isImage = true;
        out.width = s.width();
        out.height = s.height();
        out.duration = 0;  // infinite
        return true;
    }

    AVFormatContext* fmt = nullptr;
    QByteArray p = path.toUtf8();
    int r = avformat_open_input(&fmt, p.constData(), nullptr, nullptr);
    if (r < 0) {
        if (error) *error = ffmpegErr(r);
        return false;
    }
    avformat_find_stream_info(fmt, nullptr);
    int vs = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    int as = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (vs >= 0 && (fmt->streams[vs]->disposition & AV_DISPOSITION_ATTACHED_PIC)) vs = -1;

    if (fmt->duration > 0) out.duration = av_rescale_q(fmt->duration, AV_TIME_BASE_Q, {1, 1000000});
    if (vs >= 0) {
        AVStream* s = fmt->streams[vs];
        out.hasVideo = true;
        out.width = s->codecpar->width;
        out.height = s->codecpar->height;
        const auto orientation = VideoOrientation::fromCodec(s->codecpar);
        out.hasVideoOrientation = !orientation.isIdentity();
        if (orientation.swapsAxes()) std::swap(out.width, out.height);
        AVRational fr = av_guess_frame_rate(fmt, s, nullptr);
        out.fps = {fr.num, fr.den ? fr.den : 1};
        out.videoCodec = avcodec_get_name(s->codecpar->codec_id);
        if (s->duration > 0)
            out.duration = std::max<Time>(out.duration, av_rescale_q(s->duration, s->time_base, {1, 1000000}));
    }
    if (as >= 0) {
        AVStream* s = fmt->streams[as];
        out.hasAudio = true;
        out.sampleRate = s->codecpar->sample_rate;
        out.channels = s->codecpar->ch_layout.nb_channels;
        out.audioCodec = avcodec_get_name(s->codecpar->codec_id);
    }
    avformat_close_input(&fmt);
    if (!out.hasVideo && !out.hasAudio) {
        if (error) *error = Ui::text("El archivo no contiene pistas de vídeo ni de audio.");
        return false;
    }
    if (out.duration <= 0) out.duration = 10 * kSecond;
    return true;
}

QImage thumbnail(const MediaInfo& m, int w, int h) {
    if (m.isImage) {
        QImageReader reader(m.path);
        reader.setScaledSize(reader.size().scaled(w, h, Qt::KeepAspectRatio));
        return reader.read();
    }
    if (!m.hasVideo) return QImage();
    VideoDecoder dec;
    if (!dec.open(m.path, false)) return QImage();
    int tw = w, th = h;
    if (m.width > 0 && m.height > 0) {
        double a = double(m.width) / m.height;
        if (a > double(w) / h) th = int(w / a); else tw = int(h * a);
    }
    Time t = std::min<Time>(m.duration / 10, 2 * kSecond);
    return dec.frameAt(t, std::max(2, tw & ~1), std::max(2, th & ~1));
}

}  // namespace MediaProbe
