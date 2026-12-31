// SPDX-License-Identifier: GPL-3.0-or-later

#include "recording/screenrecorder.h"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QTemporaryDir>
#include <QtTest>

class TestScreenRecorder : public QObject
{
    Q_OBJECT
private slots:
    void testClampEvenRect()
    {
        const QRect r1 = ScreenRecorder::clampEvenRect(QRect(-311, 25, 417, 299));
        QCOMPARE(r1, QRect(-311, 25, 416, 298));

        const QRect r2 = ScreenRecorder::clampEvenRect(QRect(10, 20, 1, 0));
        QCOMPARE(r2, QRect(10, 20, 2, 2));
    }

    void testNativeMp4Encoding()
    {
        QVERIFY(ScreenRecorder::isNativeRecordingSupported());

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString mp4Path = dir.filePath(QStringLiteral("native_test.mp4"));

        QString err;
        const bool ok = ScreenRecorder::encodeSyntheticFramesToMp4(
          mp4Path, QSize(160, 120), 15, 6, &err);
        if (!ok && qEnvironmentVariableIsSet("CI") &&
            (err.contains(QStringLiteral("AddStream")) ||
             err.contains(QStringLiteral("SetInputMediaType")) ||
             err.contains(QStringLiteral("BeginWriting")) ||
             err.contains(QStringLiteral("MFStartup")) ||
             err.contains(QStringLiteral("0xc00d"), Qt::CaseInsensitive) ||
             err.contains(QStringLiteral("0x8007"), Qt::CaseInsensitive))) {
            QSKIP(qPrintable(
              QStringLiteral("CI runner lacks Media Foundation H.264 encoder: ") +
              err));
        }
        QVERIFY2(ok, qPrintable(err));

        QFile f(mp4Path);
        QVERIFY(f.exists());
        QVERIFY(f.size() > 1024);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray head = f.read(32);
        QVERIFY(head.contains("ftyp"));
    }

    void testNativeGifEncoding()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString gifPath = dir.filePath(QStringLiteral("native_test.gif"));

        QString err;
        const bool ok = ScreenRecorder::encodeSyntheticFramesToGif(
          gifPath, QSize(96, 64), 10, 4, &err);
        QVERIFY2(ok, qPrintable(err));

        QFile f(gifPath);
        QVERIFY(f.exists());
        QVERIFY(f.size() > 200);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray raw = f.readAll();
        QVERIFY(raw.startsWith("GIF89a"));
        QCOMPARE(static_cast<unsigned char>(raw.at(raw.size() - 1)),
                 static_cast<unsigned char>(0x3B));
        f.close();

        QImageReader reader(gifPath, "gif");
        QVERIFY(reader.canRead());
        QCOMPARE(reader.imageCount(), 4);
        const QImage first = reader.read();
        QVERIFY(!first.isNull());
        QCOMPARE(first.size(), QSize(96, 64));
    }
};

QTEST_MAIN(TestScreenRecorder)
#include "test_screen_recorder.moc"
