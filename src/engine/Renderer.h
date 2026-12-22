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
    bool fastEncode = false;
    bool fastStart = true;
    bool profileStages = false;
    bool stillImage = false;
};

struct OutputPreset {
    QString name;
    int width, height, fps, bitrate;
    bool still() const { return fps==0; }
    void apply(RenderSettings& settings) const {
        settings.width=width;
        settings.height=height;
        if(!still()) settings.fps={fps,1};
        settings.bitrateMbps=bitrate;
    }
};

inline const std::vector<OutputPreset>& outputPresets(){
    static const std::vector<OutputPreset> presets={
        {"Horizontal · 16:9",3840,2160,60,80},
        {"Horizontal · 16:9",1920,1080,60,20},
        {"Horizontal · 16:9",1920,1080,30,12},
        {"Shorts · 9:16",1080,1920,60,20},
        {"Shorts · 9:16",1080,1920,30,12},
        {"Shorts · 9:16",2160,3840,60,80},
        {"Cuadrado · 1:1",1080,1080,60,16},
        {"Cuadrado · 1:1",1080,1080,30,10},
        {"Cuadrado · 1:1",2160,2160,60,48},
        {"Portada · 1:1",3000,3000,0,0}
    };
    return presets;
}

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
    void progress(int frame, int total, double fps, qint64 timelineTime, int videoLayers, bool cpuComposition);
    void finalizing();
    void done(bool ok, const QString& message);

protected:
    void run() override;

private:
    bool render(QString& err);
    bool renderStill(QString& err);
    ProjectSnapshot m_project;
    RenderSettings m_s;
    std::atomic<bool> m_cancel{false};
};
