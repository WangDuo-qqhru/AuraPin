// SPDX-License-Identifier: GPL-3.0-or-later

#include "longcapturewidget.h"

#include "core/flameshotdaemon.h"
#include "utils/confighandler.h"
#include "utils/filenamehandler.h"
#include "utils/globalvalues.h"
#include "utils/liquidglasstheme.h"
#include "utils/screenshotsaver.h"
#include "utils/shortcutmatcher.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QShowEvent>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <algorithm>
#include <cstring>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

void applyExcludeFromCapture(QWidget* w)
{
#ifdef Q_OS_WIN
    if (!w) {
        return;
    }
    HWND hwnd = reinterpret_cast<HWND>(w->winId());
    if (!hwnd) {
        return;
    }
    // WDA_EXCLUDEFROMCAPTURE = 0x00000011 (Windows 10 2004+)
    // 确保边框、预览面板与控制条绝不会被 BitBlt 拍入长截图里
    SetWindowDisplayAffinity(hwnd, 0x00000011);
#else
    Q_UNUSED(w);
#endif
}

QScreen* screenForLogicalRect(const QRect& r)
{
    if (QScreen* s = QGuiApplication::screenAt(r.center())) {
        return s;
    }
    return QGuiApplication::primaryScreen();
}

} // namespace

namespace LongCaptureInternal {

class FrameOverlay : public QWidget
{
public:
    explicit FrameOverlay(const QRect& targetLogicalRect)
      : QWidget(nullptr)
    {
        setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                       Qt::Tool | Qt::WindowTransparentForInput |
                       Qt::WindowDoesNotAcceptFocus);
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setGeometry(targetLogicalRect.adjusted(-4, -4, 4, 4));
    }

    void setAutoScrolling(bool active)
    {
        if (m_autoScrolling != active) {
            m_autoScrolling = active;
            update();
        }
    }

protected:
    void showEvent(QShowEvent* event) override
    {
        QWidget::showEvent(event);
#ifdef Q_OS_WIN
        HWND hwnd = reinterpret_cast<HWND>(winId());
        if (hwnd) {
            LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
            SetWindowLongPtrW(hwnd,
                              GWL_EXSTYLE,
                              ex | WS_EX_TRANSPARENT | WS_EX_LAYERED |
                                WS_EX_NOACTIVATE);
        }
#endif
        applyExcludeFromCapture(this);
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        if (!p.isActive()) {
            return;
        }
        p.setRenderHint(QPainter::Antialiasing, true);
        const auto pal = LiquidGlass::currentPalette();
        const QColor primary =
          m_autoScrolling ? QColor(QStringLiteral("#00FFA3")) : pal.accent;
        const QColor glow =
          m_autoScrolling ? QColor(0, 255, 163, 72) : pal.glowPrimary;

        // 外扩 4px 的区域，内框刚好贴合被抓取区域外缘，永不遮挡目标区
        const QRectF outer = QRectF(rect()).adjusted(2.5, 2.5, -2.5, -2.5);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(glow, 4.0));
        p.drawRect(outer);
        p.setPen(QPen(primary, 1.5, m_autoScrolling ? Qt::SolidLine : Qt::DashLine));
        p.drawRect(outer);

        // 四角 HUD 准星 L 形标记
        const qreal len = 14.0;
        p.setPen(QPen(primary, 2.5, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        const QRectF c = QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5);
        p.drawPolyline(QPolygonF({ QPointF(c.left(), c.top() + len),
                                   c.topLeft(),
                                   QPointF(c.left() + len, c.top()) }));
        p.drawPolyline(QPolygonF({ QPointF(c.right() - len, c.top()),
                                   c.topRight(),
                                   QPointF(c.right(), c.top() + len) }));
        p.drawPolyline(QPolygonF({ QPointF(c.left(), c.bottom() - len),
                                   c.bottomLeft(),
                                   QPointF(c.left() + len, c.bottom()) }));
        p.drawPolyline(QPolygonF({ QPointF(c.right() - len, c.bottom()),
                                   c.bottomRight(),
                                   QPointF(c.right(), c.bottom() - len) }));
    }

private:
    bool m_autoScrolling{ false };
};

