// SPDX-License-Identifier: GPL-3.0-or-later

#include "clipboardpinmanager.h"
#include "colorpinwidget.h"
#include "filepinwidget.h"
#include "textpinwidget.h"

#include <QApplication>
#include <QClipboard>
#include <QCursor>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QMimeData>
#include <QRegularExpression>
#include <QScreen>
#include <QUrl>
#include <QWidget>
#include <algorithm>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

bool ClipboardPinManager::tryParseColorString(const QString& raw,
                                                QColor& outColor)
{
    const QString s = raw.trimmed();
    if (s.isEmpty() || s.contains('\n') || s.length() > 64) {
        return false;
    }

    // 1. #RGB, #RRGGBB, #AARRGGBB
    static const QRegularExpression hexRe(
      QStringLiteral("^#([0-9a-fA-F]{3}|[0-9a-fA-F]{6}|[0-9a-fA-F]{8})$"));
    if (hexRe.match(s).hasMatch()) {
        QColor c(s);
        if (c.isValid()) {
            outColor = c;
            return true;
        }
    }

    // 2. 0xRRGGBB
    static const QRegularExpression hex0xRe(
      QStringLiteral("^0x([0-9a-fA-F]{6})$"),
      QRegularExpression::CaseInsensitiveOption);
    auto m0x = hex0xRe.match(s);
    if (m0x.hasMatch()) {
        QColor c(QStringLiteral("#") + m0x.captured(1));
        if (c.isValid()) {
            outColor = c;
            return true;
        }
    }

    // 3. rgb(r, g, b) / rgba(r, g, b, a)
    static const QRegularExpression rgbRe(
      QStringLiteral(
        "^rgba?\\(\\s*(\\d{1,3})\\s*,\\s*(\\d{1,3})\\s*,\\s*(\\d{1,3})"
        "(?:\\s*,\\s*([0-9]*\\.?[0-9]+))?\\s*\\)$"),
      QRegularExpression::CaseInsensitiveOption);
    auto mRgb = rgbRe.match(s);
    if (mRgb.hasMatch()) {
        const int r = mRgb.captured(1).toInt();
        const int g = mRgb.captured(2).toInt();
        const int b = mRgb.captured(3).toInt();
        if (r <= 255 && g <= 255 && b <= 255) {
            int alpha = 255;
            if (!mRgb.captured(4).isEmpty()) {
                double aVal = mRgb.captured(4).toDouble();
                if (aVal <= 1.0) {
                    alpha = qBound(0, qRound(aVal * 255.0), 255);
                } else if (aVal <= 255.0) {
                    alpha = qBound(0, qRound(aVal), 255);
                } else {
                    return false;
                }
            }
            outColor = QColor(r, g, b, alpha);
            return true;
        }
        return false;
    }

    // 4. hsl(h, s%, l%) / hsla(...)
    static const QRegularExpression hslRe(
      QStringLiteral(
        "^hsla?\\(\\s*(\\d{1,3})\\s*,\\s*(\\d{1,3})%?\\s*,\\s*(\\d{1,3})%?"
        "(?:\\s*,\\s*([0-9]*\\.?[0-9]+))?\\s*\\)$"),
      QRegularExpression::CaseInsensitiveOption);
    auto mHsl = hslRe.match(s);
    if (mHsl.hasMatch()) {
        const int h = mHsl.captured(1).toInt();
        const int sat = mHsl.captured(2).toInt();
        const int lgt = mHsl.captured(3).toInt();
        if (h <= 360 && sat <= 100 && lgt <= 100) {
            int alpha = 255;
            if (!mHsl.captured(4).isEmpty()) {
                double aVal = mHsl.captured(4).toDouble();
                if (aVal <= 1.0) {
                    alpha = qBound(0, qRound(aVal * 255.0), 255);
                } else {
                    return false;
                }
            }
            outColor = QColor::fromHsl(h % 360,
                                       qRound(sat * 255.0 / 100.0),
                                       qRound(lgt * 255.0 / 100.0),
                                       alpha);
            return outColor.isValid();
        }
        return false;
    }

    // 5. hsv(h, s%, v%)
    static const QRegularExpression hsvRe(
      QStringLiteral(
        "^hsv\\(\\s*(\\d{1,3})\\s*,\\s*(\\d{1,3})%?\\s*,\\s*(\\d{1,3})%?\\s*\\)$"),
      QRegularExpression::CaseInsensitiveOption);
    auto mHsv = hsvRe.match(s);
    if (mHsv.hasMatch()) {
        const int h = mHsv.captured(1).toInt();
        const int sat = mHsv.captured(2).toInt();
        const int val = mHsv.captured(3).toInt();
        if (h <= 360 && sat <= 100 && val <= 100) {
            outColor = QColor::fromHsv(h % 360,
                                       qRound(sat * 255.0 / 100.0),
                                       qRound(val * 255.0 / 100.0));
            return outColor.isValid();
        }
        return false;
    }

    return false;
}

