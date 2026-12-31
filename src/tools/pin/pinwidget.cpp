// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "pinwidget.h"
#include "clipboardpinmanager.h"
#include "core/flameshotdaemon.h"
#include "core/qguiappcurrentscreen.h"
#include "utils/confighandler.h"
#include "utils/globalvalues.h"
#include "utils/liquidglasstheme.h"
#include "utils/screenshotsaver.h"
#include "widgets/glasstoast.h"

#include <QGraphicsDropShadowEffect>
#include <QGraphicsOpacityEffect>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPinchGesture>
#include <QResizeEvent>
#include <QScreen>
#include <QSettings>
#include <QShortcut>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QWindow>
#include <algorithm>

namespace {
constexpr int MARGIN = 7;
constexpr int BLUR_RADIUS = 2 * MARGIN;
constexpr qreal STEP = 0.03;
constexpr qreal MIN_SIZE = 100.0;
}

PinWidget::PinWidget(const QPixmap& pixmap,
                     const QRect& geometry,
                     QWidget* parent)
  : QWidget(parent)
  , m_pixmap(pixmap)
  , m_layout(new QVBoxLayout(this))
  , m_label(new QLabel())
  , m_shadowEffect(new QGraphicsDropShadowEffect(this))
{
    setWindowIcon(QIcon(GlobalValues::iconPath()));
    setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                   Qt::Dialog);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(QStringLiteral("AuraPin 贴图"));
    ConfigHandler conf;
    m_baseColor = QColor(0, 0, 0, 75);
    m_hoverColor = QColor(0x2B, 0x7D, 0xE9, 200);
    QString closePinnedCaptureShortcut =
      conf.shortcut("TYPE_CLOSE_ACTIVE_PIN_WINDOW");
    m_layout->setContentsMargins(MARGIN, MARGIN, MARGIN, MARGIN);

    m_shadowEffect->setColor(m_baseColor);
    m_shadowEffect->setBlurRadius(BLUR_RADIUS);
    m_shadowEffect->setOffset(0, 2);
    setGraphicsEffect(m_shadowEffect);
    setWindowOpacity(m_opacity);

    m_label->setPixmap(m_pixmap);
    updateBorderStyle(false);
    m_layout->addWidget(m_label);

    m_zoomBadge = new QLabel(this);
    m_zoomBadge->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_zoomBadge->setAlignment(Qt::AlignCenter);
    m_zoomBadge->setFixedSize(64, 26);
    m_zoomBadge->hide();

    m_zoomBadgeTimer = new QTimer(this);
    m_zoomBadgeTimer->setSingleShot(true);
    connect(m_zoomBadgeTimer, &QTimer::timeout, m_zoomBadge, &QLabel::hide);

    new QShortcut(
      QKeySequence(closePinnedCaptureShortcut), this, SLOT(close()));
    new QShortcut(Qt::Key_Escape, this, SLOT(close()));
    const QString ocrShortcut = conf.shortcut(QStringLiteral("TYPE_OCR"));
    if (!ocrShortcut.isEmpty()) {
        new QShortcut(QKeySequence(ocrShortcut), this, SLOT(runOcr()));
    }

    qreal devicePixelRatio = 1;
    QScreen* currentScreen = QGuiAppCurrentScreen().currentScreen();
    if (currentScreen != nullptr) {
        devicePixelRatio = currentScreen->devicePixelRatio();
    }

    const int margin =
      static_cast<int>(static_cast<double>(MARGIN) * devicePixelRatio);
    QRect adjusted_pos = geometry + QMargins(margin, margin, margin, margin);
    setGeometry(adjusted_pos);

    if (currentScreen != nullptr) {
        QPoint topLeft = currentScreen->geometry().topLeft();
        adjusted_pos.setX((adjusted_pos.x() - topLeft.x()) / devicePixelRatio +
                          topLeft.x());

        adjusted_pos.setY((adjusted_pos.y() - topLeft.y()) / devicePixelRatio +
                          topLeft.y());
        adjusted_pos.setWidth(adjusted_pos.size().width() / devicePixelRatio);
        adjusted_pos.setHeight(adjusted_pos.size().height() / devicePixelRatio);

        // If target geometry is smaller than native pixmap (e.g., oversized clipboard image),
        // initialize scale factor cleanly so paintEvent draws fitted size.
        const qreal pixDpr =
          m_pixmap.devicePixelRatio() > 0.0 ? m_pixmap.devicePixelRatio() : 1.0;
        const qreal logicalPixW = m_pixmap.width() / pixDpr;
        const int targetContentW = std::max(1, adjusted_pos.width() - 2 * MARGIN);
        if (logicalPixW > 0.0 && targetContentW < logicalPixW - 4.0) {
            m_scaleFactor = static_cast<qreal>(targetContentW) / logicalPixW;
            m_sizeChanged = true;
        }
        resize(0, 0);
        move(adjusted_pos.x(), adjusted_pos.y());
    }

    grabGesture(Qt::PinchGesture);

    this->setContextMenuPolicy(Qt::CustomContextMenu);

    connect(this,
            &QWidget::customContextMenuRequested,
            this,
            &PinWidget::showContextMenu);
}

