#include "trayicon.h"
#include "core/capturerequest.h"
#include "core/flameshot.h"
#include "core/flameshotdaemon.h"
#ifdef Q_OS_WIN
#include "core/globalshortcutfilter.h"
#endif
#include "core/qguiappcurrentscreen.h"
#include "utils/confighandler.h"
#include "utils/globalvalues.h"
#include "utils/liquidglasstheme.h"
#include "widgets/delaycountdownwidget.h"

#include <QApplication>
#include <QCursor>
#include <QEvent>
#include <QGuiApplication>
#include <QMenu>
#include <QScreen>
#include <QTimer>
#include <QUrl>
#include <QVersionNumber>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

#if defined(Q_OS_MACOS)
#include <QOperatingSystemVersion>
#endif

TrayIcon::TrayIcon(QObject* parent)
  : QSystemTrayIcon(parent)
  , m_screenMenu(nullptr)
{
    initMenu();
    rebuildScreenMenu();

    setToolTip(QStringLiteral("AuraPin 极光贴图"));
#if defined(Q_OS_MACOS)
    auto currentMacOsVersion = QOperatingSystemVersion::current();
    if (currentMacOsVersion >= QOperatingSystemVersion::MacOSBigSur) {
        setContextMenu(m_menu);
    }
#elif !defined(Q_OS_WIN)
    setContextMenu(m_menu);
#endif
    QIcon icon =
      QIcon::fromTheme("flameshot-tray", QIcon(GlobalValues::trayIconPath()));

#if defined(Q_OS_MACOS)
    if (currentMacOsVersion >= QOperatingSystemVersion::MacOSBigSur) {
        icon.setIsMask(true);
    }
#endif

    setIcon(icon);

#if defined(Q_OS_MACOS)
    if (currentMacOsVersion < QOperatingSystemVersion::MacOSBigSur) {
        auto trayIconActivated = [this](QSystemTrayIcon::ActivationReason r) {
            if (m_menu->isVisible()) {
                m_menu->hide();
            } else {
                m_menu->popup(QCursor::pos());
            }
        };
        connect(this, &QSystemTrayIcon::activated, this, trayIconActivated);
    }
#else
    connect(this, &TrayIcon::activated, this, [this](ActivationReason r) {
        if (r == Trigger) {
            hideAllPopups();
            startGuiCapture();
        } else if (r == Context) {
            showContextMenuSafely();
        }
    });
#endif

#ifdef Q_OS_WIN
    // Ensure proper removal of tray icon when program quits on Windows.
    connect(qApp, &QCoreApplication::aboutToQuit, this, &TrayIcon::hide);
#endif

    show(); // TODO needed?

    if (ConfigHandler().showStartupLaunchMessage()) {
        showMessage(
          QStringLiteral("AuraPin 极光贴图"),
          QStringLiteral("已在后台就绪！左键单击托盘图标立即截图，右键查看更多工具。"),
          icon,
          3000);
    }

    connect(ConfigHandler::getInstance(),
            &ConfigHandler::fileChanged,
            this,
            [this]() { updateCaptureActionShortcut(); });

    if (qApp) {
        connect(qApp, &QGuiApplication::screenAdded, this, [this](QScreen*) {
            rebuildScreenMenu();
        });
        connect(qApp, &QGuiApplication::screenRemoved, this, [this](QScreen*) {
            rebuildScreenMenu();
        });
    }
}

TrayIcon::~TrayIcon()
{
    delete m_menu;
}

