// SPDX-License-Identifier: GPL-3.0-or-later

#include "liquidglasstheme.h"

#include <QAbstractItemView>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QLinearGradient>
#include <QListView>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QRadialGradient>
#include <QSettings>
#include <QStandardPaths>
#include <QWidget>
#include <algorithm>
#include <vector>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <dwmapi.h>
#include <windows.h>
#endif

namespace {

bool dirIsWritableForConfig(const QString& dirPath, const QString& filePath)
{
    if (dirPath.isEmpty()) {
        return false;
    }
    if (QFile::exists(filePath)) {
        QFile f(filePath);
        return f.open(QIODevice::ReadWrite | QIODevice::Append);
    }
    const QString probe = dirPath + QStringLiteral("/.aurapin_ui_probe");
    QFile f(probe);
    if (f.open(QIODevice::WriteOnly)) {
        f.close();
        QFile::remove(probe);
        return true;
    }
    return false;
}

void boxBlurHorizontal(const QImage& src, QImage& dst, int radius)
{
    const int w = src.width();
    const int h = src.height();
    if (w <= 0 || h <= 0 || radius <= 0) {
        dst = src;
        return;
    }
    const int win = radius * 2 + 1;
    for (int y = 0; y < h; ++y) {
        const QRgb* inRow = reinterpret_cast<const QRgb*>(src.constScanLine(y));
        QRgb* outRow = reinterpret_cast<QRgb*>(dst.scanLine(y));
        long sumR = 0, sumG = 0, sumB = 0;
        for (int dx = -radius; dx <= radius; ++dx) {
            const QRgb c = inRow[std::clamp(dx, 0, w - 1)];
            sumR += qRed(c);
            sumG += qGreen(c);
            sumB += qBlue(c);
        }
        for (int x = 0; x < w; ++x) {
            outRow[x] = qRgb(static_cast<int>(sumR / win),
                             static_cast<int>(sumG / win),
                             static_cast<int>(sumB / win));
            const QRgb leavePx = inRow[std::clamp(x - radius, 0, w - 1)];
            const QRgb enterPx = inRow[std::clamp(x + radius + 1, 0, w - 1)];
            sumR += qRed(enterPx) - qRed(leavePx);
            sumG += qGreen(enterPx) - qGreen(leavePx);
            sumB += qBlue(enterPx) - qBlue(leavePx);
        }
    }
}

void boxBlurVertical(const QImage& src, QImage& dst, int radius)
{
    const int w = src.width();
    const int h = src.height();
    if (w <= 0 || h <= 0 || radius <= 0) {
        dst = src;
        return;
    }
    const int win = radius * 2 + 1;
    std::vector<long> colR(static_cast<size_t>(w), 0);
    std::vector<long> colG(static_cast<size_t>(w), 0);
    std::vector<long> colB(static_cast<size_t>(w), 0);

    for (int dy = -radius; dy <= radius; ++dy) {
        const QRgb* row =
          reinterpret_cast<const QRgb*>(src.constScanLine(std::clamp(dy, 0, h - 1)));
        for (int x = 0; x < w; ++x) {
            colR[x] += qRed(row[x]);
            colG[x] += qGreen(row[x]);
            colB[x] += qBlue(row[x]);
        }
    }

    for (int y = 0; y < h; ++y) {
        QRgb* outRow = reinterpret_cast<QRgb*>(dst.scanLine(y));
        for (int x = 0; x < w; ++x) {
            outRow[x] = qRgb(static_cast<int>(colR[x] / win),
                             static_cast<int>(colG[x] / win),
                             static_cast<int>(colB[x] / win));
        }
        const QRgb* leaveRow = reinterpret_cast<const QRgb*>(
          src.constScanLine(std::clamp(y - radius, 0, h - 1)));
        const QRgb* enterRow = reinterpret_cast<const QRgb*>(
          src.constScanLine(std::clamp(y + radius + 1, 0, h - 1)));
        for (int x = 0; x < w; ++x) {
            colR[x] += qRed(enterRow[x]) - qRed(leaveRow[x]);
            colG[x] += qGreen(enterRow[x]) - qGreen(leaveRow[x]);
            colB[x] += qBlue(enterRow[x]) - qBlue(leaveRow[x]);
        }
    }
}

QString& cachedUiConfigPath()
{
    static QString s_cachedPath;
    return s_cachedPath;
}

bool& themeCacheLoadedFlag()
{
    static bool s_loaded = false;
    return s_loaded;
}

void drawLiquidGlassRim(QPainter& p,
                        const QRectF& rect,
                        qreal radius,
                        const LiquidGlass::Palette& pal)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(Qt::NoBrush);