void PinWidget::closePin()
{
    update();
    close();
}
bool PinWidget::scrollEvent(QWheelEvent* event)
{
    if (event->modifiers() & Qt::ControlModifier) {
        const int dy = event->angleDelta().y();
        if (dy != 0) {
            m_opacity = qBound(0.15, m_opacity + (dy > 0 ? 0.08 : -0.08), 1.0);
            setWindowOpacity(m_opacity);
        }
        return true;
    }

    const auto phase = event->phase();
    if (phase == Qt::ScrollPhase::ScrollUpdate
#if defined(Q_OS_UNIX) || defined(Q_OS_WINDOWS)
        || phase == Qt::ScrollPhase::NoScrollPhase
#endif
    ) {
        const auto angle = event->angleDelta();
        if (angle.y() == 0) {
            return true;
        }
        m_currentStepScaleFactor = angle.y() > 0
                                     ? m_currentStepScaleFactor + STEP
                                     : m_currentStepScaleFactor - STEP;
        m_expanding = m_currentStepScaleFactor >= 1.0;
    }
#if defined(Q_OS_MACOS)
    // ScrollEnd is currently supported only on Mac OSX
    if (phase == Qt::ScrollPhase::ScrollEnd) {
#else
    else {
#endif
        m_scaleFactor *= m_currentStepScaleFactor;
        m_currentStepScaleFactor = 1.0;
        m_expanding = false;
    }

    m_sizeChanged = true;
    showZoomBadge();
    update();
    return true;
}

namespace {
bool& pinDoubleClickCacheLoaded()
{
    static bool s_loaded = false;
    return s_loaded;
}

bool& pinDoubleClickCacheValue()
{
    static bool s_enabled = true;
    return s_enabled;
}
} // namespace

bool PinWidget::isDoubleClickCloseEnabled()
{
    if (!pinDoubleClickCacheLoaded()) {
        QSettings s(LiquidGlass::uiConfigFilePath(), QSettings::IniFormat);
        s.beginGroup(QStringLiteral("Pin"));
        pinDoubleClickCacheValue() =
          s.value(QStringLiteral("doubleClickClose"), true).toBool();
        s.endGroup();
        pinDoubleClickCacheLoaded() = true;
    }
    return pinDoubleClickCacheValue();
}

void PinWidget::setDoubleClickCloseEnabled(bool enabled)
{
    pinDoubleClickCacheValue() = enabled;
    pinDoubleClickCacheLoaded() = true;
    QSettings s(LiquidGlass::uiConfigFilePath(), QSettings::IniFormat);
    s.beginGroup(QStringLiteral("Pin"));
    s.setValue(QStringLiteral("doubleClickClose"), enabled);
    s.endGroup();
}

void PinWidget::enterEvent(QEnterEvent*)
{
    m_hovered = true;
    const auto pal = LiquidGlass::currentPalette();
    m_hoverColor = pal.accent;
    m_hoverColor.setAlpha(205);
    m_shadowEffect->setColor(m_hoverColor);
    updateBorderStyle(true);
}

void PinWidget::leaveEvent(QEvent*)
{
    m_hovered = false;
    m_shadowEffect->setColor(m_baseColor);
    updateBorderStyle(false);
}

void PinWidget::mousePressEvent(QMouseEvent* e)
{
    if (e->button() == Qt::LeftButton) {
        if (QWindow* window = windowHandle(); window != nullptr) {
            window->startSystemMove();
            return;
        }
    }
}

void PinWidget::mouseMoveEvent(QMouseEvent* e) {}

void PinWidget::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && isDoubleClickCloseEnabled()) {
        closePin();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void PinWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    repositionZoomBadge();
}

