// SPDX-License-Identifier: GPL-3.0-or-later

#include "memorytrimmer.h"

#include <QElapsedTimer>
#include <QMutex>
#include <QMutexLocker>
#include <QPixmapCache>

#ifdef Q_OS_WIN
#include <malloc.h>
#include <windows.h>
#include <psapi.h>
#endif

namespace {
constexpr qint64 kTrimCooldownMs = 15000;

QMutex& trimMutex()
{
    static QMutex m;
    return m;
}
} // namespace

void MemoryTrimmer::configureStartupLimits()
{
    // 默认 10 MB 下调至 4 MB，兼顾 UI 图元复用与后台常驻占用
    QPixmapCache::setCacheLimit(4096);
}

bool MemoryTrimmer::trimProcessMemory(bool force)
{
    QMutexLocker locker(&trimMutex());
    static QElapsedTimer cooldownTimer;
    if (!force && cooldownTimer.isValid() &&
        cooldownTimer.elapsed() < kTrimCooldownMs) {
        return false;
    }

    QPixmapCache::clear();

#ifdef Q_OS_WIN
    // 先把 CRT 已释放的空闲堆页归还系统，不触发磁盘换出
    _heapmin();
    // 仅在用户显式点击或强制清理时整理工作集，避免后台挂机期间将代码页踢出内存造成唤醒卡顿
    if (force) {
        SetProcessWorkingSetSizeEx(GetCurrentProcess(),
                                   static_cast<SIZE_T>(-1),
                                   static_cast<SIZE_T>(-1),
                                   0);
    }
#endif

    cooldownTimer.restart();
    return true;
}

double MemoryTrimmer::currentWorkingSetMB()
{
#ifdef Q_OS_WIN
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(
          GetCurrentProcess(),
          reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc),
          sizeof(pmc))) {
        return static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
    }
#endif
    return 0.0;
}

double MemoryTrimmer::currentPrivateBytesMB()
{
#ifdef Q_OS_WIN
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(
          GetCurrentProcess(),
          reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc),
          sizeof(pmc))) {
        return static_cast<double>(pmc.PrivateUsage) / (1024.0 * 1024.0);
    }
#endif
    return 0.0;
}
