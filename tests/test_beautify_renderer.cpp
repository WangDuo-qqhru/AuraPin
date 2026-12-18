// SPDX-License-Identifier: GPL-3.0-or-later

#include "beautify/beautifyrenderer.h"

#include <QImage>
#include <QtTest/QtTest>

class TestBeautifyRenderer : public QObject
{
    Q_OBJECT

private slots:
    void testEmptyInputReturnsNull()
    {
        BeautifyOptions opt;
        QVERIFY(BeautifyRenderer::render(QImage(), opt).isNull());
    }

    void testOutputDimensionsAndFrame()
    {
        QImage src(120, 80, QImage::Format_ARGB32);
        src.fill(QColor(30, 144, 255));

        BeautifyOptions opt;
        opt.padding = 24;
        opt.windowFrame = false;
        const QImage plain = BeautifyRenderer::render(src, opt);
        QCOMPARE(plain.size(), QSize(168, 128));

        opt.windowFrame = true;
        const QImage framed = BeautifyRenderer::render(src, opt);
        QCOMPARE(framed.size(),
                 QSize(168, 128 + BeautifyRenderer::kWindowFrameHeight));
    }

    void testPresetsAndBoundsClamp()
    {
        QImage src(60, 40, QImage::Format_ARGB32);
        src.fill(Qt::white);

        const auto all = BeautifyRenderer::presets();
        QCOMPARE(all.size(), 6);

        for (const auto& info : all) {
            BeautifyOptions opt;
            opt.preset = info.preset;
            opt.padding = 16;
            opt.cornerRadius = 10;
            opt.shadowEnabled = !info.transparent;
            const QImage res = BeautifyRenderer::render(src, opt);
            QCOMPARE(res.size(), QSize(92, 72));
            if (info.transparent) {
                QCOMPARE(qAlpha(res.pixel(0, 0)), 0);
            } else {
                QCOMPARE(qAlpha(res.pixel(0, 0)), 255);
            }
        }

        // Clamping extreme padding/radius should not crash
        BeautifyOptions extreme;
        extreme.padding = 500;
        extreme.cornerRadius = 300;
        extreme.shadowRadius = 200;
        const QImage clamped = BeautifyRenderer::render(src, extreme);
        QCOMPARE(clamped.size(), QSize(60 + 96 * 2, 40 + 96 * 2));
    }
};

QTEST_MAIN(TestBeautifyRenderer)
#include "test_beautify_renderer.moc"
