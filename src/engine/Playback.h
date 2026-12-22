#pragma once
#include "core/Project.h"
#include "engine/AudioOutput.h"
#include <QObject>
#include <QImage>
#include <QElapsedTimer>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

// Real-time preview: a video worker thread composes frames at preview size
// and an audio thread mixes sound. Both follow the same wall clock.
class PlaybackEngine : public QObject {
    Q_OBJECT
public:
    explicit PlaybackEngine(QObject* parent = nullptr, std::vector<ProjectSnapshot> cameraViews = {});
    ~PlaybackEngine() override;

    void setProject(ProjectSnapshot p);
    void setPreviewSize(int w, int h);
    void setHardwareDecode(bool hw);

    void requestFrame(Time t);  // when stopped (scrub / seek)
    void play(Time from, double speed, bool loop, Time loopStart, Time loopEnd);
    void stop();
    bool isPlaying() const { return m_playing; }
    double speed() const { return m_speed; }
    Time position() const;  // current playback position
    StereoPeak takeAudioPeak() { return m_audio.takePeak(); }

signals:
    void frameReady(const QImage& img, qint64 time);

private:
    void videoLoop();
    Time clockPosition() const;

    std::thread m_videoThread;
    mutable std::mutex m_mutex;
    std::condition_variable m_cv;
    std::atomic<bool> m_quit{false};
    std::atomic<bool> m_playing{false};
    std::atomic<bool> m_hwChanged{false};
    std::atomic<uint64_t> m_generation{0};
    std::atomic<int> m_pending{0};
    bool m_hw = true;

    ProjectSnapshot m_project;
    const std::vector<ProjectSnapshot> m_cameraViews;
    int m_pw = 960, m_ph = 540;
    Time m_requested = -1;
    bool m_dirty = false, m_reset = false;

    // clock
    QElapsedTimer m_clock;
    Time m_startPos = 0;
    double m_speed = 1.0;
    bool m_loop = false;
    Time m_loopStart = 0, m_loopEnd = 0;

    AudioOutput m_audio;
    int64_t m_audioPos = 0;
};
