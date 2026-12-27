// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QRect>
#include <QSize>
#include <QString>
#include <atomic>
#include <thread>

enum class RecordingFormat
{
    Mp4 = 0,
    Gif = 1
};

struct RecordingOptions
{
    QRect physicalRect;
    RecordingFormat format{ RecordingFormat::Mp4 };
    int fps{ 30 };
    bool drawMouse{ true };
    QString outputPath;
};

class ScreenRecorder : public QObject
{
    Q_OBJECT
public:
    enum class State
    {
        Idle,
        Recording,
        ConvertingGif
    };
    Q_ENUM(State)

    explicit ScreenRecorder(QObject* parent = nullptr);
    ~ScreenRecorder() override;

    State state() const { return m_state; }
    QString outputPath() const { return m_options.outputPath; }

    bool start(const RecordingOptions& opt, QString* errorOut = nullptr);
    void stop();
    void cancel();

    static bool isNativeRecordingSupported();
    static QString engineDisplayName();
    static QRect clampEvenRect(const QRect& physRect);
    static QString generateDefaultOutputPath(RecordingFormat fmt,
                                             const QString& baseDir);

    // 供单元测试在无界面环境下验证 Media Foundation MP4 与 GIF89a 真实编码链路
    static bool encodeSyntheticFramesToMp4(const QString& outputPath,
                                           const QSize& size,
                                           int fps,
                                           int frameCount,
                                           QString* errorOut = nullptr);
    static bool encodeSyntheticFramesToGif(const QString& outputPath,
                                           const QSize& size,
                                           int fps,
                                           int frameCount,
                                           QString* errorOut = nullptr);

signals:
    void stateChanged(ScreenRecorder::State state);
    void finished(const QString& outputPath);
    void failed(const QString& errorMessage);

private:
    void setState(State s);
    void joinWorker();
    void workerLoop(RecordingOptions opt);

    State m_state{ State::Idle };
    RecordingOptions m_options;
    std::thread m_worker;
    std::atomic<bool> m_stopRequested{ false };
    std::atomic<bool> m_cancelRequested{ false };
};
