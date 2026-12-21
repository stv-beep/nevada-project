#pragma once
#include "core/Project.h"
#include <QThreadPool>
#include <QHash>
#include <QWidget>
#include <atomic>

// One byte per 10 ms, shared by every occurrence of the source.
class Waveforms : public QObject {
    struct Entry {
        QByteArray peaks;
        std::atomic<bool> cancelled{false};
        bool finished=false;
    };
    QWidget* view;
    QHash<QString,std::shared_ptr<Entry>> cache;
    QThreadPool pool;
public:
    explicit Waveforms(QWidget* widget);
    ~Waveforms() override;
    void sync(const ProjectData& project);
    void paint(QPainter& painter, const QString& path, const Event& event,
               QRect box, double pixelsPerSecond, const QColor& color);
};
