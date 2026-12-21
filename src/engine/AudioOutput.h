#pragma once
#include "engine/StereoPeak.h"
#include <atomic>
#include <functional>
#include <mutex>
#include <thread>

// Minimal low-overhead audio output based on WinMM waveOut (no extra deps).
class AudioOutput {
public:
    using FillFn = std::function<StereoPeak(float* interleavedStereo, int frames)>;
    ~AudioOutput() { stop(); }
    bool start(int sampleRate, FillFn fill);
    void stop();
    StereoPeak takePeak();
    bool running() const { return m_running; }

private:
    void loop();
    FillFn m_fill;
    int m_rate = 48000;
    std::thread m_thread;
    std::mutex m_peakMutex;
    StereoPeak m_peak;
    std::atomic<bool> m_running{false};
    void* m_wave = nullptr;
    void* m_event = nullptr;
};