    // 1. 内层光学玻璃镜面折射边（左上强白反光 -> 右下柔和冷蓝微色散）
    const QRectF innerRect = rect.adjusted(1.0, 1.0, -1.0, -1.0);
    const qreal innerRadius = std::max<qreal>(2.0, radius - 1.0);
    QLinearGradient specGrad(innerRect.topLeft(), innerRect.bottomRight());
    specGrad.setColorAt(0.0, pal.rimTop);
    specGrad.setColorAt(0.36, QColor(255, 255, 255, 115));
    specGrad.setColorAt(0.72, pal.dispersionEdge);
    specGrad.setColorAt(1.0, pal.rimBottom);
    p.setPen(QPen(QBrush(specGrad), 1.15));
    p.drawRoundedRect(innerRect, innerRadius, innerRadius);

    // 2. 外层极细毛玻璃轮廓线
    const QRectF outerRect = rect.adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(pal.outerBorder, 1.0));
    p.drawRoundedRect(outerRect, radius, radius);
    p.restore();
}

} // namespace

namespace LiquidGlass {

QString uiConfigFilePath()
{
    QString& cached = cachedUiConfigPath();
    if (!cached.isEmpty()) {
        return cached;
    }
#ifdef USE_PORTABLE_CONFIG
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString portablePath = appDir + QStringLiteral("/ui-config.ini");
    if (dirIsWritableForConfig(appDir, portablePath)) {
        cached = portablePath;
        return cached;
    }
#endif
    const QString userDir =
      QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QDir().mkpath(userDir);
    cached = userDir + QStringLiteral("/ui-config.ini");
    return cached;
}

void invalidateThemeCache()
{
    cachedUiConfigPath().clear();
    themeCacheLoadedFlag() = false;
}

ThemeMode currentThemeMode()
{
    themeCacheLoadedFlag() = true;
    return ThemeMode::LiquidLight;
}

void setThemeMode(ThemeMode)
{
    themeCacheLoadedFlag() = true;
}

bool isSystemDarkMode()
{
    return false;
}

bool isDarkTheme()
{
    return false;
}

Palette paletteForTheme(ThemeMode)
{
    Palette p;
    // 通透液态玻璃（冷光水晶白）
    p.dark = false;
    p.isLiquid = true;
    p.cornerRadius = 16.0;
    p.canvasTint = QColor(246, 250, 255, 86);
    p.glassTop = QColor(255, 255, 255, 178);
    p.glassBottom = QColor(235, 244, 255, 142);
    p.windowFillTop = QColor(250, 252, 255, 128);
    p.windowFillBottom = QColor(234, 243, 255, 112);
    p.cardBg = QColor(255, 255, 255, 128);
    p.cardBorder = QColor(255, 255, 255, 210);
    p.chamferLine = QColor(255, 255, 255, 235);
    p.rimTop = QColor(255, 255, 255, 248);
    p.rimBottom = QColor(125, 185, 255, 115);
    p.specularArc = QColor(255, 255, 255, 115);
    p.dispersionEdge = QColor(120, 195, 255, 90);
    p.outerBorder = QColor(255, 255, 255, 195);
    p.divider = QColor(0, 75, 155, 28);
    p.textPrimary = QColor(0x0D, 0x18, 0x29);
    p.textSecondary = QColor(0x49, 0x5D, 0x78);
    p.accent = QColor(0x00, 0x7A, 0xFF);
    p.accentHover = QColor(0x00, 0x62, 0xD6);
    p.accentSecondary = QColor(0x7C, 0x3A, 0xED);
    p.accentSoft = QColor(0, 122, 255, 34);
    p.glowPrimary = QColor(120, 210, 255, 42);
    p.glowSecondary = QColor(175, 145, 255, 32);
    p.hudGridDot = QColor(0, 0, 0, 0);
    p.hoverBg = QColor(255, 255, 255, 95);
    p.pressedBg = QColor(0, 122, 255, 44);
    return p;
}

Palette paletteFor(bool)
{
    return paletteForTheme(ThemeMode::LiquidLight);
}

Palette currentPalette()
{
    return paletteForTheme(ThemeMode::LiquidLight);
}

QPainterPath chamferedRectPath(const QRectF& rect, qreal bevel)
{
    const qreal b = std::clamp(
      bevel, 2.0, std::min(rect.width(), rect.height()) * 0.35);
    const qreal x0 = rect.left();
    const qreal y0 = rect.top();
    const qreal x1 = rect.right();
    const qreal y1 = rect.bottom();

    QPainterPath path;
    path.moveTo(x0 + 4.0, y0);
    path.lineTo(x1 - b, y0);
    path.lineTo(x1, y0 + b);
    path.lineTo(x1, y1 - 4.0);
    path.quadTo(x1, y1, x1 - 4.0, y1);
    path.lineTo(x0 + b, y1);
    path.lineTo(x0, y1 - b);
    path.lineTo(x0, y0 + 4.0);
    path.quadTo(x0, y0, x0 + 4.0, y0);
    path.closeSubpath();
    return path;
}

QPixmap createBlurredBackdrop(const QPixmap& source, int radius)
{
    if (source.isNull()) {
        return {};
    }
    const qreal dpr =
      source.devicePixelRatio() > 0.0 ? source.devicePixelRatio() : 1.0;
    QImage img = source.toImage();
    if (img.isNull()) {
        return {};
    }
    const int sw = std::max(1, img.width() / 4);
    const int sh = std::max(1, img.height() / 4);
    QImage scaledImg =
      img.scaled(sw, sh, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
        .convertToFormat(QImage::Format_RGB32);

    const int effRadius = std::clamp(radius, 1, 24);
    QImage tmp(scaledImg.size(), QImage::Format_RGB32);
    QImage out(scaledImg.size(), QImage::Format_RGB32);

    boxBlurHorizontal(scaledImg, tmp, effRadius);
    boxBlurVertical(tmp, out, effRadius);
    boxBlurHorizontal(out, tmp, effRadius);
    boxBlurVertical(tmp, out, effRadius);

    QPixmap res = QPixmap::fromImage(out);
    res.setDevicePixelRatio(dpr);
    return res;
}

void paintFrostedPanel(QPainter& p,
                       const QRectF& localRect,
                       qreal radius,
                       const QPixmap& blurredBackdrop,
                       const QSize& logicalCanvasSize,
                       const QPoint& widgetTopLeftInCanvas,
                       const Palette& pal)
{
    if (localRect.isEmpty()) {
        return;
    }

    const qreal effRadius = pal.isLiquid
                              ? std::min(radius + 4.0, localRect.height() * 0.5)
                              : radius;

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    QPainterPath clipPath;
    clipPath.addRoundedRect(localRect, effRadius, effRadius);
    p.setClipPath(clipPath);

    // 1. Real desktop refraction backdrop beneath panel
    if (!blurredBackdrop.isNull() && logicalCanvasSize.width() > 0 &&
        logicalCanvasSize.height() > 0) {
        const double sx =
          double(blurredBackdrop.width()) / logicalCanvasSize.width();
        const double sy =
          double(blurredBackdrop.height()) / logicalCanvasSize.height();
        const QRectF canvasRect = localRect.translated(widgetTopLeftInCanvas);
        QRectF srcRect(canvasRect.x() * sx,
                       canvasRect.y() * sy,
                       canvasRect.width() * sx,
                       canvasRect.height() * sy);
        const QRectF bounds(
          0.0, 0.0, blurredBackdrop.width(), blurredBackdrop.height());
        srcRect = srcRect.intersected(bounds);
        if (srcRect.isValid() && !srcRect.isEmpty()) {
            p.drawPixmap(localRect, blurredBackdrop, srcRect);
        }
    }

    // 2. Liquid Glass / Cyber tint gradient
    QLinearGradient bodyGrad(localRect.topLeft(), localRect.bottomRight());
    bodyGrad.setColorAt(0.0, pal.glassTop);
    bodyGrad.setColorAt(1.0, pal.glassBottom);
    p.fillPath(clipPath, bodyGrad);

    if (pal.isLiquid) {
        // 3a. 液态玻璃曲面镜面高光带（上半部柔和液态光泽）
        const qreal glossH = std::min(localRect.height() * 0.48, 28.0);
        QRectF glossRect(localRect.left(), localRect.top(), localRect.width(), glossH);
        QLinearGradient specGrad(glossRect.topLeft(), glossRect.bottomLeft());
        specGrad.setColorAt(0.0, pal.specularArc);
        specGrad.setColorAt(1.0, Qt::transparent);
        p.fillRect(glossRect, specGrad);
    } else {
        // 3b. Subtle neon holographic laser hairline along top edge
        QLinearGradient topLaser(localRect.topLeft(), localRect.topRight());
        topLaser.setColorAt(0.0, Qt::transparent);
        topLaser.setColorAt(0.25, pal.accent);
        topLaser.setColorAt(0.75, pal.accentSecondary);
        topLaser.setColorAt(1.0, Qt::transparent);
        p.setPen(QPen(QBrush(topLaser), 1.4));
        p.drawLine(QPointF(localRect.left() + effRadius, localRect.top() + 0.8),
                   QPointF(localRect.right() - effRadius, localRect.top() + 0.8));
    }

    p.restore();

    // 4. Specular liquid glass rim & crisp hairline outline
    drawLiquidGlassRim(p, localRect, effRadius, pal);
}

void paintGlassWindowShell(QPainter& p,
                           const QRectF& rect,
                           qreal radius,
                           const Palette& pal)
{
    if (rect.isEmpty()) {
        return;
    }

    const qreal effRadius = pal.isLiquid ? std::max(radius, pal.cornerRadius) : radius;

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);

    QPainterPath path;
    path.addRoundedRect(rect, effRadius, effRadius);
    p.setClipPath(path);

    // 1. Semi-transparent base letting Windows 11 GPU Acrylic shine through
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.fillPath(path, pal.canvasTint);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);