void PinWidget::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_0) {
        m_opacity = 1.0;
    } else if (event->key() == Qt::Key_9) {
        m_opacity = 0.9;
    } else if (event->key() == Qt::Key_8) {
        m_opacity = 0.8;
    } else if (event->key() == Qt::Key_7) {
        m_opacity = 0.7;
    } else if (event->key() == Qt::Key_6) {
        m_opacity = 0.6;
    } else if (event->key() == Qt::Key_5) {
        m_opacity = 0.5;
    } else if (event->key() == Qt::Key_4) {
        m_opacity = 0.4;
    } else if (event->key() == Qt::Key_3) {
        m_opacity = 0.3;
    } else if (event->key() == Qt::Key_2) {
        m_opacity = 0.2;
    } else if (event->key() == Qt::Key_1) {
        m_opacity = 0.1;
    }

    setWindowOpacity(m_opacity);
}
bool PinWidget::gestureEvent(QGestureEvent* event)
{
    if (QGesture* pinch = event->gesture(Qt::PinchGesture)) {
        pinchTriggered(static_cast<QPinchGesture*>(pinch));
    }
    return true;
}

void PinWidget::rotateLeft()
{
    m_sizeChanged = true;

    auto rotateTransform = QTransform().rotate(270);
    m_pixmap = m_pixmap.transformed(rotateTransform);
    update();
}

void PinWidget::rotateRight()
{
    m_sizeChanged = true;

    auto rotateTransform = QTransform().rotate(90);
    m_pixmap = m_pixmap.transformed(rotateTransform);
    update();
}

void PinWidget::increaseOpacity()
{
    m_opacity += 0.1;
    if (m_opacity > 1.0) {
        m_opacity = 1.0;
    }
    setWindowOpacity(m_opacity);
}

void PinWidget::decreaseOpacity()
{
    m_opacity -= 0.1;
    if (m_opacity < 0.1) {
        m_opacity = 0.1;
    }

    setWindowOpacity(m_opacity);
}

void PinWidget::resetScale()
{
    m_scaleFactor = 1.0;
    m_currentStepScaleFactor = 1.0;
    m_expanding = false;
    m_sizeChanged = true;
    showZoomBadge();
    update();
}

void PinWidget::repositionZoomBadge()
{
    if (!m_zoomBadge) {
        return;
    }
    const int x = std::max(8, (width() - m_zoomBadge->width()) / 2);
    const int y = std::max(8, (height() - m_zoomBadge->height()) / 2);
    m_zoomBadge->move(x, y);
}