QString ClipboardPinManager::formatFileSize(qint64 bytes)
{
    if (bytes < 0) {
        return QStringLiteral("0 B");
    }
    if (bytes < 1024) {
        return QStringLiteral("%1 B").arg(bytes);
    }
    constexpr double kKB = 1024.0;
    constexpr double kMB = 1024.0 * 1024.0;
    constexpr double kGB = 1024.0 * 1024.0 * 1024.0;
    if (bytes < 1024LL * 1024LL) {
        return QStringLiteral("%1 KB").arg(bytes / kKB, 0, 'f', 2);
    }
    if (bytes < 1024LL * 1024LL * 1024LL) {
        return QStringLiteral("%1 MB").arg(bytes / kMB, 0, 'f', 2);
    }
    return QStringLiteral("%1 GB").arg(bytes / kGB, 0, 'f', 2);
}

void ClipboardPinManager::setWindowClickThrough(QWidget* widget, bool enabled)
{
    if (!widget) {
        return;
    }
    widget->setProperty("clickThrough", enabled);
#ifdef Q_OS_WIN
    HWND hwnd = reinterpret_cast<HWND>(widget->winId());
    if (hwnd) {
        LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        if (enabled) {
            exStyle |= (WS_EX_TRANSPARENT | WS_EX_LAYERED);
        } else {
            exStyle &= ~WS_EX_TRANSPARENT;
        }
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, exStyle);
    }
#else
    widget->setWindowFlag(Qt::WindowTransparentForInput, enabled);
    widget->show();
#endif
    if (enabled) {
        if (widget->windowOpacity() > 0.65) {
            widget->setWindowOpacity(0.65);
        }
    } else {
        widget->setWindowOpacity(1.0);
    }
}

bool ClipboardPinManager::isWindowClickThrough(const QWidget* widget)
{
    return widget && widget->property("clickThrough").toBool();
}