class PreviewPanel : public QWidget
{
public:
    explicit PreviewPanel()
      : QWidget(nullptr)
    {
        setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                       Qt::Tool | Qt::WindowDoesNotAcceptFocus);
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);

        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(10, 10, 10, 10);
        root->setSpacing(6);

        m_header = new QLabel(QStringLiteral("LIVE // 拼接预览"), this);
        m_header->setAlignment(Qt::AlignCenter);
        root->addWidget(m_header);

        m_scroll = new QScrollArea(this);
        m_scroll->setWidgetResizable(true);
        m_scroll->setFrameShape(QFrame::NoFrame);
        m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

        m_imgLabel = new QLabel(this);
        m_imgLabel->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
        m_scroll->setWidget(m_imgLabel);
        root->addWidget(m_scroll, 1);

        applyStyle();
    }

    void setPreviewImage(const QImage& stitched)
    {
        if (stitched.isNull()) {
            return;
        }
        const int targetW = std::max(80, width() - 28);
        if (m_lastStitchedSize == stitched.size() && m_lastTargetWidth == targetW) {
            return;
        }
        m_lastStitchedSize = stitched.size();
        m_lastTargetWidth = targetW;

        QImage scaled = stitched.scaledToWidth(targetW, Qt::FastTransformation);
        m_imgLabel->setPixmap(QPixmap::fromImage(scaled));
        m_imgLabel->setFixedSize(scaled.size());
        QScrollBar* sb = m_scroll->verticalScrollBar();
        if (sb) {
            sb->setValue(sb->maximum());
        }
    }

    void applyStyle()
    {
        const auto pal = LiquidGlass::currentPalette();
        if (isVisible()) {
            LiquidGlass::applyWin11Backdrop(this, pal.dark, true);
        }
        m_header->setStyleSheet(
          QStringLiteral("color: %1; font-family: 'Consolas', 'Microsoft YaHei UI'; "
                         "font-size: 11px; font-weight: 700; letter-spacing: 0.6px; "
                         "background: transparent;")
            .arg(pal.accent.name()));
        m_scroll->setStyleSheet(
          QStringLiteral(
            "QScrollArea { background: rgba(0, 0, 0, 48); "
            "border: 1px solid %1; border-radius: 6px; }"
            "QScrollBar:vertical { width: 5px; background: transparent; }"
            "QScrollBar::handle:vertical { background: %2; border-radius: 2px; min-height: 24px; }"
            "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }")
            .arg(pal.cardBorder.name(QColor::HexArgb),
                 pal.accent.name()));
    }

protected:
    void showEvent(QShowEvent* event) override
    {
        QWidget::showEvent(event);
        applyStyle();
        applyExcludeFromCapture(this);
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        if (!p.isActive()) {
            return;
        }
        LiquidGlass::paintGlassWindowShell(
          p, QRectF(rect()), 12.0, LiquidGlass::currentPalette());
    }

private:
    QLabel* m_header{ nullptr };
    QScrollArea* m_scroll{ nullptr };
    QLabel* m_imgLabel{ nullptr };
    QSize m_lastStitchedSize;
    int m_lastTargetWidth{ 0 };
};

} // namespace LongCaptureInternal

LongCaptureWidget::LongCaptureWidget(const QRect& logicalRect,
                                     const QRect& physicalRect,
                                     QWidget* parent)
  : QWidget(parent)
  , m_logicalRect(logicalRect)
  , m_physicalRect(physicalRect)
  , m_stitcher(20000)
{
    setWindowIcon(QIcon(GlobalValues::iconPath()));
    setWindowTitle(QStringLiteral("AuraPin - 滚动长截图"));
    setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                   Qt::Tool);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose);

    m_frameOverlay = new LongCaptureInternal::FrameOverlay(m_logicalRect);
    m_previewPanel = new LongCaptureInternal::PreviewPanel();

    setupUi();
    positionWindows();

    m_captureTimer.setInterval(110);
    connect(&m_captureTimer,
            &QTimer::timeout,
            this,
            &LongCaptureWidget::onCaptureTick);

    m_autoScrollTimer.setInterval(260);
    connect(&m_autoScrollTimer, &QTimer::timeout, this, [this]() {
        if (!m_autoScrolling) {
            return;
        }
        onCaptureTick();
        if (m_autoScrolling && !m_finishedBottom) {
            sendWheelScrollTick();
        }
    });
}

