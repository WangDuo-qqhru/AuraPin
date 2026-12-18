// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "imagestitcher.h"

#include <QImage>
#include <QRect>
#include <QSize>
#include <QTimer>
#include <QWidget>

class QLabel;
class QPushButton;
class QScrollArea;

namespace LongCaptureInternal {
class FrameOverlay;
class PreviewPanel;
} // namespace LongCaptureInternal

class LongCaptureWidget : public QWidget
{
    Q_OBJECT
public:
    LongCaptureWidget(const QRect& logicalRect,
                      const QRect& physicalRect,
                      QWidget* parent = nullptr);
    ~LongCaptureWidget() override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private slots:
    void onCaptureTick();
    void toggleAutoScroll(bool enabled);
    void onCopyClicked();
    void onSaveClicked();
    void onPinClicked();
    void onOcrClicked();
    void onCancelClicked();

private:
    void setupUi();
    void applyHudExcludeFromCapture();
    void positionWindows();
    void updatePreviewAndStatus();
    void stopAutoScroll(const QString& reasonText);
    QImage grabRegionPhysical();
    void releaseCaptureGdiBuffer();
    void sendWheelScrollTick();

    QRect m_logicalRect;
    QRect m_physicalRect;
    ImageStitcher m_stitcher;

    LongCaptureInternal::FrameOverlay* m_frameOverlay{ nullptr };
    LongCaptureInternal::PreviewPanel* m_previewPanel{ nullptr };

    QTimer m_captureTimer;
    QTimer m_autoScrollTimer;
    bool m_autoScrolling{ false };
    bool m_finishedBottom{ false };
    int m_noChangeStreak{ 0 };
    int m_noMatchStreak{ 0 };

    QLabel* m_statusBadge{ nullptr };
    QPushButton* m_autoScrollBtn{ nullptr };
    QPushButton* m_copyBtn{ nullptr };
    QPushButton* m_saveBtn{ nullptr };
    QPushButton* m_pinBtn{ nullptr };
    QPushButton* m_ocrBtn{ nullptr };
    QPushButton* m_cancelBtn{ nullptr };

    bool m_dragging{ false };
    QPoint m_dragOffset;
    bool m_userPositioned{ false };
    QString m_statusNotice;

    // 复用长截图高频采样的内存 GDI DIB 缓冲（跨锁屏安全：每次临时 GetDC(nullptr)）
    void* m_captureMemDc{ nullptr };
    void* m_captureDib{ nullptr };
    void* m_captureOldObj{ nullptr };
    void* m_captureBits{ nullptr };
    QSize m_captureDibSize;
};
