#include "engine/AudioMixer.h"
#include "engine/Compositor.h"
#include <algorithm>
#include <cstring>

AudioDecoder* AudioMixer::acquire(const MediaInfo& m, int64_t srcPos) {
    auto& pool = m_pool[m.id];
    Pooled* best = nullptr;
    for (auto& pd : pool) {
        if (pd.lastUse == m_stamp) continue;
        if (pd.nextPos >= 0 && std::llabs(srcPos - pd.nextPos) < m_rate / 4) { best = &pd; break; }
    }
    if (!best) {
        if (pool.size() < 3) {
            Pooled pd;
            pd.dec.reset(new AudioDecoder);
            if (!pd.dec->open(m.path, m_rate)) return nullptr;
            pool.push_back(std::move(pd));
            best = &pool.back();
        } else {
            for (auto& pd : pool)
                if (pd.lastUse != m_stamp && (!best || pd.lastUse < best->lastUse)) best = &pd;
            if (!best) return nullptr;
        }
    }
    best->lastUse = m_stamp;
    return best->dec.get();
}

void AudioMixer::mix(const ProjectData& p, int64_t pos, int frames, float* out) {
    ++m_stamp;
    std::memset(out, 0, sizeof(float) * size_t(frames) * 2);
    bool anySolo = false;
    for (const auto& tr : p.tracks)
        if (tr.type == TrackType::Audio && tr.solo) anySolo = true;

    const double toUs = 1000000.0 / m_rate;
    Time rangeStart = Time(pos * toUs);
    Time rangeEnd = Time((pos + frames) * toUs);
    if (int(m_tmp.size()) < frames * 2) m_tmp.resize(size_t(frames) * 2);

    for (const auto& tr : p.tracks) {
        if (tr.type != TrackType::Audio || tr.mute || (anySolo && !tr.solo)) continue;
        for (const auto& e : tr.events) {
            if (e.end() <= rangeStart || e.start >= rangeEnd) continue;
            const MediaInfo* m = p.findMedia(e.mediaId);
            if (!m || !m->hasAudio) continue;
            int64_t evStart = int64_t(double(e.start) / toUs);
            int64_t evEnd = int64_t(double(e.end()) / toUs);
            int64_t a = std::max(pos, evStart), b = std::min(pos + frames, evEnd);
            int n = int(b - a);
            if (n <= 0) continue;
            int64_t srcPos = int64_t(double(e.offset) / toUs) + (a - evStart);
            AudioDecoder* d = acquire(*m, srcPos);
            if (!d) continue;
            d->read(srcPos, n, m_tmp.data());
            // remember where this decoder will continue
            for (auto& pd : m_pool[m->id])
                if (pd.dec.get() == d) pd.nextPos = srcPos + n;
            float* dst = out + (a - pos) * 2;
            for (int i = 0; i < n; ++i) {
                Time t = Time((a + i) * toUs);
                float g = float(e.gain * tr.level * eventFade(e, t));
                dst[i * 2] += m_tmp[size_t(i) * 2] * g;
                dst[i * 2 + 1] += m_tmp[size_t(i) * 2 + 1] * g;
            }
        }
    }
    for (int i = 0; i < frames * 2; ++i) out[i] = std::clamp(out[i], -1.0f, 1.0f);
}
