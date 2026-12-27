// SPDX-License-Identifier: GPL-3.0-or-later

#include "screenrecorder.h"
#include "nativegifencoder.h"

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QStandardPaths>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <vector>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <codecapi.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <windows.h>

namespace {

template<typename T>
void safeRelease(T*& ptr)
{
    if (ptr) {
        ptr->Release();
        ptr = nullptr;
    }
}

QString formatHrError(const char* stage, HRESULT hr)
{
    return QStringLiteral("%1 (0x%2)")
      .arg(QLatin1String(stage))
      .arg(static_cast<unsigned long>(hr), 8, 16, QLatin1Char('0'));
}

struct MfMp4Writer
{
    IMFSinkWriter* writer{ nullptr };
    DWORD streamIndex{ 0 };
    int width{ 0 };
    int height{ 0 };
    int fps{ 30 };
    LONGLONG frameDuration100ns{ 333333 };
    bool mfStarted{ false };
    bool comInitialized{ false };

    ~MfMp4Writer() { cleanup(); }

    bool open(const QString& outputPath, int w, int h, int targetFps, QString* err)
    {
        width = w;
        height = h;
        fps = std::clamp(targetFps, 1, 120);
        frameDuration100ns = 10000000LL / fps;

        HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (SUCCEEDED(hr)) {
            comInitialized = true;
        } else if (hr != RPC_E_CHANGED_MODE) {
            if (err) {
                *err = formatHrError("CoInitializeEx failed", hr);
            }
            return false;
        }

        hr = MFStartup(MF_VERSION, MFSTARTUP_NOSOCKET);
        if (FAILED(hr)) {
            if (err) {
                *err = formatHrError("MFStartup failed", hr);
            }
            return false;
        }
        mfStarted = true;

        QFileInfo outInfo(outputPath);
        QDir().mkpath(outInfo.absolutePath());
        const std::wstring wPath = QDir::toNativeSeparators(outputPath).toStdWString();

        // 优先尝试硬件加速编码器，失败时回退到纯软件 SinkWriter
        if (!initSinkWriter(wPath, true, err)) {
            cleanupWriterOnly();
            if (!initSinkWriter(wPath, false, err)) {
                return false;
            }
        }
        return true;
    }

    bool writeFrame(const uint8_t* bgraTopDown,
                    int strideBytes,
                    LONGLONG sampleTime100ns,
                    QString* err)
    {
        if (!writer || !bgraTopDown) {
            return false;
        }
        const DWORD frameBytes = static_cast<DWORD>(width * height * 4);
        IMFMediaBuffer* buffer = nullptr;
        HRESULT hr = MFCreateMemoryBuffer(frameBytes, &buffer);
        if (FAILED(hr)) {
            if (err) {
                *err = formatHrError("MFCreateMemoryBuffer failed", hr);
            }
            return false;
        }

        BYTE* dst = nullptr;
        hr = buffer->Lock(&dst, nullptr, nullptr);
        if (SUCCEEDED(hr)) {
            const int rowBytes = width * 4;
            for (int y = 0; y < height; ++y) {
                std::memcpy(dst + static_cast<size_t>(y) * rowBytes,
                            bgraTopDown + static_cast<size_t>(y) * strideBytes,
                            static_cast<size_t>(rowBytes));
            }
            buffer->Unlock();
            buffer->SetCurrentLength(frameBytes);
        } else {
            safeRelease(buffer);
            if (err) {
                *err = formatHrError("IMFMediaBuffer::Lock failed", hr);
            }
            return false;
        }

        IMFSample* sample = nullptr;
        hr = MFCreateSample(&sample);
        if (SUCCEEDED(hr)) {
            sample->AddBuffer(buffer);
            sample->SetSampleTime(sampleTime100ns);
            sample->SetSampleDuration(frameDuration100ns);
            hr = writer->WriteSample(streamIndex, sample);
        }
        safeRelease(sample);
        safeRelease(buffer);

        if (FAILED(hr)) {
            if (err) {
                *err = formatHrError("IMFSinkWriter::WriteSample failed", hr);
            }
            return false;
        }
        return true;
    }

