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
        p.fillRect(0, 0, 120, 120, QColor(0, 122, 255));
        p.end();

        const QPixmap blurred = LiquidGlass::createBlurredBackdrop(src, 6);
        QVERIFY(!blurred.isNull());
        QCOMPARE(blurred.width(), 100);
        QCOMPARE(blurred.height(), 50);
        QCOMPARE(blurred.devicePixelRatio(), 1.5);
    }

    void testSingleLiquidLightPalette()
    {
        const auto liqLight =
          LiquidGlass::paletteForTheme(LiquidGlass::ThemeMode::LiquidLight);
        const auto compatDark =
          LiquidGlass::paletteForTheme(LiquidGlass::ThemeMode::LiquidDark);
        const auto compatCyber =
          LiquidGlass::paletteForTheme(LiquidGlass::ThemeMode::CyberNeon);
        const auto compatQuantum =
          LiquidGlass::paletteForTheme(LiquidGlass::ThemeMode::QuantumIndigo);

        QVERIFY(liqLight.isLiquid);
        QVERIFY(!liqLight.dark);
        QCOMPARE(liqLight.accent, QColor(0x00, 0x7A, 0xFF));
        QCOMPARE(compatDark.canvasTint, liqLight.canvasTint);
        QCOMPARE(compatCyber.accent, liqLight.accent);
        QCOMPARE(compatQuantum.textPrimary, liqLight.textPrimary);

        const QString menuQss = LiquidGlass::menuStyleSheet(liqLight);
        QVERIFY(menuQss.contains(QStringLiteral("QMenu::item:selected")));
    }

    void testThemeAlwaysLiquidLight()
    {
        LiquidGlass::setThemeMode(LiquidGlass::ThemeMode::CyberNeon);
        QCOMPARE(LiquidGlass::currentThemeMode(),
                 LiquidGlass::ThemeMode::LiquidLight);
        QVERIFY(!LiquidGlass::isDarkTheme());

        LiquidGlass::invalidateThemeCache();
        QCOMPARE(LiquidGlass::currentThemeMode(),
                 LiquidGlass::ThemeMode::LiquidLight);
        QCOMPARE(LiquidGlass::currentPalette().accent, QColor(0x00, 0x7A, 0xFF));
    }
};

QTEST_MAIN(TestLiquidGlass)
#include "test_liquid_glass.moc"
