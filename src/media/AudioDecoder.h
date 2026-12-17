#pragma once
#include "core/Types.h"
#include <QString>
#include <vector>

struct AVFormatContext;
struct AVCodecContext;
struct AVFrame;
struct AVPacket;
struct SwrContext;

// Decodes an audio stream to interleaved stereo float at a fixed output rate.
class AudioDecoder {
public:
    AudioDecoder();
    ~AudioDecoder();
    AudioDecoder(const AudioDecoder&) = delete;
    AudioDecoder& operator=(const AudioDecoder&) = delete;

    bool open(const QString& path, int outRate);
    void close();
    bool isOpen() const { return m_fmt != nullptr; }

    // Reads `frames` stereo frames starting at source sample position `pos`
    // (in output-rate samples). Missing data is zero-filled. out: frames*2 floats.
    void read(int64_t pos, int frames, float* out);

private:
    void seekTo(int64_t pos);
    bool decodeMore();

    AVFormatContext* m_fmt = nullptr;
    AVCodecContext* m_ctx = nullptr;
    AVFrame* m_frame = nullptr;
    AVPacket* m_pkt = nullptr;
    SwrContext* m_swr = nullptr;
    int m_stream = -1;
    int m_rate = 48000;
    bool m_eof = false;
    bool m_needStart = true;   // fifo start position unknown after a seek
    int64_t m_fifoStart = 0;   // sample position of m_fifo[0]
    std::vector<float> m_fifo; // interleaved stereo
    size_t m_fifoHead = 0;     // consumed samples (stereo frames) in m_fifo
    Time m_startTime = 0;
};
