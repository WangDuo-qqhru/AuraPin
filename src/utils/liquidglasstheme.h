// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QColor>
#include <QPainterPath>
#include <QPixmap>
#include <QPoint>
#include <QRectF>
#include <QSize>
#include <QString>

class QPainter;
class QWidget;

namespace LiquidGlass {

enum class ThemeMode
{
    LiquidDark = 0,    // 默认：深邃液态玻璃（低不透烟熏蓝黑 + 高折射镜面弧光）
    LiquidLight = 1,   // 通透液态玻璃（晶透冷白玻璃 + 冰蓝微色散光边）
    CyberNeon = 2,     // 霓虹赛博 HUD
    QuantumIndigo = 3, // 量子深空 HUD

    // Backward-compatible aliases
    HoloFrost = LiquidLight,
    Auto = LiquidDark,
    Dark = LiquidDark,
    Light = LiquidLight
};

struct Palette
{
    bool dark{ true };
    bool isLiquid{ true };
    qreal cornerRadius{ 16.0 };

    // Canvas-frosted glass fill (for in-capture desktop overlays)
    QColor glassTop;
    QColor glassBottom;

    // Hardware acrylic window tint & top-level shell fill
    QColor canvasTint;
    QColor windowFillTop;
    QColor windowFillBottom;

    // Nested glass card / surface
    QColor cardBg;
    QColor cardBorder;
    QColor chamferLine;

    // Specular rim highlight & liquid refraction
    QColor rimTop;
    QColor rimBottom;
    QColor specularArc;
    QColor dispersionEdge;
    QColor outerBorder;
    QColor divider;

    // Typography & accents
    QColor textPrimary;
    QColor textSecondary;
    QColor accent;
    QColor accentHover;
    QColor accentSecondary;
    QColor accentSoft;
    QColor glowPrimary;
    QColor glowSecondary;
    QColor hudGridDot;
    QColor hoverBg;
    QColor pressedBg;
};

QString uiConfigFilePath();

ThemeMode currentThemeMode();
void setThemeMode(ThemeMode mode);
void invalidateThemeCache();

bool isSystemDarkMode();
bool isDarkTheme();

Palette paletteForTheme(ThemeMode mode);
Palette paletteFor(bool dark);
Palette currentPalette();

QPainterPath chamferedRectPath(const QRectF& rect, qreal bevel = 10.0);

QPixmap createBlurredBackdrop(const QPixmap& source, int radius = 7);

void paintFrostedPanel(QPainter& p,
                       const QRectF& localRect,
                       qreal radius,
                       const QPixmap& blurredBackdrop,
                       const QSize& logicalCanvasSize,
                       const QPoint& widgetTopLeftInCanvas,
                       const Palette& pal);

void paintGlassWindowShell(QPainter& p,
                           const QRectF& rect,
                           qreal radius,
                           const Palette& pal);

void paintCyberCard(QPainter& p,
                    const QRectF& rect,
                    const Palette& pal,
                    qreal bevel = 10.0);

void applyWin11Backdrop(QWidget* w, bool dark, bool acrylic = true);

QString menuStyleSheet(const Palette& pal);

} // namespace LiquidGlass
