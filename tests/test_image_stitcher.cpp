// SPDX-License-Identifier: GPL-3.0-or-later

#include "longcapture/imagestitcher.h"

#include <QColor>
#include <QImage>
#include <QPainter>
#include <QtTest>

namespace {

QImage makePatternCanvas(int width, int height)
{
    QImage canvas(width, height, QImage::Format_RGB32);
    canvas.fill(QColor(QStringLiteral("#F7F9FC")));
    QPainter p(&canvas);
    for (int y = 0; y < height; y += 24) {
        const QColor barColor =
          QColor::fromHsv((y * 37) % 360, 140 + (y % 70), 210);
        p.fillRect(18, y + 4, width - 64, 14, barColor);
        p.setPen(QColor(QStringLiteral("#182230")));
        p.drawText(24,
                   y + 15,
                   QStringLiteral("ROW-%1 :: TEXTURE-%2").arg(y).arg(y * 13));
    }
    return canvas;
}

} // namespace

class TestImageStitcher : public QObject
{
    Q_OBJECT
private slots:
    void testBasicVerticalScroll()
    {
        const int width = 360;
        const int viewportH = 300;
        const QImage full = makePatternCanvas(width, 900);

        ImageStitcher stitcher(5000);
        const int offsets[] = { 0, 120, 260, 410 };
        for (int i = 0; i < 4; ++i) {
            QImage frame = full.copy(0, offsets[i], width, viewportH);
            const StitchResult r = stitcher.appendFrame(frame);
            if (i == 0) {
                QCOMPARE(r.status, StitchResult::Status::Initialized);
            } else {
                QCOMPARE(r.status, StitchResult::Status::Appended);
                QCOMPARE(r.deltaY, offsets[i] - offsets[i - 1]);
            }
        }

        const QImage& out = stitcher.result();
        QCOMPARE(stitcher.frameCount(), 4);
        QCOMPARE(out.width(), width);
        QCOMPARE(out.height(), 410 + viewportH);

        // 与原画布切片进行逐像素对比
        QImage expected = full.copy(0, 0, width, out.height());
        QCOMPARE(out, expected);
    }

    void testStickyHeaderAndFooter()
    {
        const int width = 360;
        const int viewportH = 320;
        const int headerH = 40;
        const int footerH = 28;
        const QImage full = makePatternCanvas(width, 960);

        auto grabWithBars = [&](int scrollOffset) {
            QImage f = full.copy(0, scrollOffset, width, viewportH);
            QPainter p(&f);
            p.fillRect(0, 0, width, headerH, QColor(QStringLiteral("#121A2A")));
            p.setPen(Qt::white);
            p.drawText(16, 25, QStringLiteral("FIXED HEADER BAR"));
            p.fillRect(0,
                       viewportH - footerH,
                       width,
                       footerH,
                       QColor(QStringLiteral("#182235")));
            p.drawText(16, viewportH - 9, QStringLiteral("FIXED FOOTER BAR"));
            return f;
        };

        ImageStitcher stitcher(5000);
        const StitchResult r0 = stitcher.appendFrame(grabWithBars(0));
        QCOMPARE(r0.status, StitchResult::Status::Initialized);

        const StitchResult r1 = stitcher.appendFrame(grabWithBars(110));
        QCOMPARE(r1.status, StitchResult::Status::Appended);
        QCOMPARE(r1.deltaY, 110);

        const StitchResult r2 = stitcher.appendFrame(grabWithBars(235));
        QCOMPARE(r2.status, StitchResult::Status::Appended);
        QCOMPARE(r2.deltaY, 125);

        QCOMPARE(stitcher.result().height(), viewportH + 235);
    }

    void testNoChangeDuplicateFrame()
    {
        const QImage full = makePatternCanvas(320, 400);
        const QImage frame = full.copy(0, 0, 320, 260);
        ImageStitcher stitcher(5000);

        QCOMPARE(stitcher.appendFrame(frame).status,
                 StitchResult::Status::Initialized);
        const StitchResult r = stitcher.appendFrame(frame);
        QCOMPARE(r.status, StitchResult::Status::NoChange);
        QCOMPARE(stitcher.result().height(), 260);
    }

    void testMaxHeightClamp()
    {
        const QImage full = makePatternCanvas(320, 900);
        ImageStitcher stitcher(380);

        QCOMPARE(stitcher.appendFrame(full.copy(0, 0, 320, 260)).status,
                 StitchResult::Status::Initialized);
        const StitchResult r =
          stitcher.appendFrame(full.copy(0, 150, 320, 260));
        QCOMPARE(r.status, StitchResult::Status::MaxHeightReached);
        QCOMPARE(stitcher.result().height(), 380);
    }
};

QTEST_MAIN(TestImageStitcher)
#include "test_image_stitcher.moc"
