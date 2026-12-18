// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QColor>
#include <QPixmap>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QString>
#include <functional>

class QWidget;

class ClipboardPinManager
{
public:
    using ImagePinFactory =
      std::function<QWidget*(const QPixmap& pixmap, const QRect& geometry)>;

    static bool tryParseColorString(const QString& raw, QColor& outColor);
    static QString formatFileSize(qint64 bytes);

    static void setWindowClickThrough(QWidget* widget, bool enabled);
    static bool isWindowClickThrough(const QWidget* widget);

    static void toggleAlwaysOnTop(QWidget* widget);
    static bool isAlwaysOnTop(const QWidget* widget);

    static QPoint clampWindowPosToCurrentScreen(const QSize& winSize);
    static QRect fitImageGeometryToCurrentScreen(const QSize& logicalSize);

    static QWidget* createPinFromClipboard(
      const ImagePinFactory& imagePinFactory = nullptr);
};