void PinWidget::showZoomBadge()
{
    if (!m_zoomBadge || !m_zoomBadgeTimer) {
        return;
    }
    const auto pal = LiquidGlass::currentPalette();
    const int pct =
      std::max(10, qRound(m_scaleFactor * m_currentStepScaleFactor * 100.0));
    m_zoomBadge->setText(QStringLiteral("%1%").arg(pct));
    m_zoomBadge->setStyleSheet(
      QStringLiteral(
        "QLabel {"
        "  background: %1;"
        "  color: %2;"
        "  border: 1px solid %3;"
        "  border-radius: 13px;"
        "  font-family: 'Consolas', 'Microsoft YaHei UI';"
        "  font-size: 11px;"
        "  font-weight: 700;"
        "}")
        .arg(pal.glassTop.name(QColor::HexArgb),
             pal.textPrimary.name(),
             pal.outerBorder.name(QColor::HexArgb)));
    repositionZoomBadge();
    m_zoomBadge->show();
    m_zoomBadge->raise();
    m_zoomBadgeTimer->start(800);
}

void PinWidget::updateBorderStyle(bool hovered)
{
    if (!m_label) {
        return;
    }
    const auto pal = LiquidGlass::currentPalette();
    if (hovered) {
        m_label->setStyleSheet(
          QStringLiteral("QLabel { border: 2px solid %1; border-radius: 8px; }")
            .arg(pal.accent.name()));
    } else {
        m_label->setStyleSheet(
          QStringLiteral("QLabel { border: 1px solid %1; border-radius: 8px; }")
            .arg(pal.outerBorder.name(QColor::HexArgb)));
    }
}

bool PinWidget::event(QEvent* event)
{
    if (event->type() == QEvent::Gesture) {
        return gestureEvent(static_cast<QGestureEvent*>(event));
    } else if (event->type() == QEvent::Wheel) {
        return scrollEvent(static_cast<QWheelEvent*>(event));
    }
    return QWidget::event(event);
}

void PinWidget::paintEvent(QPaintEvent* event)
{
    if (m_sizeChanged) {
        const auto aspectRatio =
          m_expanding ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio;
        const auto transformType = ConfigHandler().antialiasingPinZoom()
                                     ? Qt::SmoothTransformation
                                     : Qt::FastTransformation;
        const qreal iw = m_pixmap.width();
        const qreal ih = m_pixmap.height();
        const qreal nw = qBound(MIN_SIZE,
                                iw * m_currentStepScaleFactor * m_scaleFactor,
                                static_cast<qreal>(maximumWidth()));
        const qreal nh = qBound(MIN_SIZE,
                                ih * m_currentStepScaleFactor * m_scaleFactor,
                                static_cast<qreal>(maximumHeight()));

        const QPixmap pix = m_pixmap.scaled(nw, nh, aspectRatio, transformType);

        m_label->setPixmap(pix);
        adjustSize();
        m_sizeChanged = false;
    }
}

void PinWidget::pinchTriggered(QPinchGesture* gesture)
{
    const QPinchGesture::ChangeFlags changeFlags = gesture->changeFlags();
    if (changeFlags & QPinchGesture::ScaleFactorChanged) {
        m_currentStepScaleFactor = gesture->totalScaleFactor();
        m_expanding = m_currentStepScaleFactor > gesture->lastScaleFactor();
    }
    if (gesture->state() == Qt::GestureFinished) {
        m_scaleFactor *= m_currentStepScaleFactor;
        m_currentStepScaleFactor = 1;
        m_expanding = false;
    }
    m_sizeChanged = true;
    showZoomBadge();
    update();
}