void TrayIcon::initMenu()
{
    m_menu = new QMenu();
    m_menu->setStyleSheet(LiquidGlass::menuStyleSheet(LiquidGlass::currentPalette()));
    LiquidGlass::prepareMenuForPopup(m_menu);
    m_menu->installEventFilter(this);

    m_captureAction = new QAction(QStringLiteral("立即截图 (Ctrl+1)"), this);
    updateCaptureActionShortcut();

    connect(m_captureAction, &QAction::triggered, this, [this]() {
#if defined(Q_OS_MACOS)
        auto currentMacOsVersion = QOperatingSystemVersion::current();
        if (currentMacOsVersion >= QOperatingSystemVersion::MacOSBigSur) {
            startGuiCapture();
        } else {
            QTimer::singleShot(400, this, [this]() { startGuiCapture(); });
        }
#else
        QTimer::singleShot(250, this, [this]() { startGuiCapture(); });
#endif
    });

    auto* pinClipboardAction =
      new QAction(QStringLiteral("贴出剪贴板内容"), this);
    auto* lanSendAction =
      new QAction(QStringLiteral("跨电脑快传... (Ctrl+3)"), this);
    connect(m_menu,
            &QMenu::aboutToShow,
            this,
            [this, pinClipboardAction, lanSendAction]() {
#ifdef Q_OS_WIN
        const QString capKey = GlobalShortcutFilter::loadCaptureHotkey();
        const QString pinKey = GlobalShortcutFilter::loadPinHotkey();
        const QString lanKey = GlobalShortcutFilter::loadLanSendHotkey();
        if (m_captureAction) {
            m_captureAction->setText(
              capKey.isEmpty() ? QStringLiteral("立即截图")
                               : QStringLiteral("立即截图 (%1)").arg(capKey));
        }
        pinClipboardAction->setText(
          pinKey.isEmpty() ? QStringLiteral("贴出剪贴板内容")
                           : QStringLiteral("贴出剪贴板内容 (%1)").arg(pinKey));
        lanSendAction->setText(
          lanKey.isEmpty() ? QStringLiteral("跨电脑快传...")
                           : QStringLiteral("跨电脑快传... (%1)").arg(lanKey));
#endif
    });
    connect(pinClipboardAction, &QAction::triggered, this, [this]() {
        QTimer::singleShot(80, this, []() { FlameshotDaemon::pinFromClipboard(); });
    });
    connect(lanSendAction, &QAction::triggered, this, [this]() {
        QTimer::singleShot(80, this, []() { FlameshotDaemon::sendClipboardToLan(); });
    });

    auto* restorePinsAction =
      new QAction(QStringLiteral("取消所有贴图鼠标穿透"), this);
    connect(restorePinsAction,
            &QAction::triggered,
            FlameshotDaemon::instance(),
            &FlameshotDaemon::disableAllPinClickThrough);

    auto* closeAllPinsAction = new QAction(QStringLiteral("关闭所有贴图"), this);
    connect(closeAllPinsAction,
            &QAction::triggered,
            FlameshotDaemon::instance(),
            &FlameshotDaemon::closeAllPins);

    auto* ocrDirectCopyAction =
      new QAction(QStringLiteral("OCR 静默直接复制（不弹窗）"), this);
    ocrDirectCopyAction->setCheckable(true);
    connect(m_menu, &QMenu::aboutToShow, ocrDirectCopyAction, [ocrDirectCopyAction]() {
        ocrDirectCopyAction->setChecked(FlameshotDaemon::isOcrDirectCopy());
    });
    connect(ocrDirectCopyAction, &QAction::triggered, this, [](bool on) {
        FlameshotDaemon::setOcrDirectCopy(on);
    });

    auto* openSavePathAction = new QAction(QStringLiteral("打开保存目录"), this);
    connect(openSavePathAction,
            &QAction::triggered,
            Flameshot::instance(),
            &Flameshot::openSavePath);

    auto* configAction = new QAction(QStringLiteral("偏好设置..."), this);
    connect(configAction,
            &QAction::triggered,
            Flameshot::instance(),
            &Flameshot::config);

    auto* welcomeAction =
      new QAction(QStringLiteral("新手引导与功能概览..."), this);
    connect(welcomeAction,
            &QAction::triggered,
            FlameshotDaemon::instance(),
            &FlameshotDaemon::showWelcomeGuide);

    QAction* quitAction = new QAction(QStringLiteral("退出"), this);
    connect(quitAction, &QAction::triggered, qApp, &QCoreApplication::quit);

    m_delayMenu = new QMenu(QStringLiteral("延迟截图"), m_menu);
    m_delayMenu->setStyleSheet(
      LiquidGlass::menuStyleSheet(LiquidGlass::currentPalette()));
    LiquidGlass::prepareMenuForPopup(m_delayMenu);
    for (int sec : { 3, 5, 10 }) {
        QAction* act =
          m_delayMenu->addAction(QStringLiteral("延迟 %1 秒截图").arg(sec));
        connect(act, &QAction::triggered, this, [this, sec]() {
            startDelayedCapture(sec);
        });
    }

    m_menu->addAction(m_captureAction);
    m_menu->addMenu(m_delayMenu);
    m_menu->addAction(pinClipboardAction);
    m_menu->addAction(lanSendAction);
    m_menu->addSeparator();
    m_menu->addAction(restorePinsAction);
    m_menu->addAction(closeAllPinsAction);
    m_menu->addAction(ocrDirectCopyAction);
    m_menu->addSeparator();
    m_menu->addAction(openSavePathAction);
    m_menu->addAction(configAction);
    m_menu->addAction(welcomeAction);
    m_menu->addSeparator();
    m_menu->addAction(quitAction);
}

void TrayIcon::updateCaptureActionShortcut()
{
#if defined(Q_OS_MACOS)
    if (!m_captureAction) {
        return;
    }

    QString shortcut = ConfigHandler().shortcut("TAKE_SCREENSHOT");
    m_captureAction->setShortcut(QKeySequence(shortcut));
#endif
}

