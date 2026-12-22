#include "engine/Playback.h"
#include "engine/Compositor.h"
#include "engine/AudioMixer.h"
#include <memory>
#include <QPainter>
#include <QTimer>
#include <QtConcurrentRun>

PlaybackEngine::PlaybackEngine(QObject* parent, std::vector<ProjectSnapshot> cameraViews)
    : QObject(parent), m_cameraViews(std::move(cameraViews)) {
    m_project = std::make_shared<ProjectData>();
    m_videoThread = std::thread([this] { videoLoop(); });
}

PlaybackEngine::~PlaybackEngine() {
    stop();
    { std::lock_guard<std::mutex> lk(m_mutex); m_quit = true; }
    m_cv.notify_all();
    if (m_videoThread.joinable()) m_videoThread.join();
}

void PlaybackEngine::setProject(ProjectSnapshot p) {
    std::lock_guard<std::mutex> lk(m_mutex);
    if (p->media.size() != m_project->media.size()) m_reset = true;
    else for (size_t i=0;i<p->media.size();++i)
        if (p->media[i].videoPath() != m_project->media[i].videoPath() || p->media[i].id != m_project->media[i].id) m_reset=true;
    ++m_generation;
    m_project = std::move(p);
    m_dirty = true;
    m_cv.notify_all();
}

void PlaybackEngine::setPreviewSize(int w, int h) {
    std::lock_guard<std::mutex> lk(m_mutex);
    m_pw = std::max(16, w & ~1);
    m_ph = std::max(16, h & ~1);
    m_dirty = true;
    m_cv.notify_all();
}

void PlaybackEngine::setHardwareDecode(bool hw) {
    std::lock_guard<std::mutex> lk(m_mutex);
    m_hw = hw;
    m_hwChanged = true;
    m_dirty = true;
    m_cv.notify_all();
}

void PlaybackEngine::requestFrame(Time t) {
    std::lock_guard<std::mutex> lk(m_mutex);
    ++m_generation;
    m_requested = t;
    m_dirty = true;
    m_cv.notify_all();
}

Time PlaybackEngine::clockPosition() const {
    Time el = Time(double(m_clock.nsecsElapsed()) / 1000.0 * m_speed);
    Time pos = m_startPos + el;
    if (m_loop && m_loopEnd > m_loopStart) {
        Time len = m_loopEnd - m_loopStart;
        if (pos >= m_loopEnd) pos = m_loopStart + (pos - m_loopStart) % len;
    }
    return std::max<Time>(0, pos);
}

Time PlaybackEngine::position() const {
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_playing ? clockPosition() : m_requested;
}

void PlaybackEngine::play(Time from, double speed, bool loop, Time loopStart, Time loopEnd) {
    stop();
    ProjectSnapshot proj;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        ++m_generation;
        m_startPos = from;
        m_speed = speed;
        m_loop = loop && loopEnd > loopStart && from < loopEnd;
        m_loopStart = loopStart;
        m_loopEnd = loopEnd;
        m_requested = from;
        proj = m_project;
        m_clock.start();
        m_playing = true;
    }
    m_cv.notify_all();

    if (speed == 1.0) {
        int rate = proj->sampleRate > 0 ? proj->sampleRate : 48000;
        auto mixer = std::make_shared<AudioMixer>(rate);
        m_audioPos = int64_t(double(from) * rate / kSecond);
        m_audio.start(rate, [this, mixer, rate](float* out, int frames) {
            StereoPeak peak;
            ProjectSnapshot p;
            bool loop;
            Time ls, le;
            {
                std::lock_guard<std::mutex> lk(m_mutex);
                p = m_project;
                loop = m_loop;
                ls = m_loopStart;
                le = m_loopEnd;
            }
            if (loop) {
                int64_t lsS = int64_t(double(ls) * rate / kSecond);
                int64_t leS = int64_t(double(le) * rate / kSecond);
                int done = 0;
                while (done < frames) {
                    if (m_audioPos >= leS) m_audioPos = lsS;
                    int n = int(std::min<int64_t>(frames - done, leS - m_audioPos));
                    if (n <= 0) break;
                    mixer->mix(*p, m_audioPos, n, out + done * 2, &peak);
                    m_audioPos += n;
                    done += n;
                }
            } else {
                mixer->mix(*p, m_audioPos, frames, out, &peak);
                m_audioPos += frames;
            }
            return peak;
        });
    }
}

void PlaybackEngine::stop() {
    m_audio.stop();
    std::lock_guard<std::mutex> lk(m_mutex);
    if (m_playing) {
        m_requested = clockPosition();
        ++m_generation;
        m_playing = false;
    }
    m_cv.notify_all();
}

