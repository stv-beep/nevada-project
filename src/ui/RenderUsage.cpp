#include "RenderUsage.h"
#include "ui/Language.h"

#include <pdhmsg.h>
#include <QThread>
#include <algorithm>
#include <vector>

namespace {
quint64 ticks(FILETIME t) {
    return (quint64(t.dwHighDateTime) << 32) | t.dwLowDateTime;
}

bool processCpuTicks(quint64& total) {
    FILETIME creation, exit, kernel, user;
    if (!GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user)) return false;
    total = ticks(kernel) + ticks(user);
    return true;
}

QString percent(double usage) {
    return QString("%1 %").arg(std::clamp(usage, 0., 100.), 0, 'f', 1);
}
}

RenderUsage::RenderUsage() {
    if (PdhOpenQueryW(nullptr, 0, &query) == ERROR_SUCCESS &&
        PdhAddEnglishCounterW(query, LR"(\GPU Engine(*)\Utilization Percentage)", 0, &gpu) == ERROR_SUCCESS)
        PdhCollectQueryData(query);
    processCpuTicks(lastCpuTicks);
    clock.start();
}

RenderUsage::~RenderUsage() {
    if (query) PdhCloseQuery(query);
}

QString RenderUsage::sampleGpu() const {
    if (!gpu || PdhCollectQueryData(query) != ERROR_SUCCESS) return Ui::text("no disponible");
    DWORD bytes = 0;
    DWORD count = 0;
    if (PdhGetFormattedCounterArrayW(gpu, PDH_FMT_DOUBLE, &bytes, &count, nullptr) != PDH_STATUS(PDH_MORE_DATA))
        return Ui::text("no disponible");
    // Keep the storage aligned for the structures returned by PDH.
    std::vector<PDH_FMT_COUNTERVALUE_ITEM_W> storage(
        (bytes + sizeof(PDH_FMT_COUNTERVALUE_ITEM_W) - 1) / sizeof(PDH_FMT_COUNTERVALUE_ITEM_W));
    if (PdhGetFormattedCounterArrayW(gpu, PDH_FMT_DOUBLE, &bytes, &count, storage.data()) != ERROR_SUCCESS)
        return Ui::text("no disponible");
    QString prefix = QString("pid_%1_").arg(GetCurrentProcessId());
    double busiest = 0, encode = 0, decode = 0;
    bool found = false, hasEncode = false, hasDecode = false;
    for (DWORD i = 0; i < count; ++i) {
        const auto& item = storage[i];
        if (item.FmtValue.CStatus != PDH_CSTATUS_VALID_DATA && item.FmtValue.CStatus != PDH_CSTATUS_NEW_DATA)
            continue;
        const auto name = QString::fromWCharArray(item.szName);
        if (!name.startsWith(prefix)) continue;
        found = true;
        const double usage = item.FmtValue.doubleValue;
        busiest = std::max(busiest, usage);
        if (name.contains("engtype_VideoEncode", Qt::CaseInsensitive)) {
            hasEncode = true;
            encode = std::max(encode, usage);
        } else if (name.contains("engtype_VideoDecode", Qt::CaseInsensitive)) {
            hasDecode = true;
            decode = std::max(decode, usage);
        }
    }
    if (!found) return Ui::text("sin datos del proceso");
    QString result = percent(busiest) + Ui::text(" (motor más activo)");
    if (hasEncode) result += Ui::text(" · Codificación ") + percent(encode);
    if (hasDecode) result += Ui::text(" · Decodificación ") + percent(decode);
    return result;
}

QString RenderUsage::sample() {
    QString cpu = Ui::text("no disponible");
    quint64 nowCpu = 0;
    const qint64 nowWall = clock.nsecsElapsed();
    if (processCpuTicks(nowCpu) && nowWall > lastWallNs) {
        const auto processors = std::max(1, QThread::idealThreadCount());
        cpu = percent((nowCpu - lastCpuTicks) * 10000. / ((nowWall - lastWallNs) * double(processors)));
        lastCpuTicks = nowCpu;
        lastWallNs = nowWall;
    }
    return QString("Nevada   ·   CPU %1\nGPU %2").arg(cpu, sampleGpu());
}