LongCaptureWidget::~LongCaptureWidget()
{
    m_captureTimer.stop();
    m_autoScrollTimer.stop();
    releaseCaptureGdiBuffer();
    delete m_frameOverlay;
    m_frameOverlay = nullptr;
    delete m_previewPanel;
    m_previewPanel = nullptr;
}

void LongCaptureWidget::setupUi()
{
    const auto pal = LiquidGlass::currentPalette();

    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(12, 8, 12, 8);
    lay->setSpacing(8);

    m_statusBadge = new QLabel(QStringLiteral("LONG // 初始化..."), this);
    m_statusBadge->setMinimumWidth(148);
    m_statusBadge->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);

    m_autoScrollBtn = new QPushButton(QStringLiteral("自动滚动"), this);
    m_autoScrollBtn->setCheckable(true);
    m_autoScrollBtn->setCursor(Qt::PointingHandCursor);
    const QString scrollHk = ShortcutMatcher::displayLabel(
      ConfigHandler().shortcut(QStringLiteral("TYPE_LONG_AUTO_SCROLL")));
    m_autoScrollBtn->setToolTip(
      QStringLiteral("自动向下发送滚轮信号 (%1)").arg(scrollHk));
    connect(m_autoScrollBtn,
            &QPushButton::toggled,
            this,
            &LongCaptureWidget::toggleAutoScroll);

    m_copyBtn = new QPushButton(QStringLiteral("复制"), this);
    m_copyBtn->setCursor(Qt::PointingHandCursor);
    m_copyBtn->setToolTip(QStringLiteral("复制到剪贴板 (Enter)"));
    connect(m_copyBtn, &QPushButton::clicked, this, &LongCaptureWidget::onCopyClicked);

    m_saveBtn = new QPushButton(QStringLiteral("保存"), this);
    m_saveBtn->setCursor(Qt::PointingHandCursor);
    connect(m_saveBtn, &QPushButton::clicked, this, &LongCaptureWidget::onSaveClicked);

    m_pinBtn = new QPushButton(QStringLiteral("贴图"), this);
    m_pinBtn->setCursor(Qt::PointingHandCursor);
    connect(m_pinBtn, &QPushButton::clicked, this, &LongCaptureWidget::onPinClicked);

    m_ocrBtn = new QPushButton(QStringLiteral("OCR"), this);
    m_ocrBtn->setCursor(Qt::PointingHandCursor);
    connect(m_ocrBtn, &QPushButton::clicked, this, &LongCaptureWidget::onOcrClicked);

    m_cancelBtn = new QPushButton(QStringLiteral("取消"), this);
    m_cancelBtn->setCursor(Qt::PointingHandCursor);
    m_cancelBtn->setToolTip(QStringLiteral("关闭并放弃本次长截图 (Esc)"));
    connect(
      m_cancelBtn, &QPushButton::clicked, this, &LongCaptureWidget::onCancelClicked);

    lay->addWidget(m_statusBadge);
    lay->addWidget(m_autoScrollBtn);
    lay->addWidget(m_copyBtn);
    lay->addWidget(m_saveBtn);
    lay->addWidget(m_pinBtn);
    lay->addWidget(m_ocrBtn);
    lay->addWidget(m_cancelBtn);

    setStyleSheet(
      QStringLiteral(
        "QLabel { color: %1; font-family: 'Consolas', 'Microsoft YaHei UI'; "
        "font-size: 12px; font-weight: 700; background: transparent; }"
        "QPushButton { color: %1; background-color: %2; border: 1px solid %3; "
        "border-radius: 7px; padding: 5px 11px; font-family: 'Microsoft YaHei UI'; "
        "font-size: 12px; font-weight: 600; }"
        "QPushButton:hover { background-color: %4; border-color: %5; }"
        "QPushButton:checked { background-color: %6; border-color: %5; color: %5; }"
        "QPushButton:pressed { background-color: %7; }")
        .arg(pal.textPrimary.name(),
             pal.cardBg.name(QColor::HexArgb),
             pal.cardBorder.name(QColor::HexArgb),
             pal.hoverBg.name(QColor::HexArgb),
             pal.accent.name(),
             pal.accentSoft.name(QColor::HexArgb),
             pal.pressedBg.name(QColor::HexArgb)));

    m_copyBtn->setStyleSheet(
      QStringLiteral(
        "QPushButton { color: #041019; background-color: %1; "
        "border: 1px solid %1; border-radius: 7px; padding: 5px 13px; "
        "font-family: 'Microsoft YaHei UI'; font-size: 12px; font-weight: 700; }"
        "QPushButton:hover { background-color: %2; }")
        .arg(pal.accent.name(), pal.accentHover.name()));

    adjustSize();
}

