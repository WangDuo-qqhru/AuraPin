// SPDX-License-Identifier: GPL-3.0-or-later

#include "rapidocrengine.h"
#include "ocrformatter.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QTextStream>

RapidOcrEngine::RapidOcrEngine(QObject* parent)
  : QObject(parent)
  , m_timeoutTimer(new QTimer(this))
  , m_idleShutdownTimer(new QTimer(this))
{
    m_timeoutTimer->setSingleShot(true);
    m_timeoutTimer->setInterval(20000);
    connect(m_timeoutTimer, &QTimer::timeout, this, &RapidOcrEngine::onTimeout);

    m_idleShutdownTimer->setSingleShot(true);
    m_idleShutdownTimer->setInterval(m_idleTimeoutMs);
    connect(m_idleShutdownTimer,
            &QTimer::timeout,
            this,
            &RapidOcrEngine::onIdleTimeout);
}

RapidOcrEngine::~RapidOcrEngine()
{
    m_queue.clear();
    stopProcess(true);
}

QString RapidOcrEngine::engineDirectory() const
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString bundledDir = appDir + QStringLiteral("/ocr");
    if (QFileInfo::exists(bundledDir + QStringLiteral("/RapidOCR-json.exe"))) {
        return bundledDir;
    }
    const QString envDir = qEnvironmentVariable("AURAPIN_OCR_DIR").trimmed();
    if (!envDir.isEmpty() &&
        QFileInfo::exists(QDir(envDir).filePath(
          QStringLiteral("RapidOCR-json.exe")))) {
        return envDir;
    }
    return bundledDir;
}

QString RapidOcrEngine::engineExecutablePath() const
{
    return engineDirectory() + QStringLiteral("/RapidOCR-json.exe");
}

bool RapidOcrEngine::isEngineAvailable() const
{
    return QFileInfo::exists(engineExecutablePath());
}

QVector<OcrLanguageProfile> RapidOcrEngine::availableProfiles() const
{
    QVector<OcrLanguageProfile> profiles;
    const QString modelsDir = engineDirectory() + QStringLiteral("/models");
    const QString cfgPath = modelsDir + QStringLiteral("/configs.txt");
    QFile f(cfgPath);
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream in(&f);
        QStringList lines;
        while (!in.atEnd()) {
            const QString line = in.readLine().trimmed();
            if (!line.isEmpty()) {
                lines.append(line);
            }
        }
        const QDir dir(modelsDir);
        for (int i = 0; i + 4 < lines.size(); i += 5) {
            OcrLanguageProfile p;
            p.name = lines.at(i);
            p.det = lines.at(i + 1);
            p.cls = lines.at(i + 2);
            p.rec = lines.at(i + 3);
            p.keys = lines.at(i + 4);
            if (QFileInfo::exists(dir.filePath(p.det)) &&
                QFileInfo::exists(dir.filePath(p.cls)) &&
                QFileInfo::exists(dir.filePath(p.rec)) &&
                QFileInfo::exists(dir.filePath(p.keys))) {
                profiles.append(p);
            }
        }
    }

    if (profiles.isEmpty()) {
        profiles.append({ QStringLiteral("简体中文(V4)"),
                          QStringLiteral("ch_PP-OCRv4_det_infer.onnx"),
                          QStringLiteral("ch_ppocr_mobile_v2.0_cls_infer.onnx"),
                          QStringLiteral("rec_ch_PP-OCRv4_infer.onnx"),
                          QStringLiteral("dict_chinese.txt") });
    }
    return profiles;
}

OcrLanguageProfile RapidOcrEngine::findProfile(const QString& profileName) const
{
    const auto list = availableProfiles();
    for (const auto& p : list) {
        if (p.name == profileName) {
            return p;
        }
    }
    return list.first();
}

void RapidOcrEngine::setIdleTimeoutMs(int ms)
{
    m_idleTimeoutMs = ms;
    if (m_idleTimeoutMs <= 0) {
        m_idleShutdownTimer->stop();
        return;
    }
    if (m_queue.isEmpty() && isProcessRunning()) {
        m_idleShutdownTimer->start(m_idleTimeoutMs);
    }
}

int RapidOcrEngine::idleTimeoutMs() const
{
    return m_idleTimeoutMs;
}

bool RapidOcrEngine::isProcessRunning() const
{
    return m_proc && m_proc->state() != QProcess::NotRunning;
}

