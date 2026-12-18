// SPDX-License-Identifier: GPL-3.0-or-later

#include "recording/screenrecorder.h"

#include <QDir>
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

    void testBuildMp4Args()
    {
        RecordingOptions opt;
        opt.physicalRect = QRect(100, 200, 641, 363);
        opt.format = RecordingFormat::Mp4;
        opt.fps = 30;
        opt.drawMouse = true;

        const QString out = QDir::tempPath() + QStringLiteral("/test_out.mp4");
        const QStringList args = ScreenRecorder::buildCaptureArgs(opt, out);

        QVERIFY(args.contains(QStringLiteral("gdigrab")));
        QVERIFY(args.contains(QStringLiteral("-offset_x")));
        QVERIFY(args.contains(QStringLiteral("100")));
        QVERIFY(args.contains(QStringLiteral("-offset_y")));
        QVERIFY(args.contains(QStringLiteral("200")));
        QVERIFY(args.contains(QStringLiteral("640x362")));
        QVERIFY(args.contains(QStringLiteral("libx264")));
        QVERIFY(args.contains(QStringLiteral("yuv420p")));
        QVERIFY(args.contains(QStringLiteral("+faststart")));
        QCOMPARE(args.last(), out);
    }

    void testBuildGifConvertArgs()
    {
        const QString inMp4 = QDir::tempPath() + QStringLiteral("/cap.gif.tmp.mp4");
        const QString outGif = QDir::tempPath() + QStringLiteral("/cap.gif");
        const QStringList args =
          ScreenRecorder::buildGifConvertArgs(inMp4, outGif, 15);

        QVERIFY(args.contains(inMp4));
        const QString vfArg = args.join(QLatin1Char(' '));
        QVERIFY(vfArg.contains(QStringLiteral("fps=15")));
        QVERIFY(vfArg.contains(QStringLiteral("palettegen")));
        QVERIFY(vfArg.contains(QStringLiteral("paletteuse")));
        QVERIFY(args.contains(QStringLiteral("-loop")));
        QCOMPARE(args.last(), outGif);
    }
};

QTEST_MAIN(TestScreenRecorder)
#include "test_screen_recorder.moc"