void LongCaptureWidget::positionWindows()
{
    QScreen* scr = screenForLogicalRect(m_logicalRect);
    const QRect bounds = scr ? scr->availableGeometry() : QRect(0, 0, 1920, 1080);

    // 预览窗贴选区右侧 +10px，若右边空间不足则翻到左侧
    if (m_previewPanel) {
        const int pw = 172;
        const int ph = std::clamp(m_logicalRect.height(), 220, 640);
        m_previewPanel->resize(pw, ph);
        int px = m_logicalRect.right() + 10;
        if (px + pw > bounds.right() - 8) {
            px = m_logicalRect.left() - pw - 10;
        }
        px = std::clamp(px, bounds.left() + 8, std::max(bounds.left() + 8, bounds.right() - pw - 8));
        int py = std::clamp(m_logicalRect.top(),
                            bounds.top() + 8,
                            std::max(bounds.top() + 8, bounds.bottom() - ph - 8));
        m_previewPanel->move(px, py);
    }

    if (!m_userPositioned) {
        adjustSize();
        const int bw = width();
        const int bh = height();
        int bx = m_logicalRect.left() + (m_logicalRect.width() - bw) / 2;
        bx = std::clamp(bx, bounds.left() + 8, std::max(bounds.left() + 8, bounds.right() - bw - 8));
        int by = m_logicalRect.bottom() + 10;
        if (by + bh > bounds.bottom() - 8) {
            const int aboveY = m_logicalRect.top() - bh - 10;
            if (aboveY >= bounds.top() + 8) {
                by = aboveY;
            } else {
                by = bounds.bottom() - bh - 12;
            }
        }
        move(bx, by);
    }
}

void LongCaptureWidget::applyHudExcludeFromCapture()
{
    applyExcludeFromCapture(this);
    applyExcludeFromCapture(m_frameOverlay);
    applyExcludeFromCapture(m_previewPanel);
}

void LongCaptureWidget::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    LiquidGlass::applyWin11Backdrop(this, LiquidGlass::isDarkTheme(), true);
    if (m_frameOverlay) {
        m_frameOverlay->show();
    }
    if (m_previewPanel) {
        m_previewPanel->show();
    }
    applyHudExcludeFromCapture();

    // 延迟 130ms 后抓首帧并开启持续监测，确保截图全屏遮罩已彻底淡出桌面
    QPointer<LongCaptureWidget> guard(this);
    QTimer::singleShot(130, this, [guard]() {
        if (!guard) {
            return;
        }
        guard->onCaptureTick();
        guard->m_captureTimer.start();
    });
}