    bool finalize(QString* err)
    {
        if (!writer) {
            return false;
        }
        const HRESULT hr = writer->Finalize();
        cleanup();
        if (FAILED(hr)) {
            if (err) {
                *err = formatHrError("IMFSinkWriter::Finalize failed", hr);
            }
            return false;
        }
        return true;
    }

    void cleanupWriterOnly() { safeRelease(writer); }

    void cleanup()
    {
        cleanupWriterOnly();
        if (mfStarted) {
            MFShutdown();
            mfStarted = false;
        }
        if (comInitialized) {
            CoUninitialize();
            comInitialized = false;
        }
    }

private:
    bool initSinkWriter(const std::wstring& wPath, bool tryHardware, QString* err)
    {
        IMFAttributes* attrs = nullptr;
        HRESULT hr = MFCreateAttributes(&attrs, 2);
        if (SUCCEEDED(hr)) {
            attrs->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING, TRUE);
            if (tryHardware) {
                attrs->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
            }
        }

        hr = MFCreateSinkWriterFromURL(wPath.c_str(), nullptr, attrs, &writer);
        safeRelease(attrs);
        if (FAILED(hr)) {
            if (err) {
                *err = formatHrError("MFCreateSinkWriterFromURL failed", hr);
            }
            return false;
        }

        IMFMediaType* outType = nullptr;
        hr = MFCreateMediaType(&outType);
        if (FAILED(hr)) {
            safeRelease(outType);
            return false;
        }

        const UINT64 pixels = static_cast<UINT64>(width) * height;
        const UINT32 bitrate = static_cast<UINT32>(
          std::clamp<UINT64>(pixels * fps / 4, 800000ULL, 12000000ULL));

        outType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        outType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
        outType->SetUINT32(MF_MT_AVG_BITRATE, bitrate);
        outType->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        outType->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_Main);
        MFSetAttributeSize(outType, MF_MT_FRAME_SIZE, width, height);
        MFSetAttributeRatio(outType, MF_MT_FRAME_RATE, fps, 1);
        MFSetAttributeRatio(outType, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);

        hr = writer->AddStream(outType, &streamIndex);
        safeRelease(outType);
        if (FAILED(hr)) {
            if (err) {
                *err = formatHrError("AddStream(H264) failed", hr);
            }
            return false;
        }

        IMFMediaType* inType = nullptr;
        hr = MFCreateMediaType(&inType);
        if (FAILED(hr)) {
            safeRelease(inType);
            return false;
        }
        inType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        inType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
        inType->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        // 正数 stride 显式声明 top-down 帧序，防止编码画面上下颠倒
        inType->SetUINT32(MF_MT_DEFAULT_STRIDE, static_cast<UINT32>(width * 4));
        MFSetAttributeSize(inType, MF_MT_FRAME_SIZE, width, height);
        MFSetAttributeRatio(inType, MF_MT_FRAME_RATE, fps, 1);
        MFSetAttributeRatio(inType, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);

        hr = writer->SetInputMediaType(streamIndex, inType, nullptr);
        safeRelease(inType);
        if (FAILED(hr)) {
            if (err) {
                *err = formatHrError("SetInputMediaType(RGB32) failed", hr);
            }
            return false;
        }

        hr = writer->BeginWriting();
        if (FAILED(hr)) {
            if (err) {
                *err = formatHrError("BeginWriting failed", hr);
            }
            return false;
        }
        return true;
    }
};

void drawSystemCursorOnMemDc(HDC memDc, int originX, int originY)
{
    CURSORINFO ci{};
    ci.cbSize = sizeof(ci);
    if (!GetCursorInfo(&ci) || (ci.flags & CURSOR_SHOWING) == 0 || !ci.hCursor) {
        return;
    }
    ICONINFO ii{};
    if (GetIconInfo(ci.hCursor, &ii)) {
        const int drawX = ci.ptScreenPos.x - originX - static_cast<int>(ii.xHotspot);
        const int drawY = ci.ptScreenPos.y - originY - static_cast<int>(ii.yHotspot);
        DrawIconEx(memDc, drawX, drawY, ci.hCursor, 0, 0, 0, nullptr, DI_NORMAL);
        if (ii.hbmMask) {
            DeleteObject(ii.hbmMask);
        }
        if (ii.hbmColor) {
            DeleteObject(ii.hbmColor);
        }
    }
}

} // namespace
#endif

