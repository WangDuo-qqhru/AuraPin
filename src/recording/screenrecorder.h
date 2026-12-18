// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QProcess>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QTimer>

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
    QString ffmpegPath;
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

    static QRect clampEvenRect(const QRect& physRect);
    static QStringList buildCaptureArgs(const RecordingOptions& opt,
                                        const QString& capturePath);
    static QStringList buildGifConvertArgs(const QString& inputMp4,
                                           const QString& outputGif,
                                           int gifFps);
    static QString resolveFfmpegPath();
    static QString generateDefaultOutputPath(RecordingFormat fmt,
                                             const QString& baseDir);

signals:
    void stateChanged(ScreenRecorder::State state);
    void finished(const QString& outputPath);
    void failed(const QString& errorMessage);

private slots:
    void onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void onProcessError(QProcess::ProcessError err);
    void onStopTimeout();

private:
    void cleanupTempFiles();
    void setState(State s);

    State m_state{ State::Idle };
    RecordingOptions m_options;
    QString m_captureTempPath;
    QString m_stderrTail;
    QProcess* m_process{ nullptr };
    QTimer m_stopTimer;
    bool m_canceling{ false };
};