void RapidOcrEngine::releaseIdleProcessNow()
{
    if (!m_queue.isEmpty()) {
        return;
    }
    m_idleShutdownTimer->stop();
    if (isProcessRunning() || m_proc) {
        stopProcess();
        emit idleStopped();
    }
}

void RapidOcrEngine::scheduleIdleShutdownIfNeeded()
{
    if (m_idleTimeoutMs > 0 && m_queue.isEmpty() && isProcessRunning()) {
        m_idleShutdownTimer->start(m_idleTimeoutMs);
    }
}

void RapidOcrEngine::stopProcess(bool synchronous)
{
    m_timeoutTimer->stop();
    m_idleShutdownTimer->stop();
    m_procReady = false;
    m_stdoutBuffer.clear();
    m_stdoutBuffer.squeeze();
    if (m_proc) {
        QProcess* oldProc = m_proc;
        m_proc = nullptr;
        oldProc->disconnect(this);

        if (oldProc->state() == QProcess::NotRunning) {
            oldProc->deleteLater();
            return;
        }

        oldProc->closeWriteChannel();
        if (synchronous) {
            if (!oldProc->waitForFinished(250)) {
                oldProc->kill();
                oldProc->waitForFinished(300);
            }
            oldProc->deleteLater();
            return;
        }

        // 异步释放空闲子进程，避免在 UI 主线程阻塞 up to 1.6s
        QPointer<QProcess> procGuard(oldProc);
        QObject::connect(oldProc,
                         qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
                         oldProc,
                         &QObject::deleteLater);
        QTimer::singleShot(500, [procGuard]() {
            if (!procGuard) {
                return;
            }
            if (procGuard->state() != QProcess::NotRunning) {
                procGuard->kill();
            }
            procGuard->deleteLater();
        });
    }
}

void RapidOcrEngine::ensureProcessStarted(const QString& profileName)
{
    const OcrLanguageProfile profile = findProfile(profileName);
    if (m_proc && m_proc->state() != QProcess::NotRunning &&
        m_activeProfileName == profile.name) {
        return;
    }

    stopProcess();
    m_activeProfileName = profile.name;

    m_proc = new QProcess(this);
    m_proc->setWorkingDirectory(engineDirectory());
    m_proc->setProcessChannelMode(QProcess::MergedChannels);

    connect(m_proc,
            &QProcess::readyReadStandardOutput,
            this,
            &RapidOcrEngine::onReadyReadStdout);
    connect(m_proc,
            &QProcess::errorOccurred,
            this,
            &RapidOcrEngine::onProcessError);
    connect(
      m_proc,
      qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
      this,
      &RapidOcrEngine::onProcessFinished);

    const QStringList args = {
        QStringLiteral("--models=models"),
        QStringLiteral("--det=%1").arg(profile.det),
        QStringLiteral("--cls=%1").arg(profile.cls),
        QStringLiteral("--rec=%1").arg(profile.rec),
        QStringLiteral("--keys=%1").arg(profile.keys),
    };
    m_proc->start(engineExecutablePath(), args);
}

quint64 RapidOcrEngine::recognize(const QImage& image,
                                  const QString& profileName)
{
    m_idleShutdownTimer->stop();
    const quint64 reqId = m_nextRequestId++;
    if (image.isNull()) {
        OcrResult err;
        err.ok = false;
        err.errorMessage = QStringLiteral("待识别图像为空");
        QMetaObject::invokeMethod(
          this,
          [this, reqId, err]() { emit finished(reqId, err); },
          Qt::QueuedConnection);
        return reqId;
    }

    if (!isEngineAvailable()) {
        OcrResult err;
        err.ok = false;
        err.errorMessage = QStringLiteral("未找到 RapidOCR-json.exe (%1)")
                             .arg(engineExecutablePath());
        QMetaObject::invokeMethod(
          this,
          [this, reqId, err]() { emit finished(reqId, err); },
          Qt::QueuedConnection);
        return reqId;
    }

    QByteArray pngBytes;
    QBuffer buf(&pngBytes);
    buf.open(QIODevice::WriteOnly);
    image.save(&buf, "PNG");
    buf.close();

    QJsonObject reqObj;
    reqObj.insert(QStringLiteral("image_base64"),
                  QString::fromLatin1(pngBytes.toBase64()));
    PendingRequest req;
    req.id = reqId;
    req.profileName = profileName;
    req.jsonLine = QJsonDocument(reqObj).toJson(QJsonDocument::Compact) + '\n';
    req.written = false;
    m_queue.enqueue(req);

    if (m_queue.size() == 1) {
        startHeadRequest();
    }
    return reqId;
}