void PlaybackEngine::videoLoop() {
    std::unique_ptr<Compositor> comp(new Compositor(true));
    QThreadPool layerWorkers;
    layerWorkers.setMaxThreadCount(2);
    std::vector<Compositor> cameras(m_cameraViews.size(), Compositor(true));
    int64_t lastFrame = -1;
    uint64_t previousGeneration = 0;
    Time previousPosition = -1;
    while (!m_quit) {
        ProjectSnapshot proj;
        Time t = 0;
        int w, h;
        bool playing;
        double speed;
        uint64_t generation;
        Time limit;
        bool looping;
        {
            std::unique_lock<std::mutex> lk(m_mutex);
            if (!m_playing) {
                m_cv.wait(lk, [this] { return m_quit || m_playing || m_dirty; });
                if (m_quit) break;
            }
            if (m_hwChanged) {
                comp->setHardwareDecode(m_hw);
                for (auto& camera : cameras) camera.setHardwareDecode(m_hw);
                m_hwChanged = false;
            }
            if (m_reset) { comp->clearCache(); m_reset=false; }
            generation=m_generation;
            looping=m_loop;
            limit=m_loopEnd;
            speed=m_speed;
            playing = m_playing;
            proj = m_project;
            w = m_pw;
            h = m_ph;
            t = playing ? clockPosition() : m_requested;
            if (!playing) m_dirty = false;
        }
        if (t < 0) continue;
        int64_t fr = timeToFrame(t, proj->fps);
        if (generation!=previousGeneration || (looping && t<previousPosition)) lastFrame=-1;
        previousPosition=t;
        previousGeneration=generation;
        // Prepare up to five frames ahead, stopping at the loop boundary.
        // Scheduling presentation on the GUI thread absorbs uneven decode cost.
        if (playing && speed==1.0 && lastFrame>=fr && lastFrame-fr<=6) {
            auto next=frameToTime(lastFrame+1,proj->fps);
            Time ahead=next-t-5*frameToTime(1,proj->fps);
            if ((looping && next>=limit) || ahead>0) {
                std::unique_lock<std::mutex> lk(m_mutex);
                m_cv.wait_for(lk,std::chrono::microseconds(looping && next>=limit?2000:ahead));
                continue;
            }
            fr=lastFrame+1;
        } else if (playing && fr == lastFrame) {
            // wait until next frame boundary
            Time frameDur = frameToTime(1, proj->fps);
            Time wait = Time(double(frameDur) / std::max(0.05, std::abs(speed)) / 4);
            std::unique_lock<std::mutex> lk(m_mutex);
            m_cv.wait_for(lk, std::chrono::microseconds(std::max<Time>(1000, std::min<Time>(wait, 20000))));
            continue;
        }
        lastFrame = playing ? fr : -1;
        Time ft = frameToTime(fr, proj->fps);
        QImage img;
        if (cameras.empty()) {
            if (playing && speed==1.0) comp->preload(*proj,ft);
            img = comp->compose(*proj, ft, w, h, playing ? &layerWorkers : nullptr);
        } else {
            std::vector<QFuture<QImage>> frames;
            for (size_t i = 1; i < cameras.size(); ++i)
                frames.push_back(QtConcurrent::run(&layerWorkers, [&, i, ft, w, h] {
                    return cameras[i].compose(*m_cameraViews[i], ft, w, h);
                }));
            img = QImage(w * int(cameras.size()), h, QImage::Format_RGB32);
            QPainter painter(&img);
            painter.drawImage(0, 0, cameras.front().compose(*m_cameraViews.front(), ft, w, h));
            for (size_t i = 0; i < frames.size(); ++i)
                painter.drawImage(w * int(i + 1), 0, frames[i].result());
        }
        if (playing && speed==1.0) {
            // Bound queued images if the window is busy (for example during import).
            if (m_pending.load()>=5) continue;
            ++m_pending;
            QMetaObject::invokeMethod(this,[this,generation,img,ft]{
                --m_pending;
                if (generation!=m_generation) return;
                Time ahead=ft-position();
                if (ahead>6*frameToTime(1,m_project->fps)) return;
                auto present=[this,generation,img,ft]{
                    if (generation==m_generation) emit frameReady(img,qint64(ft));
                };
                if (ahead<500) present();
                else QTimer::singleShot(int((ahead+500)/1000),Qt::PreciseTimer,this,present);
            },Qt::QueuedConnection);
            continue;
        }
        if (generation == m_generation) emit frameReady(img, qint64(ft));
    }
}
