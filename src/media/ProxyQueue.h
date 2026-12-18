#pragma once
#include "core/Project.h"
#include <QProcess>
#include <QHash>
#include <QSet>
#include <functional>

class ProxyQueue : public QObject {
    QProcess worker;
    QString folder, source, partial, destination;
    QHash<QString,QString> wanted, ready;
    QHash<QString,Time> durations;
    QSet<QString> failed;
    Time duration=0;
    int percent=0;
    void finish(bool success);
    void startNext();
public:
    explicit ProxyQueue(QString folder);
    ~ProxyQueue() override;
    void sync(const ProjectData& project, bool enabled);
    void apply(ProjectData& snapshot) const;
    QString status() const;
    QString lookup(const QString& path) const {return ready.value(path);}
    std::function<void()> changed;
    std::function<void()> progress;
};
