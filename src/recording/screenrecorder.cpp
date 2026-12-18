// SPDX-License-Identifier: GPL-3.0-or-later

#include "screenrecorder.h"
#include "utils/liquidglasstheme.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <algorithm>

namespace {

QString uiRecordingConfigPath()
{
    return LiquidGlass::uiConfigFilePath();
}

} // namespace

ScreenRecorder::ScreenRecorder(QObject* parent)
  : QObject(parent)
  , m_process(new QProcess(this))
{
    connect(m_process,
            qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this,
            &ScreenRecorder::onProcessFinished);
    connect(m_process,
            &QProcess::errorOccurred,
            this,
            &ScreenRecorder::onProcessError);
    connect(m_process, &QProcess::readyReadStandardError, this, [this]() {
        const QString chunk = QString::fromUtf8(m_process->readAllStandardError());
        m_stderrTail += chunk;
        if (m_stderrTail.size() > 2000) {
            m_stderrTail = m_stderrTail.right(2000);
        }
    });

    m_stopTimer.setSingleShot(true);
    m_stopTimer.setInterval(6000);
    connect(&m_stopTimer, &QTimer::timeout, this, &ScreenRecorder::onStopTimeout);
}

ScreenRecorder::~ScreenRecorder()
{
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_canceling = true;
        m_process->kill();
        m_process->waitForFinished(1000);
        cleanupTempFiles();
    }
}

QRect ScreenRecorder::clampEvenRect(const QRect& physRect)
{
    int w = physRect.width();
    int h = physRect.height();
    w = std::max(2, w - (w & 1));
    h = std::max(2, h - (h & 1));
    return QRect(physRect.x(), physRect.y(), w, h);
}

QStringList ScreenRecorder::buildCaptureArgs(const RecordingOptions& opt,
                                             const QString& capturePath)
{
    const QRect r = clampEvenRect(opt.physicalRect);
    const int fps = std::clamp(opt.fps, 1, 120);
    return {
        QStringLiteral("-y"),
        QStringLiteral("-hide_banner"),
        QStringLiteral("-loglevel"),
        QStringLiteral("warning"),
        QStringLiteral("-f"),
        QStringLiteral("gdigrab"),
        QStringLiteral("-framerate"),
        QString::number(fps),
        QStringLiteral("-draw_mouse"),
        opt.drawMouse ? QStringLiteral("1") : QStringLiteral("0"),
        QStringLiteral("-offset_x"),
        QString::number(r.x()),
        QStringLiteral("-offset_y"),
        QString::number(r.y()),
        QStringLiteral("-video_size"),
        QStringLiteral("%1x%2").arg(r.width()).arg(r.height()),
        QStringLiteral("-i"),
        QStringLiteral("desktop"),
        QStringLiteral("-c:v"),
        QStringLiteral("libx264"),
        QStringLiteral("-preset"),
        QStringLiteral("ultrafast"),
        QStringLiteral("-crf"),
        QStringLiteral("22"),
        QStringLiteral("-pix_fmt"),
        QStringLiteral("yuv420p"),
        QStringLiteral("-movflags"),
        QStringLiteral("+faststart"),
        capturePath,
    };
}

QStringList ScreenRecorder::buildGifConvertArgs(const QString& inputMp4,
                                                const QString& outputGif,
                                                int gifFps)
{
    const int fps = std::clamp(gifFps, 1, 60);
    const QString vf =
      QStringLiteral(
        "fps=%1,split[s0][s1];[s0]palettegen=stats_mode=diff[p];"
        "[s1][p]paletteuse=dither=bayer:bayer_scale=5:diff_mode=rectangle")
        .arg(fps);
    return {
        QStringLiteral("-y"),
        QStringLiteral("-hide_banner"),
        QStringLiteral("-loglevel"),
        QStringLiteral("warning"),
        QStringLiteral("-i"),
        inputMp4,
        QStringLiteral("-vf"),
        vf,
        QStringLiteral("-loop"),
        QStringLiteral("0"),
        outputGif,
    };
}