void ClipboardPinManager::toggleAlwaysOnTop(QWidget* widget)
{
    if (!widget) {
        return;
    }
    const bool currentlyOnTop = isAlwaysOnTop(widget);
#ifdef Q_OS_WIN
    HWND hwnd = reinterpret_cast<HWND>(widget->winId());
    if (hwnd) {
        SetWindowPos(hwnd,
                     currentlyOnTop ? HWND_NOTOPMOST : HWND_TOPMOST,
                     0,
                     0,
                     0,
                     0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
#endif
    widget->setWindowFlag(Qt::WindowStaysOnTopHint, !currentlyOnTop);
    widget->show();
}

bool ClipboardPinManager::isAlwaysOnTop(const QWidget* widget)
{
    return widget && (widget->windowFlags() & Qt::WindowStaysOnTopHint);
}

QPoint ClipboardPinManager::clampWindowPosToCurrentScreen(const QSize& winSize)
{
    const QPoint cursor = QCursor::pos();
    QScreen* screen = QGuiApplication::screenAt(cursor);
    if (!screen) {
        screen = QGuiApplication::primaryScreen();
    }
    if (!screen) {
        return cursor;
    }
    const QRect avail = screen->availableGeometry();
    int x = cursor.x() - winSize.width() / 2;
    int y = cursor.y() - winSize.height() / 2;
    x = qBound(avail.left() + 8,
               x,
               std::max(avail.left() + 8, avail.right() - winSize.width() - 8));
    y = qBound(avail.top() + 8,
               y,
               std::max(avail.top() + 8, avail.bottom() - winSize.height() - 8));
    return { x, y };
}

QRect ClipboardPinManager::fitImageGeometryToCurrentScreen(
  const QSize& logicalSize)
{
    const QPoint cursor = QCursor::pos();
    QScreen* screen = QGuiApplication::screenAt(cursor);
    if (!screen) {
        screen = QGuiApplication::primaryScreen();
    }
    if (!screen) {
        return { QPoint(100, 100), logicalSize };
    }
    const QRect avail = screen->availableGeometry();
    const int maxW = std::max(120, qRound(avail.width() * 0.7));
    const int maxH = std::max(120, qRound(avail.height() * 0.7));
    QSize fitted = logicalSize;
    if (fitted.width() > maxW || fitted.height() > maxH) {
        fitted.scale(maxW, maxH, Qt::KeepAspectRatio);
    }
    const QPoint topLeft = clampWindowPosToCurrentScreen(fitted);
    return QRect(topLeft, fitted);
}

QWidget* ClipboardPinManager::createPinFromClipboard(
  const ImagePinFactory& imagePinFactory)
{
    const QClipboard* clipboard = QApplication::clipboard();
    if (!clipboard) {
        return nullptr;
    }
    const QMimeData* mime = clipboard->mimeData();
    if (!mime) {
        return nullptr;
    }

    // 1. Image priority
    if (mime->hasImage()) {
        QPixmap pix = clipboard->pixmap();
        if (pix.isNull()) {
            const QImage img = qvariant_cast<QImage>(mime->imageData());
            if (!img.isNull()) {
                pix = QPixmap::fromImage(img);
            }
        }
        if (!pix.isNull() && imagePinFactory) {
            QScreen* scr = QGuiApplication::screenAt(QCursor::pos());
            if (!scr) {
                scr = QGuiApplication::primaryScreen();
            }
            const qreal scrDpr = scr ? scr->devicePixelRatio() : 1.0;
            if (pix.devicePixelRatio() <= 1.0 && scrDpr > 1.0) {
                // Keep crisp pixel ratio handling consistent with PinWidget
            }
            const QSize logicalSize(
              std::max(1, qRound(pix.width() / pix.devicePixelRatio())),
              std::max(1, qRound(pix.height() / pix.devicePixelRatio())));
            const QRect geom = fitImageGeometryToCurrentScreen(logicalSize);
            // Convert geometry to physical coordinates around screen origin so PinWidget positions cleanly
            QRect physGeom = geom;
            if (scr) {
                const QPoint tl = scr->geometry().topLeft();
                physGeom.setX(tl.x() + qRound((geom.x() - tl.x()) * scrDpr));
                physGeom.setY(tl.y() + qRound((geom.y() - tl.y()) * scrDpr));
                physGeom.setWidth(qRound(geom.width() * scrDpr));
                physGeom.setHeight(qRound(geom.height() * scrDpr));
            }
            return imagePinFactory(pix, physGeom);
        }
    }

    // 2. Local files priority
    if (mime->hasUrls()) {
        QStringList localPaths;
        for (const QUrl& url : mime->urls()) {
            if (url.isLocalFile()) {
                const QString lp = url.toLocalFile();
                if (QFileInfo::exists(lp)) {
                    localPaths.append(lp);
                }
            }
        }
        if (!localPaths.isEmpty()) {
            auto* w = new FilePinWidget(localPaths);
            w->move(clampWindowPosToCurrentScreen(w->sizeHint()));
            return w;
        }
    }

    // 3. Color string or Text
    if (mime->hasText()) {
        const QString text = mime->text();
        if (!text.trimmed().isEmpty()) {
            QColor parsedColor;
            if (tryParseColorString(text, parsedColor)) {
                auto* w = new ColorPinWidget(parsedColor);
                w->move(clampWindowPosToCurrentScreen(w->sizeHint()));
                return w;
            }
            auto* w = new TextPinWidget(text);
            w->move(clampWindowPosToCurrentScreen(w->size()));
            return w;
        }
    }

    return nullptr;
}