ScreenRecorder::ScreenRecorder(QObject* parent)
  : QObject(parent)
{}

ScreenRecorder::~ScreenRecorder()
{
    if (m_worker.joinable()) {
        m_cancelRequested.store(true);
        m_stopRequested.store(true);
        joinWorker();
    }
}

bool ScreenRecorder::isNativeRecordingSupported()
{
#ifdef Q_OS_WIN
    return true;
#else
    return false;
#endif
}

QString ScreenRecorder::engineDisplayName()
{
#ifdef Q_OS_WIN
    return QStringLiteral("Windows 原生 Media Foundation (H.264) / 内置 GIF");
#else
    return QStringLiteral("当前平台暂未适配原生录屏引擎");
#endif
}

QRect ScreenRecorder::clampEvenRect(const QRect& physRect)
{
    int w = physRect.width();
    int h = physRect.height();
    w = std::max(2, w - (w & 1));
    h = std::max(2, h - (h & 1));
    return QRect(physRect.x(), physRect.y(), w, h);
}

QString ScreenRecorder::generateDefaultOutputPath(RecordingFormat fmt,
                                                  const QString& baseDir)
{
    QString dir = baseDir.trimmed();
    if (dir.isEmpty() || !QDir(dir).exists()) {
        dir = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    }
    if (dir.isEmpty()) {
        dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    }
    const QString stamp =
      QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
    const QString ext =
      (fmt == RecordingFormat::Gif) ? QStringLiteral("gif") : QStringLiteral("mp4");
    return QDir(dir).filePath(QStringLiteral("录屏_%1.%2").arg(stamp, ext));
}

bool ScreenRecorder::start(const RecordingOptions& opt, QString* errorOut)
{
    if (!isNativeRecordingSupported()) {
        if (errorOut) {
            *errorOut = QStringLiteral("当前平台暂不支持原生录屏");
        }
        return false;
    }
    if (m_state != State::Idle || m_worker.joinable()) {
        if (errorOut) {
            *errorOut = QStringLiteral("录屏引擎正在运行中");
        }
        return false;
    }
    if (opt.outputPath.trimmed().isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("输出路径无效");
        }
        return false;
    }

    m_options = opt;
    m_options.physicalRect = clampEvenRect(opt.physicalRect);
    m_options.fps = std::clamp(opt.fps, 1, 120);

    m_stopRequested.store(false);
    m_cancelRequested.store(false);
    setState(State::Recording);

    const RecordingOptions workerOpt = m_options;
    m_worker = std::thread([this, workerOpt]() { workerLoop(workerOpt); });
    return true;
}

void ScreenRecorder::stop()
{
    if (m_state != State::Recording) {
        return;
    }
    m_cancelRequested.store(false);
    m_stopRequested.store(true);
}

void ScreenRecorder::cancel()
{
    if (m_state == State::Idle && !m_worker.joinable()) {
        return;
    }
    m_cancelRequested.store(true);
    m_stopRequested.store(true);
    joinWorker();
    if (!m_options.outputPath.isEmpty()) {
        QFile::remove(m_options.outputPath);
    }
    setState(State::Idle);
}

void ScreenRecorder::joinWorker()
{
    if (m_worker.joinable()) {
        m_worker.join();
    }
}

void ScreenRecorder::setState(State s)
{
    if (m_state != s) {
        m_state = s;
        emit stateChanged(s);
    }
}

