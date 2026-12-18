// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "magnifierwidget.h"
#include "utils/confighandler.h"
#include "utils/liquidglasstheme.h"
#include "utils/shortcutmatcher.h"

#include <QCursor>
#include <QFont>
#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <algorithm>

MagnifierWidget::MagnifierWidget(const QPixmap& p,
                                 const QColor& c,
                                 bool isSquare,
                                 QWidget* parent)
  : MagnifierWidget(p.toImage().convertToFormat(QImage::Format_RGB32),
                    p.devicePixelRatio() > 0.0 ? p.devicePixelRatio() : 1.0,
                    c,
                    isSquare,
                    parent)
{}

MagnifierWidget::MagnifierWidget(const QImage& rgb32Image,
                                 qreal dpr,
                                 const QColor& c,
                                 bool isSquare,
                                 QWidget* parent)
  : QWidget(parent)
  , m_square(isSquare)
  , m_color(c)
  , m_borderColor(0x2B, 0x7D, 0xE9)
{
    setFixedSize(parent->width(), parent->height());
    setAttribute(Qt::WA_TransparentForMouseEvents);

    ConfigHandler cfg;
    const QString copyColorKey =
      ShortcutMatcher::displayLabel(cfg.shortcut(QStringLiteral("TYPE_COPY_COLOR")));
    const QString coordKey = ShortcutMatcher::displayLabel(
      cfg.shortcut(QStringLiteral("TYPE_TOGGLE_COORD_MODE")));
    m_shortcutHints = {
        QStringLiteral("Shift: 切换颜色格式"),
        QStringLiteral("%1: 复制颜色值").arg(copyColorKey),
        QStringLiteral("%1: 切换全局/相对坐标").arg(coordKey),
    };

    updateScreenshotImage(rgb32Image, dpr);
}

void MagnifierWidget::updateScreenshot(const QPixmap& p)
{
    updateScreenshotImage(
      p.toImage().convertToFormat(QImage::Format_RGB32),
      p.devicePixelRatio() > 0.0 ? p.devicePixelRatio() : 1.0);
}

void MagnifierWidget::updateScreenshotImage(const QImage& rgb32Image, qreal dpr)
{
    m_dpr = dpr > 0.0 ? dpr : 1.0;
    if (rgb32Image.isNull() || rgb32Image.format() == QImage::Format_RGB32) {
        m_screenshotImage = rgb32Image;
    } else {
        m_screenshotImage = rgb32Image.convertToFormat(QImage::Format_RGB32);
    }
}

void MagnifierWidget::setSelectionOrigin(const QPoint& origin)
{
    m_selectionOrigin = origin;
}

void MagnifierWidget::setHasSelection(bool hasSelection)
{
    m_hasSelection = hasSelection;
}

void MagnifierWidget::cycleColorFormat()
{
    int next = (static_cast<int>(m_colorFormat) + 1) % 4;
    m_colorFormat = static_cast<ColorFormat>(next);
    update();
}

void MagnifierWidget::toggleCoordMode()
{
    m_relativeCoords = !m_relativeCoords;
    update();
}

QPoint MagnifierWidget::currentImagePixelPos() const
{
    if (m_screenshotImage.isNull()) {
        return { 0, 0 };
    }
    const QPoint local =
      parentWidget() ? parentWidget()->mapFromGlobal(QCursor::pos()) : m_lastCursorLocal;
    const int px = qBound(0, qRound(local.x() * m_dpr), m_screenshotImage.width() - 1);
    const int py = qBound(0, qRound(local.y() * m_dpr), m_screenshotImage.height() - 1);
    return { px, py };
}

QColor MagnifierWidget::currentPixelColor() const
{
    if (m_screenshotImage.isNull()) {
        return Qt::black;
    }
    const QPoint pt = currentImagePixelPos();
    return QColor(m_screenshotImage.pixel(pt));
}