    // 2. Dual-corner ambient aurora blooms
    QRadialGradient tlAura(rect.topLeft() + QPointF(90, 60),
                           std::max(rect.width(), rect.height()) * 0.55);
    tlAura.setColorAt(0.0, pal.glowPrimary);
    tlAura.setColorAt(1.0, Qt::transparent);
    p.fillRect(rect, tlAura);

    QRadialGradient brAura(rect.bottomRight() - QPointF(80, 60),
                           std::max(rect.width(), rect.height()) * 0.50);
    brAura.setColorAt(0.0, pal.glowSecondary);
    brAura.setColorAt(1.0, Qt::transparent);
    p.fillRect(rect, brAura);

    if (pal.isLiquid) {
        // 3a. 液态玻璃顶部曲面高光带（从顶部边缘平滑渐隐）
        const qreal specH = std::min(rect.height() * 0.24, 96.0);
        QRectF specRect(rect.left(), rect.top(), rect.width(), specH);
        QLinearGradient specGrad(specRect.topLeft(), specRect.bottomLeft());
        specGrad.setColorAt(0.0, pal.specularArc);
        specGrad.setColorAt(0.55,
                            QColor(pal.specularArc.red(),
                                   pal.specularArc.green(),
                                   pal.specularArc.blue(),
                                   pal.specularArc.alpha() / 3));
        specGrad.setColorAt(1.0, Qt::transparent);
        p.fillRect(specRect, specGrad);
    } else {
        // 3b. Subtle 24px HUD micro-dot matrix + laser scanline
        p.setPen(Qt::NoPen);
        p.setBrush(pal.hudGridDot);
        constexpr int step = 24;
        for (int y = 16; y < static_cast<int>(rect.height()) - 10; y += step) {
            for (int x = 16; x < static_cast<int>(rect.width()) - 10; x += step) {
                p.drawRect(QRectF(x, y, 1.5, 1.5));
            }
        }

        QLinearGradient laser(rect.topLeft(), rect.topRight());
        laser.setColorAt(0.0, Qt::transparent);
        laser.setColorAt(0.22, pal.accent);
        laser.setColorAt(0.78, pal.accentSecondary);
        laser.setColorAt(1.0, Qt::transparent);
        p.setPen(QPen(QBrush(laser), 1.6));
        p.drawLine(QPointF(rect.left() + 18.0, rect.top() + 1.0),
                   QPointF(rect.right() - 18.0, rect.top() + 1.0));
    }

