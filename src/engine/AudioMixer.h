#pragma once
#include "core/Project.h"
#include "engine/StereoPeak.h"
#include "media/AudioDecoder.h"
#include <map>
#include <memory>
#include <vector>

// Mixes all audio tracks of a project into interleaved stereo float.
// One instance per thread (owns its decoders).
class AudioMixer {
public:
    explicit AudioMixer(int sampleRate = 48000) : m_rate(sampleRate) {}
    // timeline position in samples (at sampleRate)
    void mix(const ProjectData& p, int64_t pos, int frames, float* out, StereoPeak* peak=nullptr);
    void clearCache() { m_pool.clear(); }
    int sampleRate() const { return m_rate; }

private:
    struct Pooled {
        std::unique_ptr<AudioDecoder> dec;
        int64_t nextPos = -1;
        uint64_t lastUse = 0;
    };
    AudioDecoder* acquire(const MediaInfo& m, int64_t srcPos);
    int m_rate;
    uint64_t m_stamp = 0;
    std::map<int, std::vector<Pooled>> m_pool;
    std::vector<float> m_tmp;
};
