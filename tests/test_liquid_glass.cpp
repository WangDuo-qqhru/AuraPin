// SPDX-License-Identifier: GPL-3.0-or-later

#include "utils/liquidglasstheme.h"

#include <QPainter>
#include <QPixmap>
#include <QtTest/QtTest>

class TestLiquidGlass : public QObject
{
    Q_OBJECT

private slots:
    void testBlurBackdropAndDpr()
    {
        QVERIFY(LiquidGlass::createBlurredBackdrop(QPixmap()).isNull());

        QPixmap src(400, 200);
        src.fill(Qt::white);
        src.setDevicePixelRatio(1.5);
        QPainter p(&src);
        p.fillRect(0, 0, 120, 120, QColor(0, 240, 255));
        p.end();

        const QPixmap blurred = LiquidGlass::createBlurredBackdrop(src, 6);
        QVERIFY(!blurred.isNull());
        QCOMPARE(blurred.width(), 100);
        QCOMPARE(blurred.height(), 50);
        QCOMPARE(blurred.devicePixelRatio(), 1.5);
    }

    void testCyberThemesAndChamferedPath()
    {
        const auto liqDark =
          LiquidGlass::paletteForTheme(LiquidGlass::ThemeMode::LiquidDark);
        const auto liqLight =
          LiquidGlass::paletteForTheme(LiquidGlass::ThemeMode::LiquidLight);
        const auto cyber =
          LiquidGlass::paletteForTheme(LiquidGlass::ThemeMode::CyberNeon);
        const auto quantum =
          LiquidGlass::paletteForTheme(LiquidGlass::ThemeMode::QuantumIndigo);
        const auto holo =
          LiquidGlass::paletteForTheme(LiquidGlass::ThemeMode::HoloFrost);

        QVERIFY(liqDark.isLiquid);
        QVERIFY(liqDark.dark);
        QVERIFY(liqLight.isLiquid);
        QVERIFY(!liqLight.dark);
        QVERIFY(!cyber.isLiquid);
        QVERIFY(!quantum.isLiquid);
        QVERIFY(liqDark.canvasTint.alpha() < cyber.canvasTint.alpha());
        QCOMPARE(liqLight.canvasTint, holo.canvasTint);

        QVERIFY(cyber.dark);
        QVERIFY(quantum.dark);
        QVERIFY(!holo.dark);
        QCOMPARE(cyber.accent, QColor(0x00, 0xF0, 0xFF));
        QCOMPARE(cyber.accentSecondary, QColor(0xB0, 0x26, 0xFF));
        QVERIFY(cyber.canvasTint.alpha() > 0 && cyber.canvasTint.alpha() < 200);
        QVERIFY(quantum.accent != cyber.accent);
        QVERIFY(holo.textPrimary != cyber.textPrimary);

        const QPainterPath path =
          LiquidGlass::chamferedRectPath(QRectF(0, 0, 200, 100), 10.0);
        QVERIFY(!path.isEmpty());
        QVERIFY(path.contains(QPointF(100, 50)));
        // Chamfered top-right corner clips out (199, 1)
        QVERIFY(!path.contains(QPointF(199, 1)));

        const QString menuQss = LiquidGlass::menuStyleSheet(cyber);
        QVERIFY(menuQss.contains(QStringLiteral("QMenu::item:selected")));
    }

    void testThemeCacheAndSwitch()
    {
        const auto orig = LiquidGlass::currentThemeMode();

        LiquidGlass::setThemeMode(LiquidGlass::ThemeMode::CyberNeon);
        QCOMPARE(LiquidGlass::currentThemeMode(), LiquidGlass::ThemeMode::CyberNeon);
        QCOMPARE(LiquidGlass::currentPalette().accent, QColor(0x00, 0xF0, 0xFF));

        LiquidGlass::invalidateThemeCache();
        QCOMPARE(LiquidGlass::currentThemeMode(), LiquidGlass::ThemeMode::CyberNeon);

        LiquidGlass::setThemeMode(LiquidGlass::ThemeMode::LiquidLight);
        QCOMPARE(LiquidGlass::currentThemeMode(), LiquidGlass::ThemeMode::LiquidLight);
        QVERIFY(!LiquidGlass::isDarkTheme());

        LiquidGlass::setThemeMode(orig);
        QCOMPARE(LiquidGlass::currentThemeMode(), orig);
    }
};

QTEST_MAIN(TestLiquidGlass)
#include "test_liquid_glass.moc"
