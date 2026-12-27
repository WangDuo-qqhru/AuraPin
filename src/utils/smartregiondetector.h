// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QImage>
#include <QPixmap>
#include <QPoint>
#include <QRect>
#include <QVector>

class SmartRegionDetector
{
public:
    SmartRegionDetector();
    ~SmartRegionDetector();

    // Must be called BEFORE CaptureWidget::show() so desktop windows are not occluded
    void captureDesktopWindows();

    // Provide screenshot image and CaptureWidget's global logical top-left
    void setScreenshot(const QPixmap& pixmap, const QPoint& widgetGlobalTopLeft);
    void setScreenshotImage(const QImage& rgb32Image,
                            qreal dpr,
                            const QPoint& widgetGlobalTopLeft);

    // Detect candidate regions at widget-local logical position (ordered smallest -> largest)
    // Pure in-memory hit-test when forceVisualOnly == false.
    QVector<QRect> detectRegionsAt(const QPoint& logicalPos,
                                   bool forceVisualOnly = false);

    // Engine B (pure visual detection on RGB32/arbitrary QImage, image pixel coordinates)
    static QRect detectVisualRegionAt(const QImage& image, const QPoint& imgPos);
    static QRect detectContentViewport(const QImage& image,
                                       const QRect& winImgRect);
    static QRect shrinkRectToContent(const QImage& image, const QRect& imgRect);
    static QRect expandRectToBorder(const QImage& image, const QRect& imgRect);

    // 供单元测试注入模拟桌面窗口与子控件区域
    void setTestWindowRegions(const QRect& winLogicalRect,
                              const QVector<QRect>& controlLogicalRects);

    qreal devicePixelRatio() const { return m_dpr; }

private:
    struct WindowInfo
    {
        quintptr hwnd = 0;
        QRect physicalRect;
        QRect logicalRect; // widget-local logical rect
        QVector<QRect> cachedPhysicalControls;
        QVector<QRect> cachedLogicalControls;
    };

    struct MonitorMapping
    {
        QRect physicalRect;
        QRect logicalRect;
        qreal dpr = 1.0;
    };

    QPoint logicalToPhysical(const QPoint& widgetLogicalPos) const;
    QRect physicalToLogical(const QRect& physicalRect) const;
    void refreshMonitorMappings();
    void cacheWindowControls(WindowInfo& win,
                             void* cacheReq,
                             void* trueCond,
                             qint64 deadlineMs,
                             int maxNodes,
                             int maxDepth);

    QVector<MonitorMapping> m_monitors;
    QVector<WindowInfo> m_windows;
    QImage m_image;
    QPoint m_widgetTopLeft;
    qreal m_dpr{ 1.0 };

    void* m_uia{ nullptr };
    bool m_comInitialized{ false };
};
