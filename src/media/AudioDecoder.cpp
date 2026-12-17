#include "media/AudioDecoder.h"
#include <algorithm>
#include <cstring>

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}

AudioDecoder::AudioDecoder() {}
AudioDecoder::~AudioDecoder() { close(); }

void AudioDecoder::close() {
    swr_free(&m_swr);
    av_frame_free(&m_frame);
    av_packet_free(&m_pkt);
    avcodec_free_context(&m_ctx);
    if (m_fmt) avformat_close_input(&m_fmt);
    m_fifo.clear();
    m_fifoHead = 0;
    m_stream = -1;
}

bool AudioDecoder::open(const QString& path, int outRate) {
    close();
    m_rate = outRate;
    QByteArray p = path.toUtf8();
    if (avformat_open_input(&m_fmt, p.constData(), nullptr, nullptr) < 0) return false;
    if (avformat_find_stream_info(m_fmt, nullptr) < 0) { close(); return false; }
    const AVCodec* codec = nullptr;
    m_stream = av_find_best_stream(m_fmt, AVMEDIA_TYPE_AUDIO, -1, -1, &codec, 0);
    if (m_stream < 0 || !codec) { close(); return false; }
    for (unsigned i = 0; i < m_fmt->nb_streams; ++i)
        if (int(i) != m_stream) m_fmt->streams[i]->discard = AVDISCARD_ALL;
    AVStream* st = m_fmt->streams[m_stream];
    m_ctx = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(m_ctx, st->codecpar);
    m_ctx->pkt_timebase = st->time_base;
    if (avcodec_open2(m_ctx, codec, nullptr) < 0) { close(); return false; }
    if (m_ctx->ch_layout.order == AV_CHANNEL_ORDER_UNSPEC)
        av_channel_layout_default(&m_ctx->ch_layout, m_ctx->ch_layout.nb_channels);

    AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
    if (swr_alloc_set_opts2(&m_swr, &stereo, AV_SAMPLE_FMT_FLT, m_rate,
                            &m_ctx->ch_layout, m_ctx->sample_fmt, m_ctx->sample_rate, 0, nullptr) < 0 ||
        swr_init(m_swr) < 0) {
        close();
        return false;
    }
    m_startTime = st->start_time != AV_NOPTS_VALUE ? av_rescale_q(st->start_time, st->time_base, {1, 1000000}) : 0;
    m_frame = av_frame_alloc();
    m_pkt = av_packet_alloc();
    m_needStart = true;
    m_fifoStart = 0;
    m_eof = false;
    return true;
}

void AudioDecoder::seekTo(int64_t pos) {
    AVStream* st = m_fmt->streams[m_stream];
    Time t = Time(double(pos) * 1000000.0 / m_rate) + m_startTime;
    int64_t ts = av_rescale_q(std::max<Time>(0, t), {1, 1000000}, st->time_base);
    av_seek_frame(m_fmt, m_stream, ts, AVSEEK_FLAG_BACKWARD);
    avcodec_flush_buffers(m_ctx);
    swr_init(m_swr);
    m_fifo.clear();
    m_fifoHead = 0;
    m_needStart = true;
    m_eof = false;
}

bool AudioDecoder::decodeMore() {
    for (;;) {
        int r = avcodec_receive_frame(m_ctx, m_frame);
        if (r == 0) {
            if (m_needStart) {
                int64_t pts = m_frame->best_effort_timestamp;
                Time t = pts == AV_NOPTS_VALUE ? 0
                         : av_rescale_q(pts, m_fmt->streams[m_stream]->time_base, {1, 1000000}) - m_startTime;
                m_fifoStart = int64_t(double(t) * m_rate / 1000000.0);
                m_needStart = false;
            }
            int maxOut = swr_get_out_samples(m_swr, m_frame->nb_samples);
            size_t old = m_fifo.size();
            m_fifo.resize(old + size_t(maxOut) * 2);
            uint8_t* outp = reinterpret_cast<uint8_t*>(m_fifo.data() + old);
            int got = swr_convert(m_swr, &outp, maxOut, (const uint8_t**)m_frame->extended_data, m_frame->nb_samples);
            m_fifo.resize(old + size_t(std::max(0, got)) * 2);
            av_frame_unref(m_frame);
            return true;
        }
        if (r == AVERROR_EOF) { m_eof = true; return false; }
        if (r != AVERROR(EAGAIN)) { m_eof = true; return false; }
        r = av_read_frame(m_fmt, m_pkt);
        if (r < 0) {
            avcodec_send_packet(m_ctx, nullptr);
            continue;
        }
        if (m_pkt->stream_index == m_stream) avcodec_send_packet(m_ctx, m_pkt);
        av_packet_unref(m_pkt);
    }
}

void AudioDecoder::read(int64_t pos, int frames, float* out) {
    std::memset(out, 0, sizeof(float) * size_t(frames) * 2);
    if (!m_fmt || frames <= 0) return;
    int64_t curPos = m_fifoStart + int64_t(m_fifoHead);
    int64_t avail = int64_t(m_fifo.size() / 2) - int64_t(m_fifoHead);
    // discontinuity -> seek
    if (m_needStart || pos < curPos - 64 || pos > curPos + avail + m_rate / 2) {
        seekTo(pos);
        if (!decodeMore()) return;
    }
    // fill until we cover pos+frames
    while (!m_eof && m_fifoStart + int64_t(m_fifo.size() / 2) < pos + frames) {
        if (!decodeMore()) break;
    }
    int64_t fifoFrames = int64_t(m_fifo.size() / 2);
    for (int i = 0; i < frames; ++i) {
        int64_t idx = pos + i - m_fifoStart;
        if (idx < 0 || idx >= fifoFrames) continue;
        out[i * 2] = m_fifo[size_t(idx) * 2];
        out[i * 2 + 1] = m_fifo[size_t(idx) * 2 + 1];
    }
    // drop consumed data (keep a little history for tiny rewinds)
    int64_t consumedTo = std::min(fifoFrames, pos + frames - m_fifoStart - 256);
    if (consumedTo > 48000) {
        m_fifo.erase(m_fifo.begin(), m_fifo.begin() + size_t(consumedTo) * 2);
        m_fifoStart += consumedTo;
    }
    m_fifoHead = size_t(std::max<int64_t>(0, pos + frames - m_fifoStart));
}
