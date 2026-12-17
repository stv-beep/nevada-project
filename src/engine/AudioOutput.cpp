#include "engine/AudioOutput.h"
#include <windows.h>
#include <mmsystem.h>
#include <vector>
#include <algorithm>

static const int kBuffers = 6;
static const int kFrames = 1024;

bool AudioOutput::start(int sampleRate, FillFn fill) {
    stop();
    m_rate = sampleRate;
    m_fill = std::move(fill);
    WAVEFORMATEX wf = {};
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = 2;
    wf.nSamplesPerSec = DWORD(sampleRate);
    wf.wBitsPerSample = 16;
    wf.nBlockAlign = 4;
    wf.nAvgBytesPerSec = wf.nSamplesPerSec * wf.nBlockAlign;
    m_event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HWAVEOUT wo = nullptr;
    if (waveOutOpen(&wo, WAVE_MAPPER, &wf, DWORD_PTR(m_event), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        CloseHandle(m_event);
        m_event = nullptr;
        return false;
    }
    m_wave = wo;
    m_running = true;
    m_thread = std::thread([this] { loop(); });
    return true;
}

void AudioOutput::stop() {
    if (!m_running && !m_thread.joinable()) { m_fill = {}; return; }
    m_running = false;
    if (m_event) SetEvent(HANDLE(m_event));
    if (m_thread.joinable()) m_thread.join();
    m_fill = {};
    if (m_event) CloseHandle(HANDLE(m_event));
    m_event = nullptr;
}

void AudioOutput::loop() {
    HWAVEOUT wo = HWAVEOUT(m_wave);
    std::vector<std::vector<int16_t>> data(kBuffers, std::vector<int16_t>(kFrames * 2));
    std::vector<WAVEHDR> hdr(kBuffers);
    std::vector<float> mixbuf(kFrames * 2);
    for (int i = 0; i < kBuffers; ++i) {
        hdr[i] = {};
        hdr[i].lpData = reinterpret_cast<LPSTR>(data[i].data());
        hdr[i].dwBufferLength = kFrames * 4;
        waveOutPrepareHeader(wo, &hdr[i], sizeof(WAVEHDR));
        hdr[i].dwFlags |= WHDR_DONE;  // mark as free
    }
    while (m_running) {
        bool wrote = false;
        for (int i = 0; i < kBuffers && m_running; ++i) {
            if (!(hdr[i].dwFlags & WHDR_DONE)) continue;
            m_fill(mixbuf.data(), kFrames);
            for (int s = 0; s < kFrames * 2; ++s)
                data[i][s] = int16_t(std::clamp(mixbuf[s], -1.0f, 1.0f) * 32767.0f);
            hdr[i].dwFlags &= ~WHDR_DONE;
            waveOutWrite(wo, &hdr[i], sizeof(WAVEHDR));
            wrote = true;
        }
        if (!wrote) WaitForSingleObject(HANDLE(m_event), 50);
    }
    waveOutReset(wo);
    for (int i = 0; i < kBuffers; ++i) waveOutUnprepareHeader(wo, &hdr[i], sizeof(WAVEHDR));
    waveOutClose(wo);
    m_wave = nullptr;
}