QString MagnifierWidget::formatColor(const QColor& c) const
{
    switch (m_colorFormat) {
        case ColorFormat::HEX:
            return c.name(QColor::HexRgb).toLower();
        case ColorFormat::RGB:
            return QString("%1, %2, %3").arg(c.red()).arg(c.green()).arg(c.blue());
        case ColorFormat::HSV: {
            int h = std::max(0, c.hsvHue());
            int s = qRound(c.hsvSaturation() * 100.0 / 255.0);
            int v = qRound(c.value() * 100.0 / 255.0);
            return QString("hsv(%1, %2%, %3%)").arg(h).arg(s).arg(v);
        }
        case ColorFormat::HSL: {
            int h = std::max(0, c.hslHue());
            int s = qRound(c.hslSaturation() * 100.0 / 255.0);
            int l = qRound(c.lightness() * 100.0 / 255.0);
            return QString("hsl(%1, %2%, %3%)").arg(h).arg(s).arg(l);
        }
    }
    return c.name(QColor::HexRgb).toLower();
}

QString MagnifierWidget::currentColorString() const
{
    return formatColor(currentPixelColor());
}

QPoint MagnifierWidget::currentCoord() const
{
    const QPoint imgPt = currentImagePixelPos();
    if (m_relativeCoords && m_hasSelection) {
        return { imgPt.x() - qRound(m_selectionOrigin.x() * m_dpr),
                 imgPt.y() - qRound(m_selectionOrigin.y() * m_dpr) };
    }
    return imgPt;
}

void MagnifierWidget::paintOverlay(QPainter& painter,
                                   const QPoint& localCursorPos,
                                   const QSize& canvasSize)
{
    if (m_screenshotImage.isNull()) {
        return;
    }
    m_lastCursorLocal = localCursorPos;
    drawModernCard(painter, localCursorPos, canvasSize);
}

void MagnifierWidget::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    if (!p.isActive() || m_screenshotImage.isNull()) {
        return;
    }
    const QPoint local = mapFromGlobal(QCursor::pos());
    m_lastCursorLocal = local;
    drawModernCard(p, local, size());
}