void LongCaptureWidget::closeEvent(QCloseEvent* event)
{
    m_captureTimer.stop();
    m_autoScrollTimer.stop();
    releaseCaptureGdiBuffer();
    if (m_frameOverlay) {
        m_frameOverlay->hide();
    }
    if (m_previewPanel) {
        m_previewPanel->hide();
    }
    QWidget::closeEvent(event);
}

void LongCaptureWidget::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    if (!p.isActive()) {
        return;
    }
    LiquidGlass::paintGlassWindowShell(
      p, QRectF(rect()), 12.0, LiquidGlass::currentPalette());
}

void LongCaptureWidget::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        onCancelClicked();
        return;
    }
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        onCopyClicked();
        return;
    }
    if (ShortcutMatcher::matches(
          event,
          ConfigHandler().shortcut(QStringLiteral("TYPE_LONG_AUTO_SCROLL")))) {
        m_autoScrollBtn->toggle();
        return;
    }
    QWidget::keyPressEvent(event);
}

void LongCaptureWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = true;
        m_dragOffset = event->globalPosition().toPoint() - frameGeometry().topLeft();
    }
    QWidget::mousePressEvent(event);
}

void LongCaptureWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (m_dragging) {
        m_userPositioned = true;
        move(event->globalPosition().toPoint() - m_dragOffset);
    }
    QWidget::mouseMoveEvent(event);
}

void LongCaptureWidget::mouseReleaseEvent(QMouseEvent* event)
{
    m_dragging = false;
    QWidget::mouseReleaseEvent(event);
}

void LongCaptureWidget::releaseCaptureGdiBuffer()
{
#ifdef Q_OS_WIN
    if (m_captureMemDc && m_captureOldObj) {
        SelectObject(static_cast<HDC>(m_captureMemDc),
                     static_cast<HGDIOBJ>(m_captureOldObj));
        m_captureOldObj = nullptr;
    }
    if (m_captureDib) {
        DeleteObject(static_cast<HBITMAP>(m_captureDib));
        m_captureDib = nullptr;
    }
    if (m_captureMemDc) {
        DeleteDC(static_cast<HDC>(m_captureMemDc));
        m_captureMemDc = nullptr;
    }
    m_captureBits = nullptr;
    m_captureDibSize = QSize();
#endif
}

QImage LongCaptureWidget::grabRegionPhysical()
{
#ifdef Q_OS_WIN
    const int w = m_physicalRect.width();
    const int h = m_physicalRect.height();
    if (w <= 0 || h <= 0) {
        return {};
    }

    HDC screenDc = GetDC(nullptr);
    if (!screenDc) {
        return {};
    }

    if (m_captureDibSize != QSize(w, h) || !m_captureMemDc || !m_captureDib ||
        !m_captureBits) {
        releaseCaptureGdiBuffer();

        HDC memDc = CreateCompatibleDC(screenDc);
        if (!memDc) {
            ReleaseDC(nullptr, screenDc);
            return {};
        }

        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = -h; // top-down DIB
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        void* bits = nullptr;
        HBITMAP dib =
          CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!dib || !bits) {
            if (dib) {
                DeleteObject(dib);
            }
            DeleteDC(memDc);
            ReleaseDC(nullptr, screenDc);
            return {};
        }

        m_captureOldObj = SelectObject(memDc, dib);
        m_captureMemDc = memDc;
        m_captureDib = dib;
        m_captureBits = bits;
        m_captureDibSize = QSize(w, h);
    }

    const BOOL ok = BitBlt(static_cast<HDC>(m_captureMemDc),
                           0,
                           0,
                           w,
                           h,
                           screenDc,
                           m_physicalRect.left(),
                           m_physicalRect.top(),
                           SRCCOPY | CAPTUREBLT);
    ReleaseDC(nullptr, screenDc);

    if (!ok) {
        releaseCaptureGdiBuffer();
        return {};
    }

    QImage out(w, h, QImage::Format_RGB32);
    if (!out.isNull()) {
        std::memcpy(out.bits(), m_captureBits, static_cast<size_t>(w) * h * 4);
    }
    return out;
