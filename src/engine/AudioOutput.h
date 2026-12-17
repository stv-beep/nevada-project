#pragma once
#include <atomic>
#include <functional>
#include <thread>

// Minimal low-overhead audio output based on WinMM waveOut (no extra deps).
class AudioOutput {
public:
    using FillFn = std::function<void(float* interleavedStereo, int frames)>;
    ~AudioOutput() { stop(); }
    bool start(int sampleRate, FillFn fill);
    void stop();
    bool running() const { return m_running; }

private:
    void loop();
    FillFn m_fill;
    int m_rate = 48000;
    std::thread m_thread;
    std::atomic<bool> m_running{false};
    void* m_wave = nullptr;
    void* m_event = nullptr;
};