void TrayIcon::rebuildScreenMenu()
{
#ifndef Q_OS_MACOS
    if (m_screenMenu) {
        if (m_menu) {
            m_menu->removeAction(m_screenMenu->menuAction());
        }
        m_screenMenu->deleteLater();
        m_screenMenu = nullptr;
    }

    const QList<QScreen*> screens = QGuiApplication::screens();
    if (screens.size() <= 1) {
        return;
    }

    m_screenMenu = new QMenu(QStringLiteral("选择屏幕截图"), m_menu);
    m_screenMenu->setStyleSheet(
      LiquidGlass::menuStyleSheet(LiquidGlass::currentPalette()));
    LiquidGlass::prepareMenuForPopup(m_screenMenu);

    QList<QAction*> actions = m_menu->actions();
    int index = actions.indexOf(m_captureAction);
    if (index >= 0 && index + 1 < actions.size()) {
        m_menu->insertMenu(actions[index + 1], m_screenMenu);
    } else {
        m_menu->addMenu(m_screenMenu);
    }

    for (int i = 0; i < screens.size(); ++i) {
        QScreen* screen = screens[i];
        QRect geom = screen->geometry();
        QString screenDescription = QStringLiteral("显示器 %1: %2 (%3×%4)")
                                      .arg(i + 1)
                                      .arg(screen->name())
                                      .arg(geom.width())
                                      .arg(geom.height());

        QAction* screenAction = m_screenMenu->addAction(screenDescription);
        connect(screenAction, &QAction::triggered, this, [this, i]() {
            QTimer::singleShot(
              100, this, [this, i]() { startGuiCaptureOnScreen(i); });
        });
    }
#endif
}

void TrayIcon::startGuiCapture()
{
    auto* widget = Flameshot::instance()->gui();
#if !defined(DISABLE_UPDATE_CHECKER)
    if (widget && FlameshotDaemon::instance()) {
        FlameshotDaemon::instance()->showUpdateNotificationIfAvailable(widget);
    }
#else
    Q_UNUSED(widget)
#endif
}

void TrayIcon::startGuiCaptureOnScreen(int screenIndex)
{
    CaptureRequest req(CaptureRequest::GRAPHICAL_MODE, 400);
    req.setSelectedMonitor(screenIndex);
    Flameshot::instance()->requestCapture(req);
}

void TrayIcon::startDelayedCapture(int seconds)
{
    if (m_delayCountdown) {
        m_delayCountdown->cancel();
        m_delayCountdown.clear();
    }
    m_delayCountdown = new DelayCountdownWidget(seconds);
    connect(m_delayCountdown,
            &DelayCountdownWidget::countdownFinished,
            this,
            &TrayIcon::startGuiCapture);
    m_delayCountdown->show();
    m_delayCountdown->raise();
}

bool TrayIcon::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_menu &&
        (event->type() == QEvent::WindowDeactivate ||
         event->type() == QEvent::ApplicationDeactivate)) {
        // 放行弹出后 180ms 内来自 Win11 托盘溢出框关闭的瞬时失焦事件
        if (m_menu->isVisible() &&
            (!m_menuPopupTimer.isValid() || m_menuPopupTimer.elapsed() > 180)) {
            m_menu->hide();
        }
    }
    return QSystemTrayIcon::eventFilter(watched, event);
}

void TrayIcon::hideAllPopups()
{
    if (m_menu && m_menu->isVisible()) {
        m_menu->hide();
    }
    while (QWidget* popup = QApplication::activePopupWidget()) {
        popup->hide();
        popup->close();
    }
}

void TrayIcon::showContextMenuSafely()
{
    if (!m_menu) {
        return;
    }
    hideAllPopups();

    const QPoint cursorPos = QCursor::pos();
    QTimer::singleShot(0, this, [this, cursorPos]() {
        if (!m_menu) {
            return;
        }
        LiquidGlass::prepareMenuForPopup(m_menu);
        m_menu->ensurePolished();
        m_menu->adjustSize();

        QPoint pos = cursorPos;
        QScreen* scr = QGuiApplication::screenAt(cursorPos);
        if (!scr) {
            scr = QGuiApplication::primaryScreen();
        }
        if (scr) {
            const QRect avail = scr->availableGeometry();
            const QSize sz = m_menu->sizeHint();
            if (pos.x() + sz.width() > avail.right()) {
                pos.setX(avail.right() - sz.width() - 4);
            }
            if (pos.y() + sz.height() > avail.bottom()) {
                pos.setY(avail.bottom() - sz.height() - 4);
            }
            pos.setX(qMax(avail.left() + 4, pos.x()));
            pos.setY(qMax(avail.top() + 4, pos.y()));
        }

        m_menuPopupTimer.restart();
        m_menu->popup(pos);
#ifdef Q_OS_WIN
        if (const HWND hwnd = reinterpret_cast<HWND>(m_menu->winId())) {
            SetForegroundWindow(hwnd);
            PostMessageW(hwnd, WM_NULL, 0, 0);
        }
#endif
        m_menu->raise();
        m_menu->activateWindow();
        m_menu->update();
    });
}