#else
    return {};
#endif
}

void LongCaptureWidget::sendWheelScrollTick()
{
#ifdef Q_OS_WIN
    const int cx = m_physicalRect.center().x();
    const int cy = m_physicalRect.center().y();
    // 只有当前鼠标没有放在悬浮控制条或预览面板上时，才自动定位滚动，避免抢鼠标
    const QPoint cursorLogical = QCursor::pos();
    if (frameGeometry().contains(cursorLogical) ||
        (m_previewPanel && m_previewPanel->frameGeometry().contains(cursorLogical))) {
        return;
    }

    SetCursorPos(cx, cy);
    INPUT inp{};
    inp.type = INPUT_MOUSE;
    inp.mi.dwFlags = MOUSEEVENTF_WHEEL;
    inp.mi.mouseData = static_cast<DWORD>(-3 * WHEEL_DELTA);
    SendInput(1, &inp, sizeof(INPUT));
#endif
}

void LongCaptureWidget::onCaptureTick()
{
    const QImage frame = grabRegionPhysical();
    if (frame.isNull()) {
        return;
    }
    const StitchResult r = m_stitcher.appendFrame(frame);
    switch (r.status) {
        case StitchResult::Status::Initialized:
            m_noChangeStreak = 0;
            m_noMatchStreak = 0;
            m_statusNotice.clear();
            updatePreviewAndStatus();
            break;
        case StitchResult::Status::Appended:
            m_noChangeStreak = 0;
            m_noMatchStreak = 0;
            m_statusNotice.clear();
            updatePreviewAndStatus();
            break;
        case StitchResult::Status::NoChange:
            if (m_autoScrolling) {
                ++m_noChangeStreak;
                if (m_noChangeStreak >= 5) {
                    m_finishedBottom = true;
                    stopAutoScroll(QStringLiteral("已到达底部"));
                }
            }
            break;
        case StitchResult::Status::MaxHeightReached:
            m_finishedBottom = true;
            updatePreviewAndStatus();
            stopAutoScroll(QStringLiteral("已达最大高度"));
            break;
        case StitchResult::Status::NoMatch:
            ++m_noMatchStreak;
            if (m_noMatchStreak >= 8 && m_autoScrolling) {
                stopAutoScroll(QStringLiteral("滚动过快已暂停"));
            }
            break;
        case StitchResult::Status::Invalid:
            break;
    }
}

void LongCaptureWidget::updatePreviewAndStatus()
{
    const QImage& stitched = m_stitcher.result();
    if (stitched.isNull()) {
        return;
    }
    QString text = QStringLiteral("%1×%2 · %3帧")
                     .arg(stitched.width())
                     .arg(stitched.height())
                     .arg(m_stitcher.frameCount());
    if (!m_statusNotice.isEmpty()) {
        text += QStringLiteral(" · ") + m_statusNotice;
    }
    m_statusBadge->setText(text);
    adjustSize();
    if (m_previewPanel) {
        m_previewPanel->setPreviewImage(stitched);
    }
}

void LongCaptureWidget::toggleAutoScroll(bool enabled)
{
    m_autoScrolling = enabled;
    m_noChangeStreak = 0;
    m_noMatchStreak = 0;
    m_finishedBottom = false;
    m_statusNotice = enabled ? QStringLiteral("自动滚动中") : QString();
    if (m_frameOverlay) {
        m_frameOverlay->setAutoScrolling(enabled);
    }
    if (enabled) {
        m_autoScrollBtn->setText(QStringLiteral("暂停滚动"));
        m_autoScrollTimer.start();
    } else {
        m_autoScrollBtn->setText(QStringLiteral("自动滚动"));
        m_autoScrollTimer.stop();
    }
    updatePreviewAndStatus();
}