void ScreenRecorder::workerLoop(RecordingOptions opt)
{
#ifdef Q_OS_WIN
    const QRect r = opt.physicalRect;
    const int w = r.width();
    const int h = r.height();
    const int fps = opt.fps;
    const qint64 frameIntervalUs = 1000000LL / fps;

    // 分配单个 top-down 32-bit BGRA DIBSection 复用整个录屏周期
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    HDC screenDc = GetDC(nullptr);
    HDC memDc = CreateCompatibleDC(screenDc);
    void* dibBits = nullptr;
    HBITMAP dibBmp =
      CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS, &dibBits, nullptr, 0);
    ReleaseDC(nullptr, screenDc);

    if (!memDc || !dibBmp || !dibBits) {
        if (dibBmp) {
            DeleteObject(dibBmp);
        }
        if (memDc) {
            DeleteDC(memDc);
        }
        QMetaObject::invokeMethod(
          this,
          [this]() {
              joinWorker();
              setState(State::Idle);
              emit failed(QStringLiteral("初始化 GDI 屏幕捕获缓冲区失败"));
          },
          Qt::QueuedConnection);
        return;
    }

    HGDIOBJ oldObj = SelectObject(memDc, dibBmp);
    const int strideBytes = w * 4;
    QString errMsg;
    bool ok = true;

    if (opt.format == RecordingFormat::Gif) {
        NativeGifEncoder gif;
        ok = gif.begin(opt.outputPath, w, h, fps, &errMsg);
        if (ok) {
            QElapsedTimer clock;
            clock.start();
            qint64 nextCaptureUs = 0;

            while (!m_stopRequested.load()) {
                HDC curScreenDc = GetDC(nullptr);
                if (curScreenDc) {
                    BitBlt(memDc,
                           0,
                           0,
                           w,
                           h,
                           curScreenDc,
                           r.x(),
                           r.y(),
                           SRCCOPY | CAPTUREBLT);
                    ReleaseDC(nullptr, curScreenDc);
                }
                if (opt.drawMouse) {
                    drawSystemCursorOnMemDc(memDc, r.x(), r.y());
                }

                if (!gif.addFrame(static_cast<const uint8_t*>(dibBits),
                                  strideBytes,
                                  &errMsg)) {
                    ok = false;
                    break;
                }

                nextCaptureUs += frameIntervalUs;
                const qint64 nowUs = clock.nsecsElapsed() / 1000;
                const qint64 waitUs = nextCaptureUs - nowUs;
                if (waitUs > 1000) {
                    std::this_thread::sleep_for(
                      std::chrono::microseconds(std::min<qint64>(waitUs, 100000)));
                }
            }

            if (m_cancelRequested.load()) {
                gif.abort();
            } else if (ok) {
                ok = gif.finish(&errMsg);
            } else {
                gif.abort();
            }
        }
    } else {
        MfMp4Writer mp4;
        ok = mp4.open(opt.outputPath, w, h, fps, &errMsg);
        if (ok) {
            QElapsedTimer clock;
            clock.start();
            qint64 nextCaptureUs = 0;
            LONGLONG lastPts = -1;

            while (!m_stopRequested.load()) {
                HDC curScreenDc = GetDC(nullptr);
                if (curScreenDc) {
                    BitBlt(memDc,
                           0,
                           0,
                           w,
                           h,
                           curScreenDc,
                           r.x(),
                           r.y(),
                           SRCCOPY | CAPTUREBLT);
                    ReleaseDC(nullptr, curScreenDc);
                }
                if (opt.drawMouse) {
                    drawSystemCursorOnMemDc(memDc, r.x(), r.y());
                }

                LONGLONG pts100ns = clock.nsecsElapsed() / 100;
                if (pts100ns <= lastPts) {
                    pts100ns = lastPts + 1;
                }
                lastPts = pts100ns;

                if (!mp4.writeFrame(static_cast<const uint8_t*>(dibBits),
                                    strideBytes,
                                    pts100ns,
                                    &errMsg)) {
                    ok = false;
                    break;
                }

                nextCaptureUs += frameIntervalUs;
                const qint64 nowUs = clock.nsecsElapsed() / 1000;
                const qint64 waitUs = nextCaptureUs - nowUs;
                if (waitUs > 1000) {
                    std::this_thread::sleep_for(
                      std::chrono::microseconds(std::min<qint64>(waitUs, 100000)));
                }
            }

            if (m_cancelRequested.load()) {
                mp4.cleanup();
                QFile::remove(opt.outputPath);
            } else if (ok) {
                ok = mp4.finalize(&errMsg);
            } else {
                mp4.cleanup();
                QFile::remove(opt.outputPath);
            }
        }
    }

    SelectObject(memDc, oldObj);
    DeleteObject(dibBmp);
    DeleteDC(memDc);

    const bool canceled = m_cancelRequested.load();
    const QString savedPath = opt.outputPath;

    QMetaObject::invokeMethod(
      this,
      [this, canceled, ok, savedPath, errMsg]() {
          joinWorker();
          setState(State::Idle);
          if (canceled) {
              return;
          }
          if (ok && QFileInfo::exists(savedPath) && QFileInfo(savedPath).size() > 0) {
              emit finished(savedPath);
          } else {
              emit failed(errMsg.isEmpty() ? QStringLiteral("录制输出文件为空")
                                           : errMsg);
          }
      },
      Qt::QueuedConnection);
