// SPDX-License-Identifier: GPL-3.0-or-later

#include "utils/smartregiondetector.h"

#include <QPainter>
#include <QtTest/QtTest>
#include <cmath>

class TestSmartRegionDetector : public QObject
{
    Q_OBJECT

private slots:
    void testShrinkWhiteBorderCard()
    {
        QImage img(400, 300, QImage::Format_RGB32);
        img.fill(Qt::white);
        QPainter p(&img);
        p.fillRect(QRect(140, 110, 120, 80), QColor(43, 125, 233));
        p.end();

        // Loose selection with wide white margins around the 120x80 card
        QRect loose(80, 60, 240, 180);
        QRect shrunk = SmartRegionDetector::shrinkRectToContent(img, loose);

        QVERIFY(std::abs(shrunk.left() - 140) <= 3);
        QVERIFY(std::abs(shrunk.top() - 110) <= 3);
        QVERIFY(std::abs(shrunk.right() - 259) <= 3);
        QVERIFY(std::abs(shrunk.bottom() - 189) <= 3);
    }

    void testDetectVisualRegionCard()
    {
        QImage img(400, 300, QImage::Format_RGB32);
        img.fill(Qt::white);
        QPainter p(&img);
        p.fillRect(QRect(140, 110, 120, 80), QColor(232, 238, 246));
        p.setPen(QPen(QColor(180, 190, 205), 2));
        p.drawRect(QRect(140, 110, 119, 79));
        p.end();

        // Center point
        QRect rCenter =
          SmartRegionDetector::detectVisualRegionAt(img, QPoint(200, 150));
        QVERIFY(rCenter.isValid());
        QVERIFY(std::abs(rCenter.left() - 140) <= 4);
        QVERIFY(std::abs(rCenter.top() - 110) <= 4);
        QVERIFY(std::abs(rCenter.width() - 120) <= 8);
        QVERIFY(std::abs(rCenter.height() - 80) <= 8);

        // Off-center point inside the card
        QRect rOff =
          SmartRegionDetector::detectVisualRegionAt(img, QPoint(155, 170));
        QVERIFY(rOff.isValid());
        QVERIFY(rOff.contains(QPoint(155, 170)));
        QVERIFY(std::abs(rOff.width() - 120) <= 8);
        QVERIFY(std::abs(rOff.height() - 80) <= 8);
    }

    void testDetectVisualRegionGrid()
    {
        QImage img(500, 400, QImage::Format_RGB32);
        img.fill(QColor(246, 247, 249));
        QPainter p(&img);
        // 2x2 dashboard card grid
        const QRect cards[4] = {
            QRect(30, 30, 200, 150),
            QRect(260, 30, 200, 150),
            QRect(30, 210, 200, 150),
            QRect(260, 210, 200, 150),
        };
        for (const QRect& c : cards) {
            p.fillRect(c, Qt::white);
            p.setPen(QPen(QColor(200, 206, 216), 2));
            p.drawRect(c.adjusted(0, 0, -1, -1));
        }
        p.end();

        // Cursor inside bottom-right card
        QPoint pt(350, 285);
        QRect detected = SmartRegionDetector::detectVisualRegionAt(img, pt);
        QVERIFY(detected.isValid());
        QVERIFY(detected.contains(pt));
        QVERIFY(std::abs(detected.left() - 260) <= 6);
        QVERIFY(std::abs(detected.top() - 210) <= 6);
        QVERIFY(std::abs(detected.width() - 200) <= 10);
        QVERIFY(std::abs(detected.height() - 150) <= 10);
    }

    void testExpandRectToBorder()
    {
        QImage img(400, 300, QImage::Format_RGB32);
        img.fill(Qt::white);
        QPainter p(&img);
        p.fillRect(QRect(100, 80, 180, 120), QColor(235, 242, 252));
        p.setPen(QPen(QColor(43, 125, 233), 2));
        p.drawRect(QRect(100, 80, 179, 119));
        p.end();

        // Sub-rect strictly inside the card
        QRect inner(140, 110, 80, 50);
        QRect expanded = SmartRegionDetector::expandRectToBorder(img, inner);

        QVERIFY(std::abs(expanded.left() - 100) <= 4);
        QVERIFY(std::abs(expanded.top() - 80) <= 4);
        QVERIFY(std::abs(expanded.right() - 279) <= 4);
        QVERIFY(std::abs(expanded.bottom() - 199) <= 4);
    }

    void testOpenBackgroundReturnsEmpty()
    {
        QImage img(800, 600, QImage::Format_RGB32);
        img.fill(QColor(248, 249, 251));

        const QRect detected =
          SmartRegionDetector::detectVisualRegionAt(img, QPoint(400, 300));
        QVERIFY(detected.isEmpty());
    }
};

QTEST_MAIN(TestSmartRegionDetector)
#include "test_smart_region_detector.moc"