void LongCaptureWidget::stopAutoScroll(const QString& reasonText)
{
    m_statusNotice = reasonText;
    if (m_autoScrollBtn && m_autoScrollBtn->isChecked()) {
        m_autoScrollBtn->blockSignals(true);
        m_autoScrollBtn->setChecked(false);
        m_autoScrollBtn->setText(QStringLiteral("自动滚动"));
        m_autoScrollBtn->blockSignals(false);
    }
    m_autoScrolling = false;
    m_autoScrollTimer.stop();
    if (m_frameOverlay) {
        m_frameOverlay->setAutoScrolling(false);
    }
    updatePreviewAndStatus();
}

void LongCaptureWidget::onCopyClicked()
{
    const QImage& img = m_stitcher.result();
    if (img.isNull()) {
        close();
        return;
    }
    m_captureTimer.stop();
    m_autoScrollTimer.stop();
    QPixmap pm = QPixmap::fromImage(img);
    if (QScreen* scr = screenForLogicalRect(m_logicalRect)) {
        pm.setDevicePixelRatio(scr->devicePixelRatio());
    }
    FlameshotDaemon::copyToClipboard(pm);
    if (FlameshotDaemon::instance()) {
        FlameshotDaemon::instance()->sendTrayNotification(
          QStringLiteral("长截图已复制到剪贴板 (%1×%2)")
            .arg(img.width())
            .arg(img.height()),
          QStringLiteral("滚动长截图"));
    }
    close();
}

void LongCaptureWidget::onSaveClicked()
{
    const QImage& img = m_stitcher.result();
    if (img.isNull()) {
        return;
    }
    const bool wasAuto = m_autoScrolling;
    if (wasAuto) {
        toggleAutoScroll(false);
    }
    m_captureTimer.stop();

    QPixmap pm = QPixmap::fromImage(img);
    if (QScreen* scr = screenForLogicalRect(m_logicalRect)) {
        pm.setDevicePixelRatio(scr->devicePixelRatio());
    }

    if (saveToFilesystemGUI(pm)) {
        close();
        return;
    }
    m_captureTimer.start();
}

void LongCaptureWidget::onPinClicked()
{
    const QImage& img = m_stitcher.result();
    if (img.isNull()) {
        close();
        return;
    }
    m_captureTimer.stop();
    m_autoScrollTimer.stop();

    QScreen* scr = screenForLogicalRect(m_logicalRect);
    const qreal dpr = scr ? scr->devicePixelRatio() : 1.0;
    QPixmap pm = QPixmap::fromImage(img);
    pm.setDevicePixelRatio(dpr);

    const QPoint scrTopLeft = scr ? scr->geometry().topLeft() : QPoint(0, 0);
    const QPoint relLogical = m_logicalRect.topLeft() - scrTopLeft;
    QSize targetPhysSize = img.size();
    const int maxScreenPhysH =
      scr ? static_cast<int>(scr->availableGeometry().height() * dpr * 0.78) : 900;
    if (targetPhysSize.height() > maxScreenPhysH && targetPhysSize.height() > 0) {
        const qreal ratio =
          static_cast<qreal>(maxScreenPhysH) / targetPhysSize.height();
        targetPhysSize = QSize(std::max(100, qRound(targetPhysSize.width() * ratio)),
                               maxScreenPhysH);
    }
    const QRect pinGeom(
      QPoint(scrTopLeft.x() + qRound(relLogical.x() * dpr),
             scrTopLeft.y() + qRound(relLogical.y() * dpr)),
      targetPhysSize);

    close();
    FlameshotDaemon::createPin(pm, pinGeom);
}

void LongCaptureWidget::onOcrClicked()
{
    const QImage& img = m_stitcher.result();
    if (img.isNull()) {
        close();
        return;
    }
    m_captureTimer.stop();
    m_autoScrollTimer.stop();
    QPixmap pm = QPixmap::fromImage(img);
    if (QScreen* scr = screenForLogicalRect(m_logicalRect)) {
        pm.setDevicePixelRatio(scr->devicePixelRatio());
    }
    close();
    FlameshotDaemon::runOcr(pm);
}

void LongCaptureWidget::onCancelClicked()
{
    close();
}
