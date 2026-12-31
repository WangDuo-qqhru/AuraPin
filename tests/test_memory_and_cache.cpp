// SPDX-License-Identifier: GPL-3.0-or-later

#include "ocr/rapidocrengine.h"
#include "utils/memorytrimmer.h"
#include "utils/smartregiondetector.h"

#include <QColor>
#include <QCoreApplication>
#include <QFileInfo>
#include <QImage>
#include <QPixmapCache>
#include <QSignalSpy>
#include <QtTest>

class TestMemoryAndCache : public QObject
{
    Q_OBJECT

private slots:
    void testStartupLimitAndTrimCooldown()
    {
        MemoryTrimmer::configureStartupLimits();
        QCOMPARE(QPixmapCache::cacheLimit(), 4096);

#ifdef Q_OS_WIN
        const double wsBefore = MemoryTrimmer::currentWorkingSetMB();
        QVERIFY(wsBefore > 0.5);
#endif
        QVERIFY(MemoryTrimmer::trimProcessMemory(true));
        // 15 秒冷却内非强制裁剪应被节流跳过
        QVERIFY(!MemoryTrimmer::trimProcessMemory(false));
        // force=true 始终可立即执行
        QVERIFY(MemoryTrimmer::trimProcessMemory(true));

#ifdef Q_OS_WIN
        const double wsAfter = MemoryTrimmer::currentWorkingSetMB();
        const double privAfter = MemoryTrimmer::currentPrivateBytesMB();
        qInfo() << "WorkingSet before/after trim (MB):" << wsBefore << "->"
                << wsAfter << "| Private (MB):" << privAfter;
        QVERIFY(wsAfter > 0.0);
        QVERIFY(wsAfter <= wsBefore);
        QVERIFY(privAfter > 0.1);
#endif
    }

    void testSmartDetectorSharedRgb32ZeroDetach()
    {
        QImage canvas(160, 120, QImage::Format_RGB32);
        canvas.fill(QColor(245, 245, 245));
        for (int y = 20; y < 80; ++y) {
            for (int x = 30; x < 110; ++x) {
                canvas.setPixelColor(x, y, QColor(32, 96, 200));
            }
        }
        const uchar* rawPtrBefore = canvas.constBits();

        SmartRegionDetector detector;
        detector.setScreenshotImage(canvas, 1.0, QPoint(0, 0));

        // 隐式共享未发生拷贝 detach
        QCOMPARE(canvas.constBits(), rawPtrBefore);

        const QVector<QRect> regions =
          detector.detectRegionsAt(QPoint(60, 50), true);
        QVERIFY(!regions.isEmpty());
        bool containsTarget = false;
        for (const QRect& r : regions) {
            if (r.contains(QPoint(60, 50)) && r.width() >= 60 &&
                r.height() >= 40) {
                containsTarget = true;
                break;
            }
        }
        QVERIFY(containsTarget);
    }

    void testOcrEngineIdleShutdown()
    {
        RapidOcrEngine engine;
        QCOMPARE(engine.idleTimeoutMs(), 60000);
        QVERIFY(!engine.isProcessRunning());

        engine.setIdleTimeoutMs(450);
        QCOMPARE(engine.idleTimeoutMs(), 450);

        if (!engine.isEngineAvailable()) {
            QSKIP("RapidOCR-json.exe not available in current test environment");
        }

        QImage testImg(240, 80, QImage::Format_RGB32);
        testImg.fill(Qt::white);

        QSignalSpy finishedSpy(&engine, &RapidOcrEngine::finished);
        QSignalSpy idleSpy(&engine, &RapidOcrEngine::idleStopped);
        const quint64 id =
          engine.recognize(testImg, QStringLiteral("简体中文(V4)"));
        QVERIFY(id > 0);
        QVERIFY(finishedSpy.wait(15000));
        QVERIFY(idleSpy.wait(3000));
        QVERIFY(!engine.isProcessRunning());

        // 验证主动释放空闲进程在主线程完全非阻塞（< 50ms）
        QElapsedTimer releaseTimer;
        releaseTimer.start();
        engine.releaseIdleProcessNow();
        QVERIFY(releaseTimer.elapsed() < 50);
        QVERIFY(!engine.isProcessRunning());
    }
};

QTEST_MAIN(TestMemoryAndCache)
#include "test_memory_and_cache.moc"