#else
    Q_UNUSED(opt);
#endif
}

bool ScreenRecorder::encodeSyntheticFramesToMp4(const QString& outputPath,
                                                const QSize& size,
                                                int fps,
                                                int frameCount,
                                                QString* errorOut)
{
#ifdef Q_OS_WIN
    const QRect r = clampEvenRect(QRect(QPoint(0, 0), size));
    const int w = r.width();
    const int h = r.height();
    const int safeFps = std::clamp(fps, 1, 60);
    const int count = std::max(1, frameCount);

    MfMp4Writer mp4;
    if (!mp4.open(outputPath, w, h, safeFps, errorOut)) {
        return false;
    }

    std::vector<uint8_t> frame(static_cast<size_t>(w) * h * 4, 0);
    const int stride = w * 4;
    const LONGLONG dur = 10000000LL / safeFps;

    for (int f = 0; f < count; ++f) {
        const uint8_t b = static_cast<uint8_t>((f * 50) & 0xFF);
        const uint8_t g = static_cast<uint8_t>((100 + f * 30) & 0xFF);
        const uint8_t red = static_cast<uint8_t>((220 - f * 25) & 0xFF);
        for (int i = 0; i < w * h; ++i) {
            frame[i * 4 + 0] = b;
            frame[i * 4 + 1] = g;
            frame[i * 4 + 2] = red;
            frame[i * 4 + 3] = 255;
        }
        if (!mp4.writeFrame(frame.data(), stride, dur * f, errorOut)) {
            return false;
        }
    }
    return mp4.finalize(errorOut);
#else
    Q_UNUSED(outputPath);
    Q_UNUSED(size);
    Q_UNUSED(fps);
    Q_UNUSED(frameCount);
    if (errorOut) {
        *errorOut = QStringLiteral("Media Foundation 仅支持 Windows");
    }
    return false;
#endif
}

bool ScreenRecorder::encodeSyntheticFramesToGif(const QString& outputPath,
                                                const QSize& size,
                                                int fps,
                                                int frameCount,
                                                QString* errorOut)
{
    const QRect r = clampEvenRect(QRect(QPoint(0, 0), size));
    const int w = r.width();
    const int h = r.height();
    const int count = std::max(1, frameCount);

    NativeGifEncoder gif;
    if (!gif.begin(outputPath, w, h, fps, errorOut)) {
        return false;
    }

    std::vector<uint8_t> frame(static_cast<size_t>(w) * h * 4, 0);
    const int stride = w * 4;
    for (int f = 0; f < count; ++f) {
        const uint8_t b = static_cast<uint8_t>((f * 60) & 0xFF);
        const uint8_t g = static_cast<uint8_t>((80 + f * 40) & 0xFF);
        const uint8_t red = static_cast<uint8_t>((240 - f * 45) & 0xFF);
        for (int i = 0; i < w * h; ++i) {
            frame[i * 4 + 0] = b;
            frame[i * 4 + 1] = g;
            frame[i * 4 + 2] = red;
            frame[i * 4 + 3] = 255;
        }
        if (!gif.addFrame(frame.data(), stride, errorOut)) {
            gif.abort();
            return false;
        }
    }
    return gif.finish(errorOut);
}
