// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QColor>
#include <QPainterPath>
#include <QPixmap>
#include <QPoint>
#include <QRectF>
#include <QSize>
#include <QString>

class QComboBox;
class QMenu;
class QPainter;
class QWidget;

namespace LiquidGlass {

enum class ThemeMode
{
    LiquidLight = 1, // 唯一默认主题：通透液态玻璃（晶透冷白玻璃 + 冰蓝微色散光边）

    // 兼容旧配置的别名，全部统一映射为通透液态玻璃
    LiquidDark = LiquidLight,
    CyberNeon = LiquidLight,
    QuantumIndigo = LiquidLight,
    HoloFrost = LiquidLight,
    Auto = LiquidLight,
    Dark = LiquidLight,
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

void styleComboBox(QComboBox* combo);

void prepareMenuForPopup(QMenu* menu);

QString menuStyleSheet(const Palette& pal);

} // namespace LiquidGlass