QString ScreenRecorder::resolveFfmpegPath()
{
    const QString cfgPath = uiRecordingConfigPath();
    if (!cfgPath.isEmpty()) {
        QSettings s(cfgPath, QSettings::IniFormat);
        s.beginGroup(QStringLiteral("Recording"));
        const QString custom = s.value(QStringLiteral("ffmpegPath")).toString().trimmed();
        s.endGroup();
        if (!custom.isEmpty() && QFileInfo::exists(custom)) {
            return custom;
        }
    }

    const QString appDir = QCoreApplication::applicationDirPath();
    if (!appDir.isEmpty()) {
        const QString bundled =
          QDir(appDir).filePath(QStringLiteral("ffmpeg/ffmpeg.exe"));
        if (QFileInfo::exists(bundled)) {
            return bundled;
        }
        const QString sibling = QDir(appDir).filePath(QStringLiteral("ffmpeg.exe"));
        if (QFileInfo::exists(sibling)) {
            return sibling;
        }
    }

    const QString envExe = qEnvironmentVariable("AURAPIN_FFMPEG_EXE").trimmed();
    if (!envExe.isEmpty() && QFileInfo::exists(envExe)) {
        return envExe;
    }

    const QString envDir = qEnvironmentVariable("AURAPIN_FFMPEG_DIR").trimmed();
    if (!envDir.isEmpty()) {
        const QString inBin = QDir(envDir).filePath(QStringLiteral("bin/ffmpeg.exe"));
        if (QFileInfo::exists(inBin)) {
            return inBin;
        }
        const QString inRoot = QDir(envDir).filePath(QStringLiteral("ffmpeg.exe"));
        if (QFileInfo::exists(inRoot)) {
            return inRoot;
        }
    }

    const QString inPath =
      QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (!inPath.isEmpty() && QFileInfo::exists(inPath)) {
        return inPath;
    }
    return {};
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
    if (m_state != State::Idle) {
        if (errorOut) {
            *errorOut = QStringLiteral("录屏引擎正在运行中");
        }
        return false;
    }

    QString ffmpeg = opt.ffmpegPath.trimmed();
    if (ffmpeg.isEmpty()) {
        ffmpeg = resolveFfmpegPath();
    }
    if (ffmpeg.isEmpty() || !QFileInfo::exists(ffmpeg)) {
        if (errorOut) {
            *errorOut = QStringLiteral("未找到 ffmpeg.exe 录屏引擎");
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
    m_options.ffmpegPath = ffmpeg;
    m_canceling = false;
    m_stderrTail.clear();

    QFileInfo outInfo(m_options.outputPath);
    QDir().mkpath(outInfo.absolutePath());

    if (m_options.format == RecordingFormat::Gif) {
        m_captureTempPath = m_options.outputPath + QStringLiteral(".tmp.mp4");
    } else {
        m_captureTempPath.clear();
    }

    const QString targetCapture =
      (m_options.format == RecordingFormat::Gif) ? m_captureTempPath
                                                 : m_options.outputPath;
    const QStringList args = buildCaptureArgs(m_options, targetCapture);

    setState(State::Recording);
    m_process->start(m_options.ffmpegPath, args);
    if (!m_process->waitForStarted(3000)) {
        setState(State::Idle);
        if (errorOut) {
            *errorOut = QStringLiteral("启动 ffmpeg 失败: %1")
                          .arg(m_process->errorString());
        }
        return false;
    }
    return true;
}

void ScreenRecorder::stop()
{
    if (m_state != State::Recording || !m_process ||
        m_process->state() == QProcess::NotRunning) {
        return;
    }
    m_canceling = false;
    // 向 ffmpeg stdin 发送 'q' 让 MP4 正常写入 moov atom
    m_process->write("q\n");
    m_process->closeWriteChannel();
    m_stopTimer.start();
}

void ScreenRecorder::cancel()
{
    m_canceling = true;
    if (m_state == State::Idle) {
        return;
    }
    if (m_process && m_process->state() != QProcess::NotRunning) {
        if (m_state == State::Recording) {
            m_process->write("q\n");
            m_process->closeWriteChannel();
        }
        m_stopTimer.start();
    } else {
        cleanupTempFiles();
        setState(State::Idle);
    }
}

void ScreenRecorder::onStopTimeout()
{
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_process->kill();
    }
}

void ScreenRecorder::onProcessError(QProcess::ProcessError)
{
    if (m_canceling) {
        return;
    }
    m_stopTimer.stop();
    const QString err = m_stderrTail.trimmed().isEmpty()
                          ? m_process->errorString()
                          : m_stderrTail.trimmed();
    cleanupTempFiles();
    setState(State::Idle);
    emit failed(QStringLiteral("录制进程异常: %1").arg(err));
}

void ScreenRecorder::onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    m_stopTimer.stop();
    if (m_canceling) {
        cleanupTempFiles();
        QFile::remove(m_options.outputPath);
        setState(State::Idle);
        return;
    }

    if (m_state == State::Recording) {
        const QString recordedFile =
          (m_options.format == RecordingFormat::Gif) ? m_captureTempPath
                                                     : m_options.outputPath;
        const bool okFile = QFileInfo::exists(recordedFile) &&
                            QFileInfo(recordedFile).size() > 0;
        if (!okFile || exitStatus == QProcess::CrashExit) {
            const QString msg = m_stderrTail.trimmed().isEmpty()
                                  ? QStringLiteral("录制退出码 %1").arg(exitCode)
                                  : m_stderrTail.trimmed();
            cleanupTempFiles();
            setState(State::Idle);
            emit failed(msg);
            return;
        }

        if (m_options.format == RecordingFormat::Mp4) {
            setState(State::Idle);
            emit finished(m_options.outputPath);
            return;
        }

        // 进入 GIF 2-pass 高画质调色板转换
        setState(State::ConvertingGif);
        m_stderrTail.clear();
        const QStringList gifArgs = buildGifConvertArgs(
          m_captureTempPath, m_options.outputPath, m_options.fps);
        m_process->start(m_options.ffmpegPath, gifArgs);
        if (!m_process->waitForStarted(3000)) {
            cleanupTempFiles();
            setState(State::Idle);
            emit failed(QStringLiteral("启动 GIF 转码失败"));
        }
        return;
    }

    if (m_state == State::ConvertingGif) {
        cleanupTempFiles();
        const bool okGif = QFileInfo::exists(m_options.outputPath) &&
                           QFileInfo(m_options.outputPath).size() > 0;
        setState(State::Idle);
        if (okGif && exitCode == 0 && exitStatus == QProcess::NormalExit) {
            emit finished(m_options.outputPath);
        } else {
            const QString msg = m_stderrTail.trimmed().isEmpty()
                                  ? QStringLiteral("GIF 转码失败 (%1)").arg(exitCode)
                                  : m_stderrTail.trimmed();
            emit failed(msg);
        }
    }
}

void ScreenRecorder::cleanupTempFiles()
{
    if (!m_captureTempPath.isEmpty()) {
        QFile::remove(m_captureTempPath);
        m_captureTempPath.clear();
    }
}

void ScreenRecorder::setState(State s)
{
    if (m_state != s) {
        m_state = s;
        emit stateChanged(s);
    }
}
