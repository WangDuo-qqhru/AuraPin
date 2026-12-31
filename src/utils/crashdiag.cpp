// SPDX-License-Identifier: GPL-3.0-or-later

#include "crashdiag.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QStandardPaths>
#include <QTextStream>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#ifndef APP_VERSION
#define APP_VERSION "dev"
#endif

namespace {

constexpr qint64 kMaxLogSizeBytes = 256 * 1024;

QMutex& diagMutex()
{
    static QMutex m;
    return m;
}

QString& cachedLogPath()
{
    static QString s_path;
    return s_path;
}

void writeRawLineLocked(const QString& line)
{
    const QString path = CrashDiag::logFilePath();
    if (path.isEmpty()) {
        return;
    }

    QFileInfo fi(path);
    if (fi.exists() && fi.size() >= kMaxLogSizeBytes) {
        const QString prevPath =
          fi.dir().filePath(QStringLiteral("aurapin-diag.prev.log"));
        QFile::remove(prevPath);
        QFile::rename(path, prevPath);
    }

    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        QTextStream ts(&f);
        ts << line << '\n';
        f.flush();
    }
}

#ifdef Q_OS_WIN
wchar_t g_crashLogPathW[MAX_PATH] = { 0 };

LONG WINAPI auraPinUnhandledExceptionFilter(EXCEPTION_POINTERS* ep)
{
    if (g_crashLogPathW[0] != L'\0') {
        const HANDLE hFile = CreateFileW(g_crashLogPathW,
                                         FILE_APPEND_DATA,
                                         FILE_SHARE_READ | FILE_SHARE_WRITE,
                                         nullptr,
                                         OPEN_ALWAYS,
                                         FILE_ATTRIBUTE_NORMAL,
                                         nullptr);
        if (hFile != INVALID_HANDLE_VALUE) {
            const DWORD code =
              (ep && ep->ExceptionRecord) ? ep->ExceptionRecord->ExceptionCode : 0;
            const void* addr =
              (ep && ep->ExceptionRecord) ? ep->ExceptionRecord->ExceptionAddress
                                          : nullptr;

            HMODULE hMod = nullptr;
            DWORD_PTR offset = 0;
            wchar_t modPath[MAX_PATH] = { 0 };
            if (addr &&
                GetModuleHandleExW(
                  GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                  reinterpret_cast<LPCWSTR>(addr),
                  &hMod) &&
                hMod) {
                offset = reinterpret_cast<DWORD_PTR>(addr) -
                         reinterpret_cast<DWORD_PTR>(hMod);
                GetModuleFileNameW(hMod, modPath, MAX_PATH);
            }

            SYSTEMTIME st{};
            GetLocalTime(&st);
            char buf[768];
            const int len = wsprintfA(
              buf,
              "[%04u-%02u-%02u %02u:%02u:%02u] [CRASH] version=%s code=0x%08lX addr=%p offset=0x%llX\r\n",
              st.wYear,
              st.wMonth,
              st.wDay,
              st.wHour,
              st.wMinute,
              st.wSecond,
              APP_VERSION,
              static_cast<unsigned long>(code),
              addr,
              static_cast<unsigned long long>(offset));
            if (len > 0) {
                DWORD written = 0;
                WriteFile(hFile, buf, static_cast<DWORD>(len), &written, nullptr);
            }
            CloseHandle(hFile);
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

} // namespace

QString CrashDiag::logFilePath()
{
    QString& cached = cachedLogPath();
    if (!cached.isEmpty()) {
        return cached;
    }
    QString dir =
      QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (dir.isEmpty()) {
        return {};
    }
    const QString logDir = dir + QStringLiteral("/logs");
    QDir().mkpath(logDir);
    cached = logDir + QStringLiteral("/aurapin-diag.log");
    return cached;
}

void CrashDiag::install()
{
    const QString path = logFilePath();
#ifdef Q_OS_WIN
    if (!path.isEmpty()) {
        const std::wstring w = QDir::toNativeSeparators(path).toStdWString();
        wcsncpy_s(g_crashLogPathW, w.c_str(), MAX_PATH - 1);
    }
    SetUnhandledExceptionFilter(auraPinUnhandledExceptionFilter);
#endif
    logEvent(QStringLiteral("APP"),
             QStringLiteral("daemon started (%1)").arg(QStringLiteral(APP_VERSION)));
}

void CrashDiag::logEvent(const QString& tag, const QString& detail)
{
    QMutexLocker locker(&diagMutex());
    const QString ts =
      QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    const QString line =
      detail.isEmpty()
        ? QStringLiteral("[%1] [%2]").arg(ts, tag)
        : QStringLiteral("[%1] [%2] %3").arg(ts, tag, detail);
    writeRawLineLocked(line);
}