void MagnifierWidget::drawModernCard(QPainter& painter,
                                     const QPoint& local,
                                     const QSize& canvasSize)
{
    m_lastCursorLocal = local;
    const QPoint imgPt = currentImagePixelPos();
    const QColor pixelColor = QColor(m_screenshotImage.pixel(imgPt));

    int cardX = local.x() + kCursorOffset;
    if (cardX + kCardWidth + 8 > canvasSize.width()) {
        cardX = local.x() - kCursorOffset - kCardWidth;
    }
    cardX =
      qBound(4, cardX, std::max(4, canvasSize.width() - kCardWidth - 4));

    int cardY = local.y() + kCursorOffset;
    if (cardY + kCardHeight + 8 > canvasSize.height()) {
        cardY = local.y() - kCursorOffset - kCardHeight;
    }
    cardY =
      qBound(4, cardY, std::max(4, canvasSize.height() - kCardHeight - 4));

    const QRect cardRect(cardX, cardY, kCardWidth, kCardHeight);
    const QRect gridRect(cardX, cardY, kCardWidth, kGridHeight);
    const QRect infoRect(cardX, cardY + kGridHeight, kCardWidth, kInfoHeight);

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    // Subtle card shadow
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0, 0, 0, 70));
    painter.drawRoundedRect(cardRect.adjusted(-1, 1, 2, 3), 7, 7);

    QPainterPath clipPath;
    clipPath.addRoundedRect(QRectF(cardRect), 6, 6);
    painter.setClipPath(clipPath);

    // 1. Pixel-accurate zoomed grid (nearest neighbor)
    const int halfCols = kCols / 2;
    const int halfRows = kRows / 2;
    for (int r = 0; r < kRows; ++r) {
        int sy = imgPt.y() + (r - halfRows);
        for (int c = 0; c < kCols; ++c) {
            int sx = imgPt.x() + (c - halfCols);
            QColor cellColor(24, 26, 30);
            if (sx >= 0 && sx < m_screenshotImage.width() && sy >= 0 &&
                sy < m_screenshotImage.height()) {
                cellColor = QColor(m_screenshotImage.pixel(sx, sy));
            }
            painter.fillRect(cardX + c * kCellSize,
                             cardY + r * kCellSize,
                             kCellSize,
                             kCellSize,
                             cellColor);
        }
    }

    // Subtle pixel grid lines
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setPen(QColor(180, 185, 195, 65));
    for (int c = 1; c < kCols; ++c) {
        int gx = cardX + c * kCellSize;
        painter.drawLine(gx, cardY, gx, cardY + kGridHeight);
    }
    for (int r = 1; r < kRows; ++r) {
        int gy = cardY + r * kCellSize;
        painter.drawLine(cardX, gy, cardX + kCardWidth, gy);
    }

    // Cyber neon crosshair bands
    const auto magPal = LiquidGlass::currentPalette();
    QColor bandColor = magPal.accent;
    bandColor.setAlpha(85);
    const int cx0 = cardX + halfCols * kCellSize;
    const int cy0 = cardY + halfRows * kCellSize;
    painter.fillRect(cx0, cardY, kCellSize, halfRows * kCellSize, bandColor);
    painter.fillRect(cx0,
                     cy0 + kCellSize,
                     kCellSize,
                     (kRows - halfRows - 1) * kCellSize,
                     bandColor);
    painter.fillRect(cardX, cy0, halfCols * kCellSize, kCellSize, bandColor);
    painter.fillRect(cx0 + kCellSize,
                     cy0,
                     (kCols - halfCols - 1) * kCellSize,
                     kCellSize,
                     bandColor);

    // Center pixel crisp highlight box
    painter.setPen(QPen(magPal.accent, 1));
    painter.drawRect(cx0, cy0, kCellSize - 1, kCellSize - 1);
    painter.setPen(QPen(Qt::white, 1));
    painter.drawRect(cx0 + 1, cy0 + 1, kCellSize - 3, kCellSize - 3);

    // 2. Dark obsidian cyber-glass info panel
    QLinearGradient infoGrad(infoRect.topLeft(), infoRect.bottomLeft());
    infoGrad.setColorAt(0.0, QColor(11, 17, 32, 232));
    infoGrad.setColorAt(1.0, QColor(6, 10, 20, 245));
    painter.fillRect(infoRect, infoGrad);
    painter.setPen(QColor(magPal.accent.red(), magPal.accent.green(), magPal.accent.blue(), 110));
    painter.drawLine(infoRect.topLeft(), infoRect.topRight());

    QFont infoFont = painter.font();
    infoFont.setFamily(QStringLiteral("Microsoft YaHei UI"));
    infoFont.setPointSizeF(9.0);
    painter.setFont(infoFont);

    const QPoint dispCoord = currentCoord();
    const QString coordText =
      (m_relativeCoords && m_hasSelection)
        ? QString("(%1 , %2) [相对]").arg(dispCoord.x()).arg(dispCoord.y())
        : QString("(%1 , %2)").arg(dispCoord.x()).arg(dispCoord.y());
    painter.setPen(QColor(235, 240, 248));
    painter.drawText(QRect(cardX + 6, infoRect.top() + 6, kCardWidth - 12, 18),
                     Qt::AlignCenter,
                     coordText);

    // Color swatch + value centered
    const QString colorText = formatColor(pixelColor);
    QFontMetrics fm(infoFont);
    const int textW = fm.horizontalAdvance(colorText);
    const int swatchSize = 11;
    const int totalW = swatchSize + 6 + textW;
    const int rowX = cardX + std::max(6, (kCardWidth - totalW) / 2);
    const int rowY = infoRect.top() + 26;

    painter.setPen(QPen(Qt::white, 1));
    painter.setBrush(pixelColor);
    painter.drawRect(rowX, rowY + 3, swatchSize, swatchSize);
    painter.setPen(QColor(245, 247, 250));
    painter.drawText(QRect(rowX + swatchSize + 6, rowY, textW + 4, 18),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     colorText);

    // Shortcut hints
    QFont hintFont = infoFont;
    hintFont.setPointSizeF(7.8);
    painter.setFont(hintFont);
    painter.setPen(QColor(185, 192, 204));
    int hy = infoRect.top() + 48;
    for (const QString& h : m_shortcutHints) {
        painter.drawText(QRect(cardX + 6, hy, kCardWidth - 12, 16),
                         Qt::AlignCenter,
                         h);
        hy += 16;
    }

    // Outer specular glass rim
    painter.setClipping(false);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QLinearGradient rimGrad(cardRect.topLeft(), cardRect.bottomLeft());
    rimGrad.setColorAt(0.0, QColor(255, 255, 255, 210));
    rimGrad.setColorAt(0.5, QColor(255, 255, 255, 95));
    rimGrad.setColorAt(1.0, QColor(255, 255, 255, 45));
    painter.setPen(QPen(QBrush(rimGrad), 1));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(QRectF(cardRect).adjusted(0.5, 0.5, -0.5, -0.5), 7, 7);
    painter.restore();
}
