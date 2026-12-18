#pragma once

#include <QElapsedTimer>
#include <QString>
#include <windows.h>
#include <pdh.h>

class RenderUsage {
public:
    RenderUsage();
    ~RenderUsage();
    RenderUsage(const RenderUsage&) = delete;
    RenderUsage& operator=(const RenderUsage&) = delete;
    QString sample();

private:
    QString sampleGpu() const;
    QElapsedTimer clock;
    quint64 lastCpuTicks = 0;
    qint64 lastWallNs = 0;
    PDH_HQUERY query = nullptr;
    PDH_HCOUNTER gpu = nullptr;
};