void RapidOcrEngine::startHeadRequest()
{
    if (m_queue.isEmpty() || m_queue.head().started) {
        if (m_queue.isEmpty()) {
            m_timeoutTimer->stop();
        }
        return;
    }
    m_idleShutdownTimer->stop();
    PendingRequest& head = m_queue.head();
    head.started = true;
    ensureProcessStarted(head.profileName);
    m_timeoutTimer->start();
    if (m_procReady) {
        flushPendingRequest();
    }
}

void RapidOcrEngine::flushPendingRequest()
{
    if (m_queue.isEmpty() || m_queue.head().written || !m_proc || !m_procReady ||
        m_proc->state() != QProcess::Running) {
        return;
    }
    m_proc->write(m_queue.head().jsonLine);
    m_queue.head().written = true;
}

void RapidOcrEngine::onReadyReadStdout()
{
    if (!m_proc) {
        return;
    }
    m_stdoutBuffer.append(m_proc->readAllStandardOutput());

    QPointer<RapidOcrEngine> self(this);
    while (self && !m_stdoutBuffer.isEmpty()) {
        const int nl = m_stdoutBuffer.indexOf('\n');
        if (nl < 0) {
            break;
        }
        const QByteArray line = m_stdoutBuffer.left(nl).trimmed();
        m_stdoutBuffer.remove(0, nl + 1);
        if (line.isEmpty()) {
            continue;
        }
        if (line.contains("OCR init completed")) {
            m_procReady = true;
            flushPendingRequest();
            continue;
        }
        if (line.startsWith('{') && !m_queue.isEmpty()) {
            m_timeoutTimer->stop();
            const PendingRequest doneReq = m_queue.dequeue();
            const OcrResult res = OcrFormatter::parseRapidOcrJson(line);
            emit finished(doneReq.id, res);
            if (!self) {
                return;
            }
            if (!m_queue.isEmpty()) {
                startHeadRequest();
            } else {
                scheduleIdleShutdownIfNeeded();
            }
        }
    }
}

void RapidOcrEngine::onProcessError(QProcess::ProcessError)
{
    if (m_queue.isEmpty()) {
        return;
    }
    m_timeoutTimer->stop();
    const PendingRequest failedReq = m_queue.dequeue();
    OcrResult res;
    res.ok = false;
    res.errorMessage = QStringLiteral("RapidOCR 引擎进程启动失败: %1")
                         .arg(m_proc ? m_proc->errorString() : QString());
    stopProcess();
    QPointer<RapidOcrEngine> self(this);
    emit finished(failedReq.id, res);
    if (self && !m_queue.isEmpty()) {
        startHeadRequest();
    }
}

void RapidOcrEngine::onProcessFinished(int exitCode, QProcess::ExitStatus)
{
    m_procReady = false;
    m_idleShutdownTimer->stop();
    if (m_queue.isEmpty()) {
        if (m_proc) {
            m_proc->deleteLater();
            m_proc = nullptr;
        }
        m_stdoutBuffer.clear();
        m_stdoutBuffer.squeeze();
        return;
    }
    m_timeoutTimer->stop();
    const PendingRequest failedReq = m_queue.dequeue();
    OcrResult res;
    res.ok = false;
    res.errorMessage =
      QStringLiteral("RapidOCR 引擎意外退出 (退出码 %1)").arg(exitCode);
    stopProcess();
    QPointer<RapidOcrEngine> self(this);
    emit finished(failedReq.id, res);
    if (self && !m_queue.isEmpty()) {
        startHeadRequest();
    }
}

void RapidOcrEngine::onTimeout()
{
    if (m_queue.isEmpty()) {
        return;
    }
    const PendingRequest failedReq = m_queue.dequeue();
    stopProcess();
    OcrResult res;
    res.ok = false;
    res.errorMessage = QStringLiteral("OCR 识别超时（超过 20 秒）");
    QPointer<RapidOcrEngine> self(this);
    emit finished(failedReq.id, res);
    if (self && !m_queue.isEmpty()) {
        startHeadRequest();
    }
}

void RapidOcrEngine::onIdleTimeout()
{
    if (!m_queue.isEmpty()) {
        return;
    }
    if (isProcessRunning() || m_proc) {
        stopProcess();
        emit idleStopped();
    }
}
