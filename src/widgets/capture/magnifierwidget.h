// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include <QColor>
#include <QImage>
#include <QPixmap>
#include <QPoint>
#include <QStringList>
#include <QWidget>

class MagnifierWidget : public QWidget
{
    Q_OBJECT
public:
    enum class ColorFormat
    {
        HEX = 0,
        RGB,
        HSV,
        HSL
    };

    explicit MagnifierWidget(const QPixmap& p,
                             const QColor& c,
                             bool isSquare,
                             QWidget* parent = nullptr);
    explicit MagnifierWidget(const QImage& rgb32Image,
                             qreal dpr,
                             const QColor& c,
                             bool isSquare,
                             QWidget* parent = nullptr);

    void updateScreenshot(const QPixmap& p);
    void updateScreenshotImage(const QImage& rgb32Image, qreal dpr);
    void setSelectionOrigin(const QPoint& origin);
    void setHasSelection(bool hasSelection);

    void cycleColorFormat();
    void toggleCoordMode();
    void paintOverlay(QPainter& painter,
                      const QPoint& localCursorPos,
                      const QSize& canvasSize);

    QColor currentPixelColor() const;
    QString currentColorString() const;
    QPoint currentCoord() const;

protected:
    void paintEvent(QPaintEvent*) override;

private:
    QPoint currentImagePixelPos() const;
    QString formatColor(const QColor& c) const;
    void drawModernCard(QPainter& painter,
                        const QPoint& localCursorPos,
                        const QSize& canvasSize);

    static constexpr int kCols = 13;
    static constexpr int kRows = 9;
    static constexpr int kCellSize = 12;
    static constexpr int kCardWidth = kCols * kCellSize; // 156
    static constexpr int kGridHeight = kRows * kCellSize; // 108
    static constexpr int kInfoHeight = 104;
    static constexpr int kCardHeight = kGridHeight + kInfoHeight; // 212
    static constexpr int kCursorOffset = 18;

    bool m_square;
    QColor m_color;
    QColor m_borderColor;
    QImage m_screenshotImage;
    qreal m_dpr{ 1.0 };

    ColorFormat m_colorFormat{ ColorFormat::HEX };
    bool m_relativeCoords{ false };
    bool m_hasSelection{ false };
    QPoint m_selectionOrigin{ 0, 0 };
    mutable QPoint m_lastCursorLocal{ 0, 0 };
    QStringList m_shortcutHints;
};