void PinWidget::showContextMenu(const QPoint& pos)
{
    QMenu contextMenu(tr("Context menu"), this);
    contextMenu.setStyleSheet(
      LiquidGlass::menuStyleSheet(LiquidGlass::currentPalette()));
    LiquidGlass::prepareMenuForPopup(&contextMenu);

    QAction copyToClipboardAction(QStringLiteral("复制到剪贴板"), this);
    connect(&copyToClipboardAction,
            &QAction::triggered,
            this,
            &PinWidget::copyToClipboard);
    contextMenu.addAction(&copyToClipboardAction);

    const QString ocrHk = ConfigHandler().shortcut(QStringLiteral("TYPE_OCR"));
    const QString ocrText =
      ocrHk.isEmpty() ? QStringLiteral("提取图像中的文字")
                      : QStringLiteral("提取图像中的文字 (%1)").arg(ocrHk);
    QAction ocrAction(ocrText, this);
    connect(&ocrAction, &QAction::triggered, this, &PinWidget::runOcr);
    contextMenu.addAction(&ocrAction);

    QAction beautifyAction(QStringLiteral("美化导出..."), this);
    connect(&beautifyAction,
            &QAction::triggered,
            this,
            &PinWidget::openBeautify);
    contextMenu.addAction(&beautifyAction);

    QAction lanSendAction(QStringLiteral("发送到局域网设备..."), this);
    connect(&lanSendAction, &QAction::triggered, this, [this]() {
        FlameshotDaemon::sendImageToLan(m_pixmap);
    });
    contextMenu.addAction(&lanSendAction);

    QAction saveToFileAction(QStringLiteral("保存为文件..."), this);
    connect(
      &saveToFileAction, &QAction::triggered, this, &PinWidget::saveToFile);
    contextMenu.addAction(&saveToFileAction);

    contextMenu.addSeparator();

    QAction resetScaleAction(QStringLiteral("重置 100% 大小"), this);
    connect(
      &resetScaleAction, &QAction::triggered, this, &PinWidget::resetScale);
    contextMenu.addAction(&resetScaleAction);

    QAction rotateRightAction(QStringLiteral("顺时针旋转 90°"), this);
    connect(
      &rotateRightAction, &QAction::triggered, this, &PinWidget::rotateRight);
    contextMenu.addAction(&rotateRightAction);

    QAction rotateLeftAction(QStringLiteral("逆时针旋转 90°"), this);
    connect(
      &rotateLeftAction, &QAction::triggered, this, &PinWidget::rotateLeft);
    contextMenu.addAction(&rotateLeftAction);

    QAction increaseOpacityAction(QStringLiteral("增加不透明度"), this);
    connect(&increaseOpacityAction,
            &QAction::triggered,
            this,
            &PinWidget::increaseOpacity);
    contextMenu.addAction(&increaseOpacityAction);

    QAction decreaseOpacityAction(QStringLiteral("降低不透明度"), this);
    connect(&decreaseOpacityAction,
            &QAction::triggered,
            this,
            &PinWidget::decreaseOpacity);
    contextMenu.addAction(&decreaseOpacityAction);

    contextMenu.addSeparator();

    QAction topAct(QStringLiteral("窗口置顶"), this);
    topAct.setCheckable(true);
    topAct.setChecked(ClipboardPinManager::isAlwaysOnTop(this));
    connect(&topAct, &QAction::triggered, this, [this]() {
        ClipboardPinManager::toggleAlwaysOnTop(this);
    });
    contextMenu.addAction(&topAct);

    QAction ctAct(QStringLiteral("鼠标穿透（从托盘恢复）"), this);
    ctAct.setCheckable(true);
    ctAct.setChecked(ClipboardPinManager::isWindowClickThrough(this));
    connect(&ctAct, &QAction::triggered, this, [this]() {
        ClipboardPinManager::setWindowClickThrough(
          this, !ClipboardPinManager::isWindowClickThrough(this));
    });
    contextMenu.addAction(&ctAct);

    QAction closePinAction(QStringLiteral("关闭贴图"), this);
    connect(&closePinAction, &QAction::triggered, this, &PinWidget::closePin);
    contextMenu.addSeparator();
    contextMenu.addAction(&closePinAction);

    contextMenu.exec(mapToGlobal(pos));
}

void PinWidget::copyToClipboard()
{
    saveToClipboard(m_pixmap);
    GlassToast::showMessage(QStringLiteral("已复制贴图到剪贴板"));
}
void PinWidget::saveToFile()
{
    hide();
    saveToFilesystemGUI(m_pixmap);
    show();
}

void PinWidget::runOcr()
{
    FlameshotDaemon::runOcr(m_pixmap);
}

void PinWidget::openBeautify()
{
    FlameshotDaemon::openBeautify(m_pixmap);
}
