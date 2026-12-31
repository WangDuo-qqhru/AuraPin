// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ocrtypes.h"

#include <QImage>
#include <QObject>
#include <QProcess>
#include <QQueue>
#include <QTimer>
#include <QVector>

class RapidOcrEngine : public QObject
{
    Q_OBJECT
public:
    explicit RapidOcrEngine(QObject* parent = nullptr);
    ~RapidOcrEngine() override;

    QString engineExecutablePath() const;
    QString engineDirectory() const;
    bool isEngineAvailable() const;

    QVector<OcrLanguageProfile> availableProfiles() const;

    // Async recognition; emits finished(requestId, result)
    quint64 recognize(const QImage& image, const QString& profileName);

    void setIdleTimeoutMs(int ms);
    int idleTimeoutMs() const;
    bool isProcessRunning() const;
    void releaseIdleProcessNow();

signals:
    void finished(quint64 requestId, const OcrResult& result);
    void idleStopped();

private slots:
    void onReadyReadStdout();
    void onProcessError(QProcess::ProcessError error);
    void onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void onTimeout();
    void onIdleTimeout();

private:
    struct PendingRequest
    {
        quint64 id{ 0 };
        QString profileName;
        QByteArray jsonLine;
        bool started{ false };
        bool written{ false };
    };

    void ensureProcessStarted(const QString& profileName);
    void stopProcess(bool synchronous = false);
    void startHeadRequest();
    void flushPendingRequest();
    void scheduleIdleShutdownIfNeeded();
    OcrLanguageProfile findProfile(const QString& profileName) const;

    QProcess* m_proc{ nullptr };
    QTimer* m_timeoutTimer{ nullptr };
    QTimer* m_idleShutdownTimer{ nullptr };
    int m_idleTimeoutMs{ 60000 };
    QByteArray m_stdoutBuffer;
    bool m_procReady{ false };
    QString m_activeProfileName;

    quint64 m_nextRequestId{ 1 };
    QQueue<PendingRequest> m_queue;
};
