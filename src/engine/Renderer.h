#pragma once
#include "core/Project.h"
#include <QThread>
#include <QStringList>
#include <atomic>

struct RenderSettings {
    QString path;
    int width = 3840;
    int height = 2160;
    Rational fps{60, 1};
    QString encoder = "h264_nvenc";  // FFmpeg encoder name
    int bitrateMbps = 80;
    Time start = 0;
    Time end = 0;
    bool audio = true;
    int audioKbps = 320;
    bool hwDecode = true;
};

struct EncoderOption {
    QString name;   // ffmpeg encoder name
    QString label;  // user facing
    QString codec;  // H.264 / HEVC / AV1
    bool hardware;
};

class Renderer : public QThread {
    Q_OBJECT
public:
    Renderer(ProjectSnapshot project, RenderSettings s, QObject* parent = nullptr);
    void cancel() { m_cancel = true; }

    static const QList<EncoderOption>& allEncoders();
    // Probes which encoders can actually be opened on this machine (GPU/driver).
    static QList<EncoderOption> availableEncoders();

signals:
    void progress(int frame, int total, double fps);
    void done(bool ok, const QString& message);

protected:
    void run() override;

private:
    bool render(QString& err);
    ProjectSnapshot m_project;
    RenderSettings m_s;
    std::atomic<bool> m_cancel{false};
};