    p.restore();

    // 4. Outer liquid crystal rim
    drawLiquidGlassRim(p, rect, effRadius, pal);
}

void paintCyberCard(QPainter& p,
                    const QRectF& rect,
                    const Palette& pal,
                    qreal bevel)
{
    if (rect.isEmpty()) {
        return;
    }

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF inner = rect.adjusted(0.5, 0.5, -0.5, -0.5);
    if (pal.isLiquid) {
        // 整体液态玻璃风格卡片：大圆角通透玻璃 + 顶部柔亮高光边
        constexpr qreal cardRadius = 14.0;
        QPainterPath path;
        path.addRoundedRect(inner, cardRadius, cardRadius);

        QLinearGradient fillGrad(inner.topLeft(), inner.bottomRight());
        fillGrad.setColorAt(0.0, pal.cardBg);
        fillGrad.setColorAt(1.0,
                            QColor(pal.cardBg.red(),
                                   pal.cardBg.green(),
                                   pal.cardBg.blue(),
                                   std::max(14, pal.cardBg.alpha() - 8)));
        p.fillPath(path, fillGrad);

        QLinearGradient borderGrad(inner.topLeft(), inner.bottomRight());
        borderGrad.setColorAt(0.0, pal.rimTop);
        borderGrad.setColorAt(0.45, pal.cardBorder);
        borderGrad.setColorAt(1.0, pal.dispersionEdge);
        p.setPen(QPen(QBrush(borderGrad), 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);

        p.restore();
        return;
    }

    const QPainterPath path = chamferedRectPath(inner, bevel);

    QLinearGradient fillGrad(inner.topLeft(), inner.bottomRight());
    fillGrad.setColorAt(0.0, pal.cardBg);
    fillGrad.setColorAt(1.0,
                        QColor(pal.cardBg.red(),
                               pal.cardBg.green(),
                               pal.cardBg.blue(),
                               std::max(30, pal.cardBg.alpha() - 28)));
    p.fillPath(path, fillGrad);

    QLinearGradient borderGrad(inner.topLeft(), inner.bottomRight());
    borderGrad.setColorAt(0.0, pal.chamferLine);
    borderGrad.setColorAt(0.5, pal.cardBorder);
    borderGrad.setColorAt(1.0,
                          QColor(pal.accentSecondary.red(),
                                 pal.accentSecondary.green(),
                                 pal.accentSecondary.blue(),
                                 95));
    p.setPen(QPen(QBrush(borderGrad), 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);

    // Subtle top-left & bottom-right tactical corner ticks
    p.setPen(QPen(pal.accent, 1.6, Qt::SolidLine, Qt::SquareCap));
    p.drawLine(QPointF(inner.left(), inner.top() + 10.0),
               QPointF(inner.left(), inner.top() + 3.0));
    p.drawLine(QPointF(inner.left() + 3.0, inner.top()),
               QPointF(inner.left() + 14.0, inner.top()));
    p.drawLine(QPointF(inner.right() - 14.0, inner.bottom()),
               QPointF(inner.right() - 3.0, inner.bottom()));
    p.restore();
}

void applyWin11Backdrop(QWidget* w, bool dark, bool acrylic)
{
#ifdef Q_OS_WIN
    if (!w) {
        return;
    }
    HWND hwnd = reinterpret_cast<HWND>(w->winId());
    if (!hwnd) {
        return;
    }

    const BOOL useDark = dark ? TRUE : FALSE;
    // DWMWA_USE_IMMERSIVE_DARK_MODE = 20
    DwmSetWindowAttribute(hwnd, 20, &useDark, sizeof(useDark));

    // DWMWA_WINDOW_CORNER_PREFERENCE = 33, DWMWCP_ROUND = 2
    const DWORD cornerPref = 2;
    DwmSetWindowAttribute(hwnd, 33, &cornerPref, sizeof(cornerPref));

    const Palette pal = currentPalette();
    const COLORREF borderCol =
      pal.isLiquid
        ? (pal.dark ? RGB(180, 215, 245) : RGB(235, 245, 255))
        : RGB(pal.accent.red(), pal.accent.green(), pal.accent.blue());
    // DWMWA_BORDER_COLOR = 34
    DwmSetWindowAttribute(hwnd, 34, &borderCol, sizeof(borderCol));

    if (acrylic) {
        const MARGINS margins = { -1, -1, -1, -1 };
        DwmExtendFrameIntoClientArea(hwnd, &margins);
        // DWMWA_SYSTEMBACKDROP_TYPE = 38, DWMSBT_TRANSIENTWINDOW (Acrylic) = 3
        const DWORD backdropType = 3;
        DwmSetWindowAttribute(hwnd, 38, &backdropType, sizeof(backdropType));
    }
#else
    Q_UNUSED(w)
    Q_UNUSED(dark)
    Q_UNUSED(acrylic)
#endif
}

void styleComboBox(QComboBox* combo)
{
    if (!combo) {
        return;
    }
    const Palette pal = currentPalette();

    auto* lv = new QListView(combo);
    lv->setUniformItemSizes(true);
    lv->setSpacing(2);
    lv->setFrameShape(QFrame::NoFrame);
    lv->setMouseTracking(true);

    QPalette listPal = lv->palette();
    const QColor bgColor(QStringLiteral("#F8FBFF"));
    listPal.setColor(QPalette::Window, bgColor);
    listPal.setColor(QPalette::Base, bgColor);
    listPal.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#F0F6FF")));
    listPal.setColor(QPalette::Text, pal.textPrimary);
    listPal.setColor(QPalette::WindowText, pal.textPrimary);
    listPal.setColor(QPalette::Button, bgColor);
    listPal.setColor(QPalette::ButtonText, pal.textPrimary);
    listPal.setColor(QPalette::Highlight, QColor(0, 122, 255, 36));
    listPal.setColor(QPalette::HighlightedText, pal.accent);
    lv->setPalette(listPal);
    if (lv->viewport()) {
        lv->viewport()->setPalette(listPal);
        lv->viewport()->setAutoFillBackground(true);
    }

    lv->setStyleSheet(QStringLiteral(
      "QListView { background-color: #F8FBFF; color: #0D1829; outline: 0; "
      "border: none; padding: 4px; font-family: 'Microsoft YaHei UI', 'Segoe UI'; "
      "font-size: 12.5px; }"
      "QListView::item { min-height: 28px; padding: 2px 10px; border-radius: 6px; "
      "color: #0D1829; background-color: transparent; }"
      "QListView::item:hover { background-color: rgba(0, 122, 255, 22); color: #007AFF; }"
      "QListView::item:selected { background-color: rgba(0, 122, 255, 36); "
      "color: #007AFF; font-weight: 600; }"));

    combo->setView(lv);

    if (QWidget* popup = lv->window()) {
        if (popup != combo->window()) {
            popup->setPalette(listPal);
            popup->setAutoFillBackground(true);
            popup->setStyleSheet(QStringLiteral(
              "background-color: #F8FBFF; border: 1px solid rgba(15, 45, 95, 40);"));
        }
    }
}

void prepareMenuForPopup(QMenu* menu)
{
    if (!menu) {
        return;
    }
    menu->setAutoFillBackground(true);
    QPalette mPal = menu->palette();
    mPal.setColor(QPalette::Window, QColor(0xF7, 0xFA, 0xFF));
    mPal.setColor(QPalette::Base, QColor(0xF7, 0xFA, 0xFF));
    mPal.setColor(QPalette::WindowText, QColor(0x0D, 0x18, 0x29));
    mPal.setColor(QPalette::Text, QColor(0x0D, 0x18, 0x29));
    menu->setPalette(mPal);

#ifdef Q_OS_WIN
    if (menu->winId()) {
        const HWND hwnd = reinterpret_cast<HWND>(menu->winId());
        const DWORD cornerPref = 2; // DWMWCP_ROUND
        DwmSetWindowAttribute(hwnd, 33, &cornerPref, sizeof(cornerPref));
    }
#endif
}

QString menuStyleSheet(const Palette& pal)
{
    // 非分层 QMenu 使用不透明浅蓝白底色，彻底避免 Win11 SaveBits 首帧变纯黑矩形
    const QString bg =
      pal.dark ? QStringLiteral("#182234") : QStringLiteral("#F7FAFF");
    const QString border = QStringLiteral("#C9DDF4");
    const QString text = pal.textPrimary.name();
    const QString disabledText = pal.textSecondary.name();
    const QString selBg = pal.accentSoft.name(QColor::HexArgb);
    const QString selText = pal.accent.name();
    const QString sep = pal.divider.name(QColor::HexArgb);
    const int radius = 6;

    return QStringLiteral(
             "QMenu {"
             "  background-color: %1;"
             "  border: 1px solid %2;"
             "  border-radius: %8px;"
             "  padding: 5px;"
             "  color: %3;"
             "  font-family: 'Microsoft YaHei UI', 'Segoe UI', sans-serif;"
             "  font-size: 13px;"
             "}"
             "QMenu::item {"
             "  background-color: transparent;"
             "  color: %3;"
             "  padding: 6px 22px 6px 28px;"
             "  border-radius: 6px;"
             "  margin: 1px 0;"
             "}"
             "QMenu::item:selected {"
             "  background-color: %4;"
             "  color: %5;"
             "}"
             "QMenu::item:disabled {"
             "  color: %6;"
             "}"
             "QMenu::separator {"
             "  height: 1px;"
             "  background: %7;"
             "  margin: 4px 8px;"
             "}"
             "QMenu::indicator {"
             "  width: 14px;"
             "  height: 14px;"
             "  margin-left: 6px;"
             "}")
      .arg(bg, border, text, selBg, selText, disabledText, sep)
      .arg(radius);
}

} // namespace LiquidGlass
