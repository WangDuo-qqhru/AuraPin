// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

// Based on Lightscreen areadialog.cpp, Copyright 2017  Christian Kaiser
// <info@ckaiser.com.ar> released under the GNU GPL2
// <https://www.gnu.org/licenses/gpl-2.0.txt>

// Based on KDE's KSnapshot regiongrabber.cpp, revision 796531, Copyright 2007
// Luca Gugelmann <lucag@student.ethz.ch> released under the GNU LGPL
// <http://www.gnu.org/licenses/old-licenses/library.txt>

#include "capturewidget.h"
#include "config/cacheutils.h"
#include "core/flameshot.h"
#include "core/flameshotdaemon.h"
#include "core/qguiappcurrentscreen.h"
#include "tools/copy/copytool.h"
#include "utils/abstractlogger.h"
#include "utils/liquidglasstheme.h"
#include "utils/screengrabber.h"
#include "utils/screenshotsaver.h"
#include "utils/shortcutmatcher.h"
#include "utils/smartregiondetector.h"
#include "widgets/capture/colorpicker.h"
#include "widgets/capture/hovereventfilter.h"
#include "widgets/capture/modificationcommand.h"
#include "widgets/capture/notifierbox.h"
#include "widgets/capture/overlaymessage.h"
#include "widgets/capture/shortcutoverlaywidget.h"
#include "widgets/capture/sidequickbar.h"
#include "widgets/capture/toolpropertybar.h"
#include "widgets/draggablewidgetmaker.h"
#include "widgets/glasstoast.h"
#include "widgets/orientablepushbutton.h"
#include "widgets/panel/sidepanelwidget.h"
#include "widgets/panel/utilitypanel.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCoreApplication>
#include <QCursor>
#include <QDateTime>
#include <QFontMetrics>
#include <QMessageBox>
#include <QPaintEvent>
#include <QPainter>
#include <QScreen>
#include <QShortcut>
#include <QSignalBlocker>
#include <QWindow>
#include <algorithm>
#include <cmath>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#if !defined(DISABLE_UPDATE_CHECKER)
#include "widgets/updatenotificationwidget.h"
#endif

#define MOUSE_DISTANCE_TO_START_MOVING 3

auto const MOUSE_WHEEL_TRESHOLD = 60;

// CaptureWidget is the main component used to capture the screen. It contains
// an area of selection with its respective buttons.

// enableSaveWindow

CaptureWidget::CaptureWidget(const CaptureRequest& req,
                             bool fullScreen,
                             QWidget* parent)
  : QWidget(parent)
  , m_toolSizeByKeyboard(0)
  , m_mouseIsClicked(false)
  , m_captureDone(false)
  , m_previewEnabled(true)
  , m_adjustmentButtonPressed(false)
  , m_configError(false)
  , m_configErrorResolved(false)
#if !defined(DISABLE_UPDATE_CHECKER)
  , m_updateNotificationWidget(nullptr)
#endif
  , m_lastMouseWheel(0)
  , m_activeButton(nullptr)
  , m_activeTool(nullptr)
  , m_activeToolIsMoved(false)
  , m_toolWidget(nullptr)
  , m_panel(nullptr)
  , m_sidePanel(nullptr)
  , m_colorPicker(nullptr)
  , m_selection(nullptr)
  , m_magnifier(nullptr)
  , m_xywhDisplay(false)
  , m_existingObjectIsChanged(false)
  , m_startMove(false)
  , m_clipboardWorkaroundDone(false)

{
    m_undoStack.setUndoLimit(ConfigHandler().undoLimit());
    m_context.circleCount = 1;

    // Base config of the widget
    m_eventFilter = new HoverEventFilter(this);
    connect(m_eventFilter,
            &HoverEventFilter::hoverIn,
            this,
            &CaptureWidget::childEnter);
    connect(m_eventFilter,
            &HoverEventFilter::hoverOut,
            this,
            &CaptureWidget::childLeave);
    connect(&m_xywhTimer, &QTimer::timeout, this, &CaptureWidget::xywhTick);
    // else xywhTick keeps triggering when not needed
    m_xywhTimer.setSingleShot(true);
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_QuitOnClose, false);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    m_opacity = m_config.contrastOpacity();
    m_uiColor = m_config.uiColor();
    m_contrastUiColor = m_config.contrastUiColor();
    setMouseTracking(true);
    initContext(fullScreen, req);

    // Capture desktop windows and cursor snapshot BEFORE showing CaptureWidget
    m_smartDetector = new SmartRegionDetector();
    QPointer<CaptureWidget> selfPtr(this);
    m_smartDetector->setAsyncUpdateCallback([selfPtr]() {
        if (!qApp) {
            return;
        }
        QMetaObject::invokeMethod(
          qApp,
          [selfPtr]() {
              if (selfPtr && selfPtr->m_hoverDetectMode) {
                  selfPtr->updateHoverDetection(
                    selfPtr->mapFromGlobal(QCursor::pos()),
                    QApplication::keyboardModifiers().testFlag(Qt::AltModifier));
              }
          },
          Qt::QueuedConnection);
    });
    m_smartDetector->captureDesktopWindows();
    captureCursorSnapshot();

    ScreenGrabber grabber;
    QScreen* selectedScreen = nullptr;

#if (defined(Q_OS_WIN) || defined(Q_OS_MACOS))
    // Top left of the whole set of screens
    QPoint topLeft(0, 0);
#endif
    if (fullScreen) {
        bool ok = true;
        int preSelectedMonitor;
        if (req.hasSelectedMonitor()) {
            preSelectedMonitor = req.selectedMonitor();
        } else {
            preSelectedMonitor = -1;
        }
        m_context.screenshot =
          grabber.grabEntireDesktop(ok, preSelectedMonitor);
        if (!ok) {
            // Error already logged in ScreenGrabber
            this->close();
        }
        m_rawBaseScreenshot = m_context.screenshot;
        m_context.origScreenshot = m_context.screenshot;

        selectedScreen = grabber.getSelectedScreen();

#if defined(Q_OS_WIN)
#if !defined(FLAMESHOT_DEBUG_CAPTURE)
        setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                       Qt::SubWindow // Hides the taskbar icon
        );
#endif
        // Position the window at the selected screen's position
        // (or the topLeft of all screens if no specific screen was selected)
        if (selectedScreen) {
            move(selectedScreen->geometry().topLeft());
        } else {
            for (QScreen* const screen : QGuiApplication::screens()) {
                QPoint topLeftScreen = screen->geometry().topLeft();

                if (topLeftScreen.x() < topLeft.x()) {
                    topLeft.setX(topLeftScreen.x());
                }
                if (topLeftScreen.y() < topLeft.y()) {
                    topLeft.setY(topLeftScreen.y());
                }
            }
            move(topLeft);
        }
        // On Windows, account for DPR when sizing the window
        QSize windowSize = pixmap().size();
        if (pixmap().devicePixelRatio() > 1.0) {
            windowSize = QSize(pixmap().width() / pixmap().devicePixelRatio(),
                               pixmap().height() / pixmap().devicePixelRatio());
        }
        resize(windowSize);

        if (selectedScreen != nullptr && windowHandle()) {
            windowHandle()->setScreen(selectedScreen);
        }
        m_selectedScreen = selectedScreen;
#elif defined(Q_OS_MACOS)
        if (!ConfigHandler().useNativeFullscreen()) {
            setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                           Qt::Tool);
        }
        QScreen* currentScreen = QGuiAppCurrentScreen().currentScreen();
        move(currentScreen->geometry().x(), currentScreen->geometry().y());
        resize(currentScreen->size());
// LINUX
#else
// Call cmake with -DFLAMESHOT_DEBUG_CAPTURE=ON to enable easier debugging
#if !defined(FLAMESHOT_DEBUG_CAPTURE)
        if (DesktopInfo().waylandDetected()) {
            setWindowFlags(Qt::BypassWindowManagerHint |
                           Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                           Qt::Tool);
        } else {
            // Note: Qt::BypassWindowManagerHint is removed to fix x11 gnome
            // crash. It's needed on Cosmic
            setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                           Qt::Tool);
        }
#endif

        // Always display on the selected screen (not spanning entire desktop)
        if (selectedScreen == nullptr) {
            selectedScreen = QGuiApplication::primaryScreen();
        }
        QRect screenGeom = selectedScreen->geometry();
        move(screenGeom.topLeft());
        resize(screenGeom.size());

        if (selectedScreen != nullptr && windowHandle()) {
            windowHandle()->setScreen(selectedScreen);
        }
        m_selectedScreen = selectedScreen;
        m_selectedScreen = selectedScreen;
#endif
    }

    QVector<QRect> areas;
    if (m_context.fullscreen) {
        // Always display on a single screen, normalized to (0, 0)
        QScreen* screenForAreas = selectedScreen;
        if (!screenForAreas) {
            screenForAreas = QGuiAppCurrentScreen().currentScreen();
        }
        if (!screenForAreas) {
            screenForAreas = QGuiApplication::primaryScreen();
        }
        QRect r = screenForAreas ? screenForAreas->geometry() : QRect();
        r.moveTo(0, 0);
        areas.append(r);
    } else {
        areas.append(rect());
    }

    m_buttonHandler = new ButtonHandler(this);
    m_buttonHandler->updateScreenRegions(areas);
    m_buttonHandler->hide();
    connect(m_buttonHandler,
            &ButtonHandler::ocrButtonClicked,
            this,
            &CaptureWidget::triggerOcrAction);
    connect(m_buttonHandler,
            &ButtonHandler::longCaptureButtonClicked,
            this,
            &CaptureWidget::triggerLongCaptureAction);
    connect(m_buttonHandler,
            &ButtonHandler::recordButtonClicked,
            this,
            &CaptureWidget::triggerRecordAction);
    connect(m_buttonHandler,
            &ButtonHandler::beautifyButtonClicked,
            this,
            &CaptureWidget::triggerBeautifyAction);
    connect(m_buttonHandler,
            &ButtonHandler::lanSendButtonClicked,
            this,
            &CaptureWidget::triggerLanSendAction);
    if (m_buttonHandler->toolbarWidget()) {
        makeChild(m_buttonHandler->toolbarWidget());
    }

    initButtons();
    initSelection(); // button handler must be initialized before
    initShortcuts(); // must be called after initSelection

    // Initialize smart detector & frosted liquid glass backdrop (share 1 RGB32 QImage)
    if (m_rawBaseScreenshot.isNull()) {
        m_rawBaseScreenshot = m_context.screenshot;
    }
    const qreal rawDpr = m_rawBaseScreenshot.devicePixelRatio() > 0.0
                           ? m_rawBaseScreenshot.devicePixelRatio()
                           : 1.0;
    const QImage sharedRawRgb32 =
      m_rawBaseScreenshot.toImage().convertToFormat(QImage::Format_RGB32);
    m_smartDetector->setScreenshotImage(sharedRawRgb32, rawDpr, pos());
    m_blurredBackdrop = LiquidGlass::createBlurredBackdrop(m_rawBaseScreenshot);

    // Modern overlay widgets (secondary property bar, side quick bar, F1 shortcut card)
    m_toolPropertyBar = new ToolPropertyBar(this);
    makeChild(m_toolPropertyBar);
    connect(m_toolPropertyBar,
            &ToolPropertyBar::shapeSwitchRequested,
            this,
            [this](CaptureTool::Type targetType, bool filled) {
                m_context.shapeFilled = filled;
                if (auto* btn = m_buttonsByType.value(targetType, nullptr)) {
                    if (m_activeButton != btn) {
                        setState(btn);
                    } else {
                        syncToolPropertyBar();
                    }
                }
            });
    connect(m_toolPropertyBar,
            &ToolPropertyBar::fillChanged,
            this,
            [this](bool filled) {
                m_context.shapeFilled = filled;
                syncToolPropertyBar();
            });
    connect(m_toolPropertyBar,
            &ToolPropertyBar::toolSizeRequested,
            this,
            [this](int newSize) { setToolSize(newSize); });
    connect(m_toolPropertyBar,
            &ToolPropertyBar::colorRequested,
            this,
            [this](const QColor& c) { setDrawColor(c); });
    connect(m_toolPropertyBar,
            &ToolPropertyBar::moreColorsRequested,
            this,
            [this](const QPoint& globalPos) {
                showColorPicker(mapFromGlobal(globalPos));
            });

    m_sideQuickBar = new SideQuickBar(this);
    makeChild(m_sideQuickBar);
    connect(m_sideQuickBar,
            &SideQuickBar::autoFitClicked,
            this,
            &CaptureWidget::autoFitCurrentSelection);
    connect(m_sideQuickBar,
            &SideQuickBar::selectAllClicked,
            this,
            &CaptureWidget::selectAll);
    connect(m_sideQuickBar,
            &SideQuickBar::toggleCursorClicked,
            this,
            &CaptureWidget::toggleCursorCapture);
    connect(m_sideQuickBar,
            &SideQuickBar::reselectClicked,
            this,
            &CaptureWidget::resetToHoverDetect);

    m_shortcutOverlay = new ShortcutOverlayWidget(this);
    m_shortcutOverlay->repositionInParent();
    m_shortcutOverlay->setVisible(m_config.showHelp());

    if (m_buttonHandler) {
        m_buttonHandler->setGlassBackdrop(m_blurredBackdrop, size());
    }
    if (m_toolPropertyBar) {
        m_toolPropertyBar->setGlassBackdrop(m_blurredBackdrop, size());
    }
    if (m_sideQuickBar) {
        m_sideQuickBar->setGlassBackdrop(m_blurredBackdrop, size());
    }
    if (m_shortcutOverlay) {
        m_shortcutOverlay->setGlassBackdrop(m_blurredBackdrop, size());
    }

    connect(m_buttonHandler,
            &ButtonHandler::toolbarPositionUpdated,
            this,
            [this](const QRect&, bool) { repositionOverlayWidgets(); });

    // init magnify (drawn directly inside CaptureWidget::paintEvent to prevent flicker)
    if (m_config.showMagnifier()) {
        const QImage magRgb32 =
          (m_context.screenshot.cacheKey() == m_rawBaseScreenshot.cacheKey())
            ? sharedRawRgb32
            : m_context.screenshot.toImage().convertToFormat(
                QImage::Format_RGB32);
        const qreal magDpr = m_context.screenshot.devicePixelRatio() > 0.0
                               ? m_context.screenshot.devicePixelRatio()
                               : 1.0;
        m_magnifier = new MagnifierWidget(
          magRgb32, magDpr, m_uiColor, m_config.squareMagnifier(), this);
        m_magnifier->hide();
    }

    // Init color picker
    m_colorPicker = new ColorPicker(this);
    // Init notification widget
    m_notifierBox = new NotifierBox(this);
    initPanel();

    // TODO: Make it more clear why this has moved. In Qt6 some timing related
    // to constructors / connect signals has changed so if initPanel is called
    // after the connect a SEGFAULT occurs
    connect(m_colorPicker,
            &ColorPicker::colorSelected,
            this,
            [this](const QColor& c) {
                m_context.mousePos = mapFromGlobal(QCursor::pos());
                setDrawColor(c);
            });
    m_colorPicker->hide();

    // Init tool size sigslots
    connect(this,
            &CaptureWidget::toolSizeChanged,
            this,
            &CaptureWidget::onToolSizeChanged);

    m_notifierBox->hide();
    connect(m_notifierBox, &NotifierBox::hidden, this, [this]() {
        // Show cursor if it was hidden while adjusting tool size
        updateCursor();
        m_toolSizeByKeyboard = 0;
        onToolSizeChanged(m_context.toolSize);
    });

    m_config.checkAndHandleError();
    if (m_config.hasError()) {
        m_configError = true;
    }
    connect(
      ConfigHandler::getInstance(), &ConfigHandler::error, this, [=, this]() {
          m_configError = true;
          m_configErrorResolved = false;
          OverlayMessage::instance()->update();
      });
    connect(ConfigHandler::getInstance(),
            &ConfigHandler::errorResolved,
            this,
            [=, this]() {
                m_configError = false;
                m_configErrorResolved = true;
                OverlayMessage::instance()->update();
            });

    // OverlayMessage is a child widget, so use widget-local coordinates
    // In fullscreen mode, use the normalized area; otherwise use widget rect
    QRect overlayArea =
      m_context.fullscreen && !areas.isEmpty() ? areas.first() : rect();
    OverlayMessage::init(this, overlayArea);

    initQuitPrompt();

    if (m_hoverDetectMode) {
        updateHoverDetection(mapFromGlobal(QCursor::pos()), false);
    } else if (m_selection && m_selection->isVisible()) {
        repositionOverlayWidgets();
    }

    updateCursor();
}

CaptureWidget::~CaptureWidget()
{
    delete m_smartDetector;
    m_smartDetector = nullptr;
#if defined(Q_OS_MACOS)
    for (QWidget* widget : qApp->topLevelWidgets()) {
        QString className(widget->metaObject()->className());
        if (0 ==
            className.compare(CaptureWidget::staticMetaObject.className())) {
            widget->showNormal();
            widget->hide();
            break;
        }
    }
#endif
    if (m_captureDone) {
        if (m_selection && m_selection->isVisible()) {
            m_context.selection =
              extendedRect(m_selection->geometry().intersected(rect()));
        }
        auto lastRegion = m_selection->geometry();
        const qreal scale = m_context.screenshot.devicePixelRatio();
        lastRegion.setTop(lastRegion.top() * scale);
        lastRegion.setBottom(lastRegion.bottom() * scale);
        lastRegion.setLeft(lastRegion.left() * scale);
        lastRegion.setRight(lastRegion.right() * scale);
        setLastRegion(lastRegion);
        QRect geometry(m_context.selection);
        geometry.setTopLeft(geometry.topLeft() + m_context.widgetOffset);
        Flameshot::instance()->exportCapture(
          pixmap(), geometry, m_context.request);
    } else {
        emit Flameshot::instance()->captureFailed();
    }

    // 显式释放截图大位图并调度守护进程整理空闲内存
    m_rawBaseScreenshot = QPixmap();
    m_blurredBackdrop = QPixmap();
    m_context.screenshot = QPixmap();
    m_context.origScreenshot = QPixmap();
    FlameshotDaemon::scheduleIdleTrim(3000);
}

void CaptureWidget::initButtons()
{
    auto allButtonTypes = CaptureToolButton::getIterableButtonTypes();
    auto visibleButtonTypes = m_config.buttons();
    if ((m_context.request.tasks() == CaptureRequest::NO_TASK) ||
        (m_context.request.tasks() == CaptureRequest::PRINT_GEOMETRY)) {
        allButtonTypes.removeOne(CaptureTool::TYPE_ACCEPT);
        visibleButtonTypes.removeOne(CaptureTool::TYPE_ACCEPT);
    } else {
        // Remove irrelevant buttons from both lists
        for (auto* buttonList : { &allButtonTypes, &visibleButtonTypes }) {
            buttonList->removeOne(CaptureTool::TYPE_SAVE);
            buttonList->removeOne(CaptureTool::TYPE_COPY);
#ifdef ENABLE_IMGUR
            buttonList->removeOne(CaptureTool::TYPE_IMAGEUPLOADER);
#endif
            buttonList->removeOne(CaptureTool::TYPE_OPEN_APP);
            buttonList->removeOne(CaptureTool::TYPE_PIN);
        }
    }
    QVector<CaptureToolButton*> vectorButtons;

    // Add all buttons but hide those that were disabled in the Interface config
    // This will allow keyboard shortcuts for those buttons to work
    for (CaptureTool::Type t : allButtonTypes) {
        auto* b = new CaptureToolButton(t, this);
        b->setColor(m_uiColor);
        b->hide();
        // must be enabled for SelectionWidget's eventFilter to work correctly
        b->setAttribute(Qt::WA_NoMousePropagation);
        makeChild(b);
        m_buttonsByType[t] = b;

        switch (t) {
            case CaptureTool::TYPE_UNDO:
            case CaptureTool::TYPE_REDO:
            case CaptureTool::TYPE_PIN:
            case CaptureTool::TYPE_SELECTION:
            case CaptureTool::TYPE_ACCEPT:
            case CaptureTool::TYPE_EXIT:
            default:
                // 所有工具与动作快捷键均在 CaptureWidget::keyPressEvent 中通过
                // ShortcutMatcher 统一匹配，避免 Windows Shift+数字符号键失效，
                // 并保证文字编辑态不抢占单键字母输入。
                break;
        }

        m_tools[t] = b->tool();

        connect(b->tool(),
                &CaptureTool::requestAction,
                this,
                &CaptureWidget::handleToolSignal);

        if (visibleButtonTypes.contains(t)) {
            connect(b,
                    &CaptureToolButton::pressedButtonLeftClick,
                    this,
                    &CaptureWidget::handleButtonLeftClick);

            if (b->tool()->isSelectable()) {
                connect(b,
                        &CaptureToolButton::pressedButtonRightClick,
                        this,
                        &CaptureWidget::handleButtonRightClick);
            }

            vectorButtons << b;
        }
    }
    m_buttonHandler->setButtons(vectorButtons);
}

void CaptureWidget::handleButtonRightClick(CaptureToolButton* b)
{
    if (!b) {
        return;
    }

    // if button already selected, do not deselect it on right click
    if (!m_activeButton || m_activeButton != b) {
        setState(b);
    }
    if (!m_panel->isVisible()) {
        m_panel->show();
    }
}

void CaptureWidget::handleButtonLeftClick(CaptureToolButton* b)
{
    if (!b) {
        return;
    }
    setState(b);
}

void CaptureWidget::xywhTick()
{
    m_xywhDisplay = false;
    update();
}

void CaptureWidget::onDisplayGridChanged(bool display)
{
    m_displayGrid = display;
    repaint();
}

void CaptureWidget::onGridSizeChanged(int size)
{
    m_gridSize = size;
    repaint();
}

void CaptureWidget::startColorGrab()
{
    if (m_sidePanel) {
        m_sidePanel->startColorGrab();
    }
}

void CaptureWidget::showxywh()
{
    m_xywhDisplay = true;
    update();
    int timeout = m_config.showSelectionGeometryHideTime();
    if (timeout != 0) {
        m_xywhTimer.start(timeout);
    }
}

void CaptureWidget::initHelpMessage()
{
    QList<std::pair<QString, QString>> keyMap;
    keyMap << std::pair(tr("Mouse"), tr("Select screenshot area"));
    using CT = CaptureTool;
    for (auto toolType : { CT::TYPE_ACCEPT, CT::TYPE_SAVE, CT::TYPE_COPY }) {
        if (!m_tools.contains(toolType)) {
            continue;
        }
        auto* tool = m_tools[toolType];
        QString shortcut =
          ConfigHandler().shortcut(QVariant::fromValue(toolType).toString());
        shortcut.replace("Return", "Enter");
        if (!shortcut.isEmpty()) {
            keyMap << std::pair(shortcut, tool->description());
        }
    }
    keyMap << std::pair(tr("Mouse Wheel"), tr("Change tool size"));
    keyMap << std::pair(tr("Right Click"), tr("Show color picker"));
    keyMap << std::pair(ConfigHandler().shortcut("TYPE_TOGGLE_PANEL"),
                        tr("Open side panel"));
    keyMap << std::pair(tr("Esc"), tr("Exit"));

    m_helpMessage = OverlayMessage::compileFromKeyMap(keyMap);
}

QPixmap CaptureWidget::pixmap()
{
    return m_context.selectedScreenshotArea();
}

// Finish whatever the current tool is doing, if there is a current active
// tool.
bool CaptureWidget::commitCurrentTool()
{
    if (m_activeTool) {
        processPixmapWithTool(&m_context.screenshot, m_activeTool);
        if (m_activeTool->isValid() && !m_activeTool->editMode() &&
            m_toolWidget) {
            pushToolToStack();
        }
        if (m_toolWidget) {
            m_toolWidget->update();
        }
        releaseActiveTool();
        return true;
    }
    return false;
}

void CaptureWidget::initQuitPrompt()
{
    m_quitPrompt = new QMessageBox;
    makeChild(m_quitPrompt);

    QString baseSheet = "QDialog { background-color: %1; }"
                        "QLabel, QCheckBox { color: %2 }"
                        "QPushButton { background-color: %1; color: %2 }";
    QColor text = ColorUtils::colorIsDark(m_uiColor) ? Qt::white : Qt::black;
    QString styleSheet = baseSheet.arg(m_uiColor.name(), text.name());

    m_quitPrompt->setStyleSheet(styleSheet);
    m_quitPrompt->setWindowTitle(tr("Quit Capture"));
    m_quitPrompt->setText(tr("Are you sure you want to quit capture?"));
    m_quitPrompt->setIcon(QMessageBox::Icon::Question);
    m_quitPrompt->setStandardButtons(QMessageBox::Yes | QMessageBox::No);
    m_quitPrompt->setDefaultButton(QMessageBox::No);

    auto* check = new QCheckBox(tr("Do not show this again"));
    m_quitPrompt->setCheckBox(check);

    // Call show() first, otherwise the correct geometry cannot be fetched
    // for centering the window on the screen
    m_quitPrompt->show();
    QRect position = m_quitPrompt->frameGeometry();
    QScreen* currentScreen = QGuiAppCurrentScreen().currentScreen();
    position.moveCenter(currentScreen->availableGeometry().center());
    m_quitPrompt->move(position.topLeft());
    m_quitPrompt->hide();

    QObject::connect(check, &QCheckBox::clicked, this, [](bool checked) {
        ConfigHandler().setShowQuitPrompt(!checked);
    });
}

bool CaptureWidget::promptQuit()
{
    return m_quitPrompt->exec() == QMessageBox::Yes;
}

void CaptureWidget::deleteToolWidgetOrClose()
{
    if (m_toolWidget) {
        // 文字输入中按 Esc 先退出编辑框，避免误丢整张截图
        m_toolWidget->hide();
        delete m_toolWidget;
        m_toolWidget = nullptr;
        return;
    }

    if (m_config.showQuitPrompt()) {
        if (m_quitPrompt->isHidden() && promptQuit()) {
            close();
        }
    } else {
        close();
    }
}

void CaptureWidget::releaseActiveTool()
{
    if (m_activeTool) {
        if (m_activeTool->editMode()) {
            // Object shouldn't be deleted here because it is in the undo/redo
            // stack, just set current pointer to null
            m_activeTool->setEditMode(false);
            if (m_activeTool->isChanged()) {
                pushObjectsStateToUndoStack();
            }
        } else {
            delete m_activeTool;
        }
        m_activeTool = nullptr;
    }
    if (m_toolWidget) {
        m_toolWidget->hide();
        delete m_toolWidget;
        m_toolWidget = nullptr;
    }
}

void CaptureWidget::uncheckActiveTool()
{
    // uncheck active tool
    m_panel->setToolWidget(nullptr);
    m_activeButton->setColor(m_uiColor);
    updateTool(activeButtonTool());
    m_activeButton = nullptr;
    releaseActiveTool();
    updateSelectionState();
    updateCursor();
    syncToolPropertyBar();
}

void CaptureWidget::closeEvent(QCloseEvent* event)
{
#if !(defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    /* GNOME copy problem workaround, copy
       operation seems to work only when there
       is a visible window to retrieve the
       data from. On GNOME, the GUI should
       handle the copy operation, not the
       daemon.
    */
    const bool copyRequested =
      (m_context.request.tasks() & CaptureRequest::COPY);

    if (m_captureDone && copyRequested) {
        DesktopInfo desktopInfo;
        const bool needGnomeWorkaround =
          desktopInfo.waylandDetected() &&
          desktopInfo.windowManager() == DesktopInfo::GNOME;

        if (needGnomeWorkaround && !m_clipboardWorkaroundDone) {
            event->ignore();
            m_clipboardWorkaroundDone = true;
            m_context.request.removeTask(CaptureRequest::COPY);
            AbstractLogger::info()
              << "GNOME Wayland detected; keeping capture window alive until "
                 "clipboard data is fetched.";
            saveToClipboardGnomeWorkaround(pixmap(), this);
            return;
        }
    }
#endif

    QWidget::closeEvent(event);
}

void CaptureWidget::paintEvent(QPaintEvent* paintEvent)
{
    Q_UNUSED(paintEvent)
    QPainter painter(this);
    if (!painter.isActive()) {
        return;
    }
    enum XywhPosition
    {
        xywh_none = 0,
        xywh_top_left = 1,
        xywh_bottom_left = 2,
        xywh_top_right = 3,
        xywh_bottom_right = 4,
        xywh_center = 5
    };
    XywhPosition position =
      static_cast<XywhPosition>(m_config.showSelectionGeometry());
    /* QPainter::save and restore is somewhat costly so we try to guess
       if we need to do it here. What that means is that if you add
       anything to the paintEvent and want to save/restore you should
       add a test to the below if statement -- also if you change
       any of the conditions that current trigger it you'll need to change here,
       too
    */
    bool save = false;
    if (m_xywhDisplay ||                           // clause 1: xywh display
        m_displayGrid ||                           // clause 2: display grid
        (m_activeTool && m_mouseIsClicked) ||      // clause 3: tool/click
        (m_previewEnabled && activeButtonTool() && // clause 4: mouse preview
         m_activeButton->tool()->showMousePreview())) {
        painter.save();
        save = true;
    }
    painter.drawPixmap(0, 0, m_context.screenshot);
    if (m_selection && m_xywhDisplay) {
        const QRect& selection = m_selection->geometry().normalized();
        const qreal scale = m_context.screenshot.devicePixelRatio();
        QRect xybox;
        QFontMetrics fm = painter.fontMetrics();

        QString xy =
          QString("%1x%2+%3+%4")
            .arg(QString::number(static_cast<int>(selection.width() * scale)),
                 QString::number(static_cast<int>(selection.height() * scale)),
                 QString::number(static_cast<int>(selection.left() * scale)),
                 QString::number(static_cast<int>(selection.top() * scale)));

        xybox = fm.boundingRect(xy);
        // the small numbers here are just margins so the text doesn't
        // smack right up to the box; they aren't critical and the box
        // size itself is tied to the font metrics
        xybox.adjust(0, 0, 10, 12);
        // in anticipation of making the position adjustable
        int x0, y0;
        // Move these to header

        switch (position) {
            case xywh_top_left:
                x0 = selection.left();
                y0 = selection.top();
                break;
            case xywh_bottom_left:
                x0 = selection.left();
                y0 = selection.bottom() - xybox.height();
                break;
            case xywh_top_right:
                x0 = selection.right() - xybox.width();
                y0 = selection.top();
                break;
            case xywh_bottom_right:
                x0 = selection.right() - xybox.width();
                y0 = selection.bottom() - xybox.height();
                break;
            case xywh_center:
            default:
                x0 = selection.left() + (selection.width() - xybox.width()) / 2;
                y0 =
                  selection.top() + (selection.height() - xybox.height()) / 2;
        }

        QColor uicolor = m_uiColor;
        uicolor.setAlpha(200);
        painter.fillRect(
          x0, y0, xybox.width(), xybox.height(), QBrush(uicolor));
        painter.setPen(ColorUtils::colorIsDark(uicolor) ? Qt::white
                                                        : Qt::black);
        painter.drawText(x0,
                         y0,
                         xybox.width(),
                         xybox.height(),
                         Qt::AlignVCenter | Qt::AlignHCenter,
                         xy);
    }

    if (m_displayGrid) {
        QColor uicolor = m_uiColor;
        uicolor.setAlpha(100);
        painter.setPen(uicolor);
        painter.setBrush(QBrush(uicolor));

        const auto scale{ m_context.screenshot.devicePixelRatio() };
        auto topLeft = mapToGlobal(m_context.selection.topLeft() / scale);
        topLeft.rx() -= topLeft.x() % m_gridSize;
        topLeft.ry() -= topLeft.y() % m_gridSize;
        topLeft = mapFromGlobal(topLeft);

        const auto step{ m_gridSize / scale };
        const auto radius{ 1 * scale };

        for (int y = topLeft.y(); y < m_context.selection.bottom() / scale;
             y += step) {
            for (int x = topLeft.x(); x < m_context.selection.right() / scale;
                 x += step) {
                painter.drawEllipse(x, y, radius, radius);
            }
        }
    }

    if (m_activeTool && m_mouseIsClicked) {
        m_activeTool->process(painter, m_context.screenshot);
    } else if (m_previewEnabled && activeButtonTool() &&
               m_activeButton->tool()->showMousePreview()) {
        m_activeButton->tool()->paintMousePreview(painter, m_context);
    }
    if (save)
        painter.restore();
    // draw inactive region
    drawInactiveRegion(&painter);

    // Draw cyber-HUD hover-detection highlight box
    if (m_hoverDetectMode && !m_hoverRect.isNull()) {
        painter.save();
        const auto pal = LiquidGlass::currentPalette();
        const QRectF hb = QRectF(m_hoverRect).adjusted(0.5, 0.5, -0.5, -0.5);
        painter.setBrush(Qt::NoBrush);
        QColor halo = pal.accent;
        halo.setAlpha(72);
        painter.setPen(
          QPen(halo, 3.0, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        painter.drawRect(hb);
        painter.setPen(
          QPen(pal.accent, 1.6, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        painter.drawRect(hb);

        const qreal arm =
          std::min(12.0, std::min(hb.width(), hb.height()) * 0.25);
        painter.setPen(
          QPen(pal.accentHover, 2.4, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        const qreal l = hb.left(), t = hb.top(), r = hb.right(), b = hb.bottom();
        painter.drawPolyline(
          QPolygonF({ QPointF(l, t + arm), QPointF(l, t), QPointF(l + arm, t) }));
        painter.drawPolyline(
          QPolygonF({ QPointF(r - arm, t), QPointF(r, t), QPointF(r, t + arm) }));
        painter.drawPolyline(
          QPolygonF({ QPointF(l, b - arm), QPointF(l, b), QPointF(l + arm, b) }));
        painter.drawPolyline(
          QPolygonF({ QPointF(r - arm, b), QPointF(r, b), QPointF(r, b - arm) }));
        painter.restore();
    }

    // Always draw modern top-left dimension & coordinate pill for active region
    const QRect activeRect =
      m_hoverDetectMode
        ? m_hoverRect
        : (m_selection && m_selection->isVisible()
             ? m_selection->geometry().normalized()
             : QRect());
    if (!activeRect.isEmpty()) {
        drawDimensionBadge(painter, activeRect);
    }

    // Draw pixel magnifier card directly in the same double-buffered paint pass
    if (isMagnifierActive()) {
        if (m_selection && m_selection->isVisible() && !m_hoverDetectMode) {
            m_magnifier->setHasSelection(true);
            m_magnifier->setSelectionOrigin(m_selection->geometry().topLeft());
        } else {
            m_magnifier->setHasSelection(false);
        }
        m_magnifier->paintOverlay(painter, m_context.mousePos, size());
    }

    if (!isActiveWindow()) {
        drawErrorMessage(
          QStringLiteral("AuraPin 失去焦点，点击画面任意处恢复快捷键响应"),
          &painter);
    } else if (m_configError) {
        drawErrorMessage(ConfigHandler().errorMessage(), &painter);
    } else if (m_configErrorResolved) {
        drawErrorMessage(tr("Configuration error resolved. Launch `flameshot "
                            "gui` again to apply it."),
                         &painter);
    }
}

void CaptureWidget::showColorPicker(const QPoint& pos)
{
    // Try to select new object if current pos out of active object
    auto toolItem = activeToolObject();
    if (!toolItem || (toolItem && !toolItem->boundingRect().contains(pos))) {
        selectToolItemAtPos(pos);
    }

    // save current state for undo/redo stack
    if (m_panel->activeLayerIndex() >= 0) {
        m_captureToolObjectsBackup = m_captureToolObjects;
    }

    // Call color picker
    m_colorPicker->move(pos.x() - m_colorPicker->width() / 2,
                        pos.y() - m_colorPicker->height() / 2);
    m_colorPicker->raise();
    m_colorPicker->show();
}

bool CaptureWidget::startDrawObjectTool(const QPoint& pos)
{
    if (activeButtonToolType() != CaptureTool::NONE &&
        activeButtonToolType() != CaptureTool::TYPE_MOVESELECTION) {
        if (commitCurrentTool()) {
            return false;
        }
        m_activeTool = m_activeButton->tool()->copy(this);

        connect(this,
                &CaptureWidget::colorChanged,
                m_activeTool,
                &CaptureTool::onColorChanged);
        connect(this,
                &CaptureWidget::toolSizeChanged,
                m_activeTool,
                &CaptureTool::onSizeChanged);
        connect(m_activeTool,
                &CaptureTool::requestAction,
                this,
                &CaptureWidget::handleToolSignal);

        m_context.mousePos = m_displayGrid ? snapToGrid(pos) : pos;
        m_activeTool->drawStart(m_context);

        return true;
    }
    return false;
}

void CaptureWidget::pushObjectsStateToUndoStack()
{
    m_undoStack.push(new ModificationCommand(
      this, m_captureToolObjects, m_captureToolObjectsBackup));
    m_captureToolObjectsBackup.clear();
}

int CaptureWidget::selectToolItemAtPos(const QPoint& pos)
{
    // Try to select existing tool, "-1" - no active tool
    int activeLayerIndex = -1;
    auto selectionMouseSide = m_selection->getMouseSide(pos);
    if (m_activeButton.isNull() &&
        m_captureToolObjects.captureToolObjects().size() > 0 &&
        (selectionMouseSide == SelectionWidget::NO_SIDE ||
         selectionMouseSide == SelectionWidget::CENTER)) {
        auto toolItem = activeToolObject();
        if (!toolItem ||
            (toolItem && !toolItem->boundingRect().contains(pos))) {
            activeLayerIndex = m_captureToolObjects.find(pos, size());
            int oldToolSize = m_context.toolSize;
            m_panel->setActiveLayer(activeLayerIndex);
            drawObjectSelection();
            if (oldToolSize != m_context.toolSize) {
                emit toolSizeChanged(m_context.toolSize);
            }
        }
    }
    return activeLayerIndex;
}

void CaptureWidget::mousePressEvent(QMouseEvent* e)
{
    activateWindow();
    m_startMove = false;
    m_startMovePos = QPoint();
    m_mousePressedPos = e->pos();
    m_activeToolOffsetToMouseOnStart = QPoint();
    if (m_colorPicker->isVisible()) {
        updateCursor();
        return;
    }

    if (m_hoverDetectMode) {
        if (e->button() == Qt::RightButton) {
            close();
            return;
        } else if (e->button() == Qt::LeftButton) {
            m_mouseIsClicked = true;
            m_pressedHoverRect = m_hoverRect;
            return;
        }
    }

    // reset object selection if capture area selection is active
    if (m_selection->getMouseSide(e->pos()) != SelectionWidget::CENTER) {
        m_panel->setActiveLayer(-1);
    }
    if (e->button() == Qt::RightButton) {
        if (m_activeTool && m_activeTool->editMode()) {
            return;
        }
        showColorPicker(m_mousePressedPos);
        return;
    } else if (e->button() == Qt::LeftButton) {
        m_mouseIsClicked = true;

        // Click using a tool excluding tool MOVE
        if (startDrawObjectTool(m_mousePressedPos)) {
            // return if success
            return;
        }
    }

    // Commit current tool if it has edit widget and mouse click is outside
    // of it
    if (m_toolWidget && !m_toolWidget->geometry().contains(e->pos())) {
        commitCurrentTool();
        m_panel->setToolWidget(nullptr);
        drawToolsData();
        updateLayersPanel();
    }

    selectToolItemAtPos(m_mousePressedPos);
    updateSelectionState();
    updateCursor();
}

void CaptureWidget::mouseDoubleClickEvent(QMouseEvent* event)
{
    int activeLayerIndex = m_panel->activeLayerIndex();
    if (activeLayerIndex != -1) {
        // Start object editing
        auto activeTool = m_captureToolObjects.at(activeLayerIndex);
        if (activeTool && activeTool->type() == CaptureTool::TYPE_TEXT) {
            updateLayersPanel();
            m_activeTool = m_captureToolObjects.at(activeLayerIndex);
            m_mouseIsClicked = false;
            m_context.mousePos = *m_activeTool->pos();
            m_captureToolObjectsBackup = m_captureToolObjects;
            m_activeTool->setEditMode(true);
            drawToolsData();
            handleToolSignal(CaptureTool::REQ_ADD_CHILD_WIDGET);
            if (!m_activeTool.isNull()) {
                m_panel->setToolWidget(m_activeTool->configurationWidget());
            }
        }
    } else if (m_hoverDetectMode && event->button() == Qt::LeftButton) {
        const QRect target =
          !m_pressedHoverRect.isEmpty() ? m_pressedHoverRect : m_hoverRect;
        m_pressedHoverRect = QRect();
        if (!target.isEmpty()) {
            lockHoverSelection(target);
            copyActiveSelectionAndClose();
        }
    } else if (m_selection->geometry().contains(event->pos())) {
        if ((event->button() == Qt::LeftButton) &&
            (m_config.copyOnDoubleClick())) {
            copyActiveSelectionAndClose();
        }
    }
}

void CaptureWidget::mouseMoveEvent(QMouseEvent* e)
{
    const QPoint prevMousePos = m_context.mousePos;
    m_context.mousePos = e->pos();

    if (m_hoverDetectMode) {
        if (m_mouseIsClicked && (e->buttons() & Qt::LeftButton)) {
            const int dragThreshold =
              std::max(8, QApplication::startDragDistance());
            if ((e->pos() - m_mousePressedPos).manhattanLength() >
                dragThreshold) {
                // Transition smoothly from hover detection to manual drag selection
                m_hoverDetectMode = false;
                m_hoverRect = QRect();
                m_pressedHoverRect = QRect();
                m_hoverCandidates.clear();
                m_selection->beginSelectionDragAt(m_mousePressedPos);
            }
            return;
        }
        const QRect prevHover = m_hoverRect;
        updateHoverDetection(e->pos(), e->modifiers() & Qt::AltModifier);
        if (m_hoverRect != prevHover ||
            (isMagnifierActive() && m_context.mousePos != prevMousePos)) {
            update();
        }
        updateCursor();
        return;
    }

    if (isMagnifierActive() && m_context.mousePos != prevMousePos) {
        update();
    }
    if (e->buttons() != Qt::LeftButton) {
        updateTool(activeButtonTool());
        updateCursor();
        return;
    }

    // The rest assumes that left mouse button is clicked
    if (!m_activeButton && m_panel->activeLayerIndex() >= 0) {
        // Move existing object
        if (!m_startMove) {
            // Check for the minimal offset to start moving an object
            if (m_startMovePos.isNull()) {
                m_startMovePos = e->pos();
            }
            if ((e->pos() - m_startMovePos).manhattanLength() >
                MOUSE_DISTANCE_TO_START_MOVING) {
                m_startMove = true;
            }
        }
        if (m_startMove) {
            QPointer<CaptureTool> activeTool =
              m_captureToolObjects.at(m_panel->activeLayerIndex());
            if (m_activeToolOffsetToMouseOnStart.isNull()) {
                setCursor(Qt::ClosedHandCursor);
                m_activeToolOffsetToMouseOnStart =
                  e->pos() - *activeTool->pos();
            }
            if (!m_activeToolIsMoved) {
                // save state before movement for undo stack
                m_captureToolObjectsBackup = m_captureToolObjects;
            }
            m_activeToolIsMoved = true;
            // update the old region of the selection, margins are added to
            // ensure selection outline is updated too
            update(paddedUpdateRect(activeTool->boundingRect()));
            activeTool->move(e->pos() - m_activeToolOffsetToMouseOnStart);
            drawToolsData();
        }
    } else if (m_activeTool) {
        // drawing with a tool
        if (m_adjustmentButtonPressed) {
            m_activeTool->drawMoveWithAdjustment(e->pos());
        } else {
            m_activeTool->drawMove(m_displayGrid ? snapToGrid(e->pos())
                                                 : e->pos());
        }
        // update drawing object
        updateTool(m_activeTool);
        // Hides the buttons under the mouse. If the mouse leaves, it shows
        // them.
        if (m_buttonHandler->buttonsAreInside()) {
            const bool containsMouse =
              m_buttonHandler->contains(m_context.mousePos);
            if (containsMouse) {
                m_buttonHandler->hide();
            } else if (m_selection->isVisible()) {
                m_buttonHandler->show();
            }
        }
    }
    updateCursor();
}

void CaptureWidget::mouseReleaseEvent(QMouseEvent* e)
{
    if (m_hoverDetectMode) {
        if (e->button() == Qt::LeftButton && m_mouseIsClicked) {
            m_mouseIsClicked = false;
            const QRect target =
              !m_pressedHoverRect.isEmpty() ? m_pressedHoverRect : m_hoverRect;
            m_pressedHoverRect = QRect();
            if (!target.isEmpty()) {
                lockHoverSelection(target);
            }
        }
        return;
    }

    if (e->button() == Qt::LeftButton && m_colorPicker->isVisible()) {
        // Color picker
        if (m_colorPicker->isVisible() && m_panel->activeLayerIndex() >= 0 &&
            m_context.color.isValid()) {
            pushObjectsStateToUndoStack();
        }
        m_colorPicker->setNewColor();
        m_colorPicker->hide();
        if (!m_context.color.isValid()) {
            m_context.color = ConfigHandler().drawColor();
            m_panel->show();
        }
    } else if (m_mouseIsClicked) {
        if (m_activeTool) {
            // end draw/edit
            m_activeTool->drawEnd(m_context.mousePos);
            if (m_activeTool->isValid()) {
                pushToolToStack();
            } else if (!m_toolWidget) {
                releaseActiveTool();
            }
        } else {
            if (m_activeToolIsMoved) {
                m_activeToolIsMoved = false;
                pushObjectsStateToUndoStack();
            }
        }
    }
    m_mouseIsClicked = false;
    m_activeToolIsMoved = false;

    updateSelectionState();
    updateCursor();
}

/**
 * Was updateThickness.
 * - Update tool mouse preview
 * - Show notifier box displaying the new thickness
 * - Update selected object thickness
 */
void CaptureWidget::setToolSize(int size)
{
    int oldSize = m_context.toolSize;
    m_context.toolSize = qBound(1, size, maxToolSize);
    updateTool(activeButtonTool());

    QScreen* topLeftScreen = QGuiAppCurrentScreen().currentScreen();
    QPoint topLeft(0, 0);
    if (topLeftScreen) {
        topLeft = topLeftScreen->geometry().topLeft();
    } else {
        QScreen* primary = QGuiApplication::primaryScreen();
        if (primary) {
            topLeft = primary->geometry().topLeft();
        }
    }
    int offset = m_notifierBox->width() / 4;
    m_notifierBox->move(mapFromGlobal(topLeft) + QPoint(offset, offset));
    m_notifierBox->showMessage(QString::number(m_context.toolSize));

    if (m_context.toolSize != oldSize) {
        emit toolSizeChanged(m_context.toolSize);
    }
}

void CaptureWidget::keyPressEvent(QKeyEvent* e)
{
    if (e->key() == Qt::Key_Shift && e->modifiers() == Qt::ShiftModifier) {
        m_shiftPressedAlone = true;
    } else {
        m_shiftPressedAlone = false;
    }

    if (e->key() == Qt::Key_Escape) {
        deleteToolWidgetOrClose();
        e->accept();
        return;
    }

    const bool textEditing =
      (m_toolWidget != nullptr) || (m_activeTool && m_activeTool->editMode());

    if (!textEditing) {
        // Alt toggles visual-only detection immediately in hover mode
        if (m_hoverDetectMode && e->key() == Qt::Key_Alt && !e->isAutoRepeat()) {
            updateHoverDetection(mapFromGlobal(QCursor::pos()), true);
        }

        ConfigHandler cfg;

        // 全部可自定义的非文字编辑期动作统一由此匹配，避免单键干扰文字工具输入
        if (ShortcutMatcher::matches(e, cfg.shortcut(QStringLiteral("TYPE_EXIT")))) {
            close();
            return;
        }
        if (ShortcutMatcher::matches(
              e, cfg.shortcut(QStringLiteral("TYPE_TOGGLE_SHORTCUT_HELP")))) {
            toggleShortcutOverlay();
            return;
        }
        if (ShortcutMatcher::matches(
              e, cfg.shortcut(QStringLiteral("TYPE_CLEAR_ANNOTATIONS")))) {
            clearAllAnnotations();
            return;
        }
        if (ShortcutMatcher::matches(
              e, cfg.shortcut(QStringLiteral("TYPE_TOGGLE_PANEL")))) {
            togglePanel();
            return;
        }
        if (ShortcutMatcher::matches(
              e, cfg.shortcut(QStringLiteral("TYPE_GRAB_COLOR")))) {
            if (m_hoverDetectMode && !m_hoverRect.isEmpty()) {
                lockHoverSelection(m_hoverRect);
            }
            startColorGrab();
            return;
        }
        if (ShortcutMatcher::matches(e, cfg.shortcut(QStringLiteral("TYPE_PIN")))) {
            triggerPinAction();
            return;
        }
        if (ShortcutMatcher::matches(
              e, cfg.shortcut(QStringLiteral("TYPE_SELECTION")))) {
            triggerShapeTool();
            return;
        }
        if (ShortcutMatcher::matches(e, cfg.shortcut(QStringLiteral("TYPE_OCR")))) {
            triggerOcrAction();
            return;
        }
        if (ShortcutMatcher::matches(
              e, cfg.shortcut(QStringLiteral("TYPE_TOGGLE_CURSOR")))) {
            toggleCursorCapture();
            return;
        }
        if (isMagnifierActive() &&
            ShortcutMatcher::matches(
              e, cfg.shortcut(QStringLiteral("TYPE_COPY_COLOR")))) {
            const QString colorStr = m_magnifier->currentColorString();
            QApplication::clipboard()->setText(colorStr);
            if (m_notifierBox) {
                m_notifierBox->move(mapFromGlobal(QCursor::pos()) +
                                    QPoint(16, -24));
                m_notifierBox->showMessage(
                  QStringLiteral("已复制 %1").arg(colorStr));
            }
            GlassToast::showMessage(QStringLiteral("已复制颜色 %1").arg(colorStr));
            return;
        }
        if (isMagnifierActive() &&
            ShortcutMatcher::matches(
              e, cfg.shortcut(QStringLiteral("TYPE_TOGGLE_COORD_MODE")))) {
            m_magnifier->toggleCoordMode();
            update();
            return;
        }
        const bool acceptMatched =
          ShortcutMatcher::matches(
            e, cfg.shortcut(QStringLiteral("TYPE_ACCEPT"))) ||
          (e->key() == Qt::Key_Enter &&
           (e->modifiers() & ~Qt::KeypadModifier) == Qt::NoModifier);
        if (acceptMatched) {
            if (m_hoverDetectMode && !m_hoverRect.isEmpty()) {
                lockHoverSelection(m_hoverRect);
            }
            if (m_selection && m_selection->isVisible()) {
                if (auto* acceptBtn =
                      m_buttonsByType.value(CaptureTool::TYPE_ACCEPT, nullptr)) {
                    setState(acceptBtn);
                } else {
                    copyActiveSelectionAndClose();
                }
            }
            return;
        }
        if (ShortcutMatcher::matches(
              e, cfg.shortcut(QStringLiteral("TYPE_AUTO_FIT")))) {
            if (m_hoverDetectMode && !m_hoverRect.isEmpty()) {
                lockHoverSelection(m_hoverRect);
            }
            if (!m_hoverDetectMode && m_selection && m_selection->isVisible()) {
                autoFitCurrentSelection();
            }
            return;
        }
        if (ShortcutMatcher::matches(
              e, cfg.shortcut(QStringLiteral("TYPE_LONG_CAPTURE")))) {
            triggerLongCaptureAction();
            return;
        }
        if (ShortcutMatcher::matches(
              e, cfg.shortcut(QStringLiteral("TYPE_RECORD_SCREEN")))) {
            triggerRecordAction();
            return;
        }
        if (ShortcutMatcher::matches(
              e, cfg.shortcut(QStringLiteral("TYPE_BEAUTIFY")))) {
            triggerBeautifyAction();
            return;
        }
        if (ShortcutMatcher::matches(
              e, cfg.shortcut(QStringLiteral("TYPE_LAN_SEND")))) {
            triggerLanSendAction();
            return;
        }

        // 统一匹配工具栏动作与标注绘制工具（含 Shift+2..8 及自定义单键）
        for (auto it = m_buttonsByType.cbegin(); it != m_buttonsByType.cend();
             ++it) {
            const CaptureTool::Type toolType = it.key();
            if (toolType == CaptureTool::TYPE_UNDO ||
                toolType == CaptureTool::TYPE_REDO ||
                toolType == CaptureTool::TYPE_PIN ||
                toolType == CaptureTool::TYPE_SELECTION ||
                toolType == CaptureTool::TYPE_ACCEPT ||
                toolType == CaptureTool::TYPE_EXIT) {
                continue;
            }
            CaptureToolButton* btn = it.value();
            if (!btn) {
                continue;
            }
            const QString sc =
              cfg.shortcut(QVariant::fromValue(toolType).toString());
            if (!ShortcutMatcher::matches(e, sc)) {
                continue;
            }
            const bool sizeAdjust =
              (toolType == CaptureTool::TYPE_SIZEINCREASE ||
               toolType == CaptureTool::TYPE_SIZEDECREASE);
            if (m_hoverDetectMode && !sizeAdjust) {
                if (m_hoverRect.isEmpty()) {
                    return;
                }
                lockHoverSelection(m_hoverRect);
            }
            setState(btn);
            return;
        }

        // W / A / S / D: move cursor (hover) or nudge/resize locked selection
        if (e->key() == Qt::Key_W || e->key() == Qt::Key_A ||
            e->key() == Qt::Key_S || e->key() == Qt::Key_D) {
            const bool noMod = (e->modifiers() == Qt::NoModifier);
            const bool shiftOnly = (e->modifiers() == Qt::ShiftModifier);
            if (noMod || shiftOnly) {
                if (m_hoverDetectMode) {
                    QPoint delta(0, 0);
                    if (e->key() == Qt::Key_W)
                        delta.setY(-1);
                    else if (e->key() == Qt::Key_S)
                        delta.setY(1);
                    else if (e->key() == Qt::Key_A)
                        delta.setX(-1);
                    else if (e->key() == Qt::Key_D)
                        delta.setX(1);
                    QCursor::setPos(QCursor::pos() + delta);
                    const QPoint localPos = mapFromGlobal(QCursor::pos());
                    m_context.mousePos = localPos;
                    updateHoverDetection(localPos, false);
                    update();
                    return;
                } else if (m_selection && m_selection->isVisible() &&
                           !m_activeButton) {
                    if (shiftOnly) {
                        if (e->key() == Qt::Key_W)
                            m_selection->resizeUp();
                        else if (e->key() == Qt::Key_S)
                            m_selection->resizeDown();
                        else if (e->key() == Qt::Key_A)
                            m_selection->resizeLeft();
                        else if (e->key() == Qt::Key_D)
                            m_selection->resizeRight();
                    } else {
                        if (e->key() == Qt::Key_W)
                            m_selection->moveUp();
                        else if (e->key() == Qt::Key_S)
                            m_selection->moveDown();
                        else if (e->key() == Qt::Key_A)
                            m_selection->moveLeft();
                        else if (e->key() == Qt::Key_D)
                            m_selection->moveRight();
                    }
                    return;
                }
            }
        }
    }

    // If the key is a digit, change the tool size
    bool ok;
    int digit = e->text().toInt(&ok);
    if (ok && ((e->modifiers() == Qt::NoModifier) ||
               e->modifiers() == Qt::KeypadModifier)) { // digit received
        m_toolSizeByKeyboard = 10 * m_toolSizeByKeyboard + digit;
        setToolSize(m_toolSizeByKeyboard);
        if (m_context.toolSize != m_toolSizeByKeyboard) {
            // The tool size was out of range and was clipped by setToolSize
            m_toolSizeByKeyboard = 0;
        }
    } else {
        m_toolSizeByKeyboard = 0;
    }

    if (!m_selection->isVisible()) {
        return;
    } else if (e->key() == Qt::Key_Control) {
        m_adjustmentButtonPressed = true;
        updateCursor();
    } else if (e->key() == Qt::Key_Enter) {
        // Make no difference for Return and Enter keys
        QCoreApplication::postEvent(
          this,
          new QKeyEvent(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier));
    }
}

void CaptureWidget::keyReleaseEvent(QKeyEvent* e)
{
    if (e->key() == Qt::Key_Shift && m_shiftPressedAlone) {
        m_shiftPressedAlone = false;
        if (isMagnifierActive()) {
            m_magnifier->cycleColorFormat();
            update();
        }
    } else if (e->key() == Qt::Key_Alt && m_hoverDetectMode && !e->isAutoRepeat()) {
        updateHoverDetection(mapFromGlobal(QCursor::pos()), false);
        update();
    } else if (e->key() == Qt::Key_Control) {
        m_adjustmentButtonPressed = false;
        updateCursor();
    }
}

void CaptureWidget::wheelEvent(QWheelEvent* e)
{
    // In hover detect mode, scroll wheel switches candidate hierarchy levels
    if (m_hoverDetectMode && !m_hoverCandidates.isEmpty()) {
        const int dy = e->angleDelta().y();
        if (dy != 0) {
            if (dy > 0) {
                m_hoverCandidateIndex =
                  (m_hoverCandidateIndex + 1) % m_hoverCandidates.size();
            } else {
                m_hoverCandidateIndex =
                  (m_hoverCandidateIndex - 1 + m_hoverCandidates.size()) %
                  m_hoverCandidates.size();
            }
            m_hoverRect = m_hoverCandidates.at(m_hoverCandidateIndex);
            update();
        }
        return;
    }
    /* Mouse scroll usually gives value 120, not more or less, just how many
     * times.
     * Touchpad gives the value 2 or more (usually 2-8), it doesn't give
     * too big values like mouse wheel on normal scrolling, so it is almost
     * impossible to scroll. It's easier to calculate number of requests and do
     * not accept events faster that one in 200ms.
     * */
    int toolSizeOffset = 0;
    if (qAbs(e->angleDelta().y()) >= MOUSE_WHEEL_TRESHOLD) {
        auto const delta =
          qMax(qMin(e->angleDelta().y() / MOUSE_WHEEL_TRESHOLD, 1), -1);
        if (activeButtonTool() &&
            activeButtonTool()->handleMouseWheelEvent(
              delta, m_adjustmentButtonPressed, m_context)) {
            this->repaint();
            return;
        }
        toolSizeOffset = delta;
    } else {
        // touchpad scroll
        qint64 current = QDateTime::currentMSecsSinceEpoch();
        if ((current - m_lastMouseWheel) > 200) {
            if (e->angleDelta().y() > 0) {
                toolSizeOffset = 1;
            } else if (e->angleDelta().y() < 0) {
                toolSizeOffset = -1;
            }
            m_lastMouseWheel = current;
        } else {
            return;
        }
    }

    setToolSize(m_context.toolSize + toolSizeOffset);
}

void CaptureWidget::resizeEvent(QResizeEvent* e)
{
    QWidget::resizeEvent(e);
    m_context.widgetOffset = mapToGlobal(QPoint(0, 0));
    if (!m_context.fullscreen) {
        m_panel->setFixedHeight(height());
        m_buttonHandler->updateScreenRegions(rect());
    }
    if (m_shortcutOverlay) {
        m_shortcutOverlay->repositionInParent();
    }
    if (m_magnifier) {
        m_magnifier->setFixedSize(width(), height());
    }
}

void CaptureWidget::moveEvent(QMoveEvent* e)
{
    QWidget::moveEvent(e);
    m_context.widgetOffset = mapToGlobal(QPoint(0, 0));
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    // If a compositor moved the window to the wrong screen, move it back
    if (m_context.fullscreen && m_selectedScreen &&
        geometry().topLeft() != m_selectedScreen->geometry().topLeft()) {
        move(m_selectedScreen->geometry().topLeft());
    }
#endif
}

void CaptureWidget::changeEvent(QEvent* e)
{
    if (e->type() == QEvent::ActivationChange) {
        QPoint bottomRight = rect().bottomRight();
        // Update the message in the bottom right corner. A rough estimate is
        // used for the update rect
        update(QRect(bottomRight - QPoint(1000, 200), bottomRight));
    }
}

bool CaptureWidget::event(QEvent* e)
{
    if (e->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(e);
        const bool textEditing =
          (m_toolWidget != nullptr) || (m_activeTool && m_activeTool->editMode());
        if (!textEditing && m_hoverDetectMode && !m_hoverCandidates.isEmpty() &&
            (ke->key() == Qt::Key_Tab || ke->key() == Qt::Key_Backtab)) {
            const int step = (ke->key() == Qt::Key_Backtab) ? -1 : 1;
            m_hoverCandidateIndex =
              (m_hoverCandidateIndex + step + m_hoverCandidates.size()) %
              m_hoverCandidates.size();
            m_hoverRect = m_hoverCandidates.at(m_hoverCandidateIndex);
            update();
            ke->accept();
            return true;
        }
    }
    return QWidget::event(e);
}

void CaptureWidget::initContext(bool fullscreen, const CaptureRequest& req)
{
    m_context.color = m_config.drawColor();
    m_context.widgetOffset = mapToGlobal(QPoint(0, 0));
    m_context.mousePos = mapFromGlobal(QCursor::pos());
    m_context.toolSize = m_config.drawThickness();
    m_context.fullscreen = fullscreen;

    // initialize m_context.request
    m_context.request = req;
}

void CaptureWidget::initPanel()
{
    // Use widget-local coordinates (rect()) for all child widgets
    // Child widgets use parent-relative coordinate system, not global screen
    // coords
    QRect panelRect = rect();

    if (ConfigHandler().showSidePanelButton()) {
        auto* panelToggleButton =
          new OrientablePushButton(tr("Tool Settings"), this);
        makeChild(panelToggleButton);
        panelToggleButton->setColor(m_uiColor);
        panelToggleButton->setOrientation(
          OrientablePushButton::VerticalBottomToTop);
#if defined(Q_OS_MACOS)
        panelToggleButton->move(
          0,
          static_cast<int>(panelRect.height() / 2) -
            static_cast<int>(panelToggleButton->width() / 2));
#else
        // panelRect is already adjusted for DPR, so centering calculations work
        // correctly
        panelToggleButton->move(panelRect.x(),
                                panelRect.y() + panelRect.height() / 2 -
                                  panelToggleButton->width() / 2);
#endif
        panelToggleButton->setCursor(Qt::ArrowCursor);
        (new DraggableWidgetMaker(this))->makeDraggable(panelToggleButton);
        connect(panelToggleButton,
                &QPushButton::clicked,
                this,
                &CaptureWidget::togglePanel);
    }

    m_panel = new UtilityPanel(this);
    m_panel->hide();
    makeChild(m_panel);
#if defined(Q_OS_MACOS)
    m_panel->setFixedWidth(static_cast<int>(m_colorPicker->width() * 1.5));
    m_panel->setFixedHeight(height());
#else
    // Panel uses widget-local coordinates (parent-relative)
    panelRect.setWidth(m_colorPicker->width() * 1.5);
    m_panel->setGeometry(panelRect);
#endif
    connect(m_panel,
            &UtilityPanel::layerChanged,
            this,
            &CaptureWidget::updateActiveLayer);
    connect(m_panel,
            &UtilityPanel::moveUpClicked,
            this,
            &CaptureWidget::onMoveCaptureToolUp);
    connect(m_panel,
            &UtilityPanel::moveDownClicked,
            this,
            &CaptureWidget::onMoveCaptureToolDown);

    m_sidePanel = new SidePanelWidget(&m_context.screenshot, this);
    connect(m_sidePanel,
            &SidePanelWidget::colorChanged,
            this,
            &CaptureWidget::setDrawColor);
    connect(m_sidePanel,
            &SidePanelWidget::toolSizeChanged,
            this,
            &CaptureWidget::onToolSizeChanged);
    connect(this,
            &CaptureWidget::colorChanged,
            m_sidePanel,
            &SidePanelWidget::onColorChanged);
    connect(this,
            &CaptureWidget::toolSizeChanged,
            m_sidePanel,
            &SidePanelWidget::onToolSizeChanged);
    connect(m_sidePanel,
            &SidePanelWidget::togglePanel,
            m_panel,
            &UtilityPanel::toggle);
    connect(
      m_sidePanel, &SidePanelWidget::showPanel, m_panel, &UtilityPanel::show);
    connect(
      m_sidePanel, &SidePanelWidget::hidePanel, m_panel, &UtilityPanel::hide);
    connect(m_sidePanel,
            &SidePanelWidget::displayGridChanged,
            this,
            &CaptureWidget::onDisplayGridChanged);
    connect(m_sidePanel,
            &SidePanelWidget::gridSizeChanged,
            this,
            &CaptureWidget::onGridSizeChanged);
    // TODO replace with a CaptureWidget signal
    emit m_sidePanel->colorChanged(m_context.color);
    emit toolSizeChanged(m_context.toolSize);
    m_panel->pushWidget(m_sidePanel);

    // Fill undo/redo/history list widget
    m_panel->fillCaptureTools(m_captureToolObjects.captureToolObjects());
}

#if !defined(DISABLE_UPDATE_CHECKER)
void CaptureWidget::showAppUpdateNotification(const QString& appLatestVersion,
                                              const QString& appLatestUrl)
{
    if (!ConfigHandler().checkForUpdates()) {
        // option check for updates disabled
        return;
    }
    if (nullptr == m_updateNotificationWidget) {
        m_updateNotificationWidget =
          new UpdateNotificationWidget(this, appLatestVersion, appLatestUrl);
    }
#if defined(Q_OS_MACOS)
    int ax = (width() - m_updateNotificationWidget->width()) / 2;
#else
    QRect helpRect;
    QScreen* currentScreen = QGuiAppCurrentScreen().currentScreen();
    if (currentScreen) {
        helpRect = currentScreen->geometry();
    } else {
        helpRect = QGuiApplication::primaryScreen()->geometry();
    }
    int ax = helpRect.left() +
             ((helpRect.width() - m_updateNotificationWidget->width()) / 2);
#endif
    m_updateNotificationWidget->move(ax, 0);
    makeChild(m_updateNotificationWidget);
    m_updateNotificationWidget->show();
}
#endif

void CaptureWidget::initSelection()
{
    // Be mindful of the order of statements, so that slots are called properly
    m_selection = new SelectionWidget(m_uiColor, this);
    QRect initialSelection = m_context.request.initialSelection();
    connect(m_selection, &SelectionWidget::geometryChanged, this, [this]() {
        QRect constrainedToCaptureArea =
          m_selection->geometry().intersected(rect());
        m_context.selection = extendedRect(constrainedToCaptureArea);

        m_buttonHandler->hide();
        if (m_toolPropertyBar) {
            m_toolPropertyBar->hide();
        }
        if (m_sideQuickBar) {
            m_sideQuickBar->hide();
        }
        updateCursor();
        updateSizeIndicator();
        OverlayMessage::pop();
        update();
    });
    connect(m_selection, &SelectionWidget::geometrySettled, this, [this]() {
        if (m_selection->isVisibleTo(this)) {
            auto& req = m_context.request;
            if (req.tasks() & CaptureRequest::ACCEPT_ON_SELECT) {
                req.removeTask(CaptureRequest::ACCEPT_ON_SELECT);
                m_captureDone = true;
                close();
            }
            m_buttonHandler->updatePosition(m_selection->geometry());
            m_buttonHandler->show();
            repositionOverlayWidgets();
        } else {
            m_buttonHandler->hide();
            if (m_toolPropertyBar) {
                m_toolPropertyBar->hide();
            }
            if (m_sideQuickBar) {
                m_sideQuickBar->hide();
            }
            if (!m_hoverDetectMode && !m_activeButton && !m_toolWidget) {
                resetToHoverDetect();
            }
        }
    });
    connect(m_selection, &SelectionWidget::visibilityChanged, this, [this]() {
        if (!m_selection->isVisible() && !m_helpMessage.isEmpty()) {
            OverlayMessage::push(m_helpMessage);
        }
    });
    if (!initialSelection.isNull()) {
        const qreal scale = m_context.screenshot.devicePixelRatio();
        initialSelection.setTop(initialSelection.top() / scale);
        initialSelection.setBottom(initialSelection.bottom() / scale);
        initialSelection.setLeft(initialSelection.left() / scale);
        initialSelection.setRight(initialSelection.right() / scale);
    }
    m_selection->setGeometry(initialSelection);
    m_selection->setVisible(!initialSelection.isNull());
    m_hoverDetectMode = initialSelection.isNull();
    m_selection->setIgnoreMouse(m_hoverDetectMode);
    if (!initialSelection.isNull()) {
        m_context.selection = extendedRect(m_selection->geometry());
        emit m_selection->geometrySettled();
    }
}

void CaptureWidget::setState(CaptureToolButton* b)
{
    if (!b) {
        return;
    }

    commitCurrentTool();
    if (m_toolWidget && m_activeTool) {
        if (m_activeTool->isValid()) {
            pushToolToStack();
        } else {
            releaseActiveTool();
        }
    }
    if (m_activeButton != b) {
        auto backup = m_activeTool;
        // The tool is active during the pressed().
        // This must be done in order to handle tool requests correctly.
        m_activeTool = b->tool();
        m_activeTool->pressed(m_context);
        m_activeTool = backup;
    }

    if (b->tool()->isSelectable()) {
        if (m_activeButton != b) {
            if (m_activeButton) {
                m_activeButton->setColor(m_uiColor);
            }
            m_activeButton = b;
            m_activeButton->setColor(m_contrastUiColor);
            m_panel->setActiveLayer(-1);
            m_panel->setToolWidget(b->tool()->configurationWidget());
        } else if (m_activeButton) {
            m_panel->clearToolWidget();
            m_activeButton->setColor(m_uiColor);
            m_activeButton = nullptr;
        }
        m_context.toolSize = ConfigHandler().toolSize(activeButtonToolType());
        emit toolSizeChanged(m_context.toolSize);
        updateCursor();
        updateSelectionState();
        updateTool(b->tool());
        syncToolPropertyBar();
    }
}

void CaptureWidget::handleToolSignal(CaptureTool::Request r)
{
    switch (r) {
        case CaptureTool::REQ_CLOSE_GUI:
            close();
            break;
        case CaptureTool::REQ_HIDE_GUI:
            hide();
            break;
        case CaptureTool::REQ_UNDO_MODIFICATION:
            undo();
            break;
        case CaptureTool::REQ_REDO_MODIFICATION:
            redo();
            break;
        case CaptureTool::REQ_SHOW_COLOR_PICKER:
            // TODO
            break;
        case CaptureTool::REQ_CAPTURE_DONE_OK:
            m_captureDone = true;
            break;
        case CaptureTool::REQ_CLEAR_SELECTION:
            if (m_panel->activeLayerIndex() >= 0) {
                m_panel->setActiveLayer(-1);
                drawToolsData(false);
            }
            break;
        case CaptureTool::REQ_ADD_CHILD_WIDGET:
            if (!m_activeTool) {
                break;
            }
            if (m_toolWidget) {
                m_toolWidget->hide();
                delete m_toolWidget;
                m_toolWidget = nullptr;
            }
            m_toolWidget = m_activeTool->widget();
            if (m_toolWidget) {
                makeChild(m_toolWidget);
                m_toolWidget->move(m_context.mousePos);
                m_toolWidget->show();
                m_toolWidget->setFocus();
            }
            break;
        case CaptureTool::REQ_ADD_EXTERNAL_WIDGETS:
            if (!m_activeTool) {
                break;
            } else {
                QWidget* w = m_activeTool->widget();
                w->setAttribute(Qt::WA_DeleteOnClose);
                w->activateWindow();
                w->show();
                Flameshot::instance()->setExternalWidget(true);
            }
            break;
        case CaptureTool::REQ_INCREASE_TOOL_SIZE:
            setToolSize(m_context.toolSize + 1);
            break;
        case CaptureTool::REQ_DECREASE_TOOL_SIZE:
            setToolSize(m_context.toolSize - 1);
            break;
        case CaptureTool::REQ_COMMIT_CURRENT_TOOL: {
            const bool editingExistingTool =
              m_activeTool && m_activeTool->editMode();
            if (commitCurrentTool()) {
                if (editingExistingTool) {
                    m_panel->setToolWidget(nullptr);
                }
                drawToolsData();
                updateLayersPanel();
            }
            break;
        }
        default:
            break;
    }
}

/**
 * Was setDrawThickness
 * - Update config options
 * - Update tool object thickness
 */
void CaptureWidget::onToolSizeChanged(int t)
{

    m_context.toolSize = t;

    // Persist the new size straight away. This was previously deferred until
    // the NotifierBox finished hiding, which meant a size set from the side
    // panel was never saved at all, since that path never shows the notifier,
    // and a size set with the wheel or the keyboard was lost whenever the
    // capture was completed before the notifier's timeout had elapsed.
    m_config.setToolSize(activeButtonToolType(), t);

    CaptureTool* tool = activeButtonTool();
    if (tool && tool->showMousePreview()) {
        setCursor(Qt::BlankCursor);
        tool->onSizeChanged(t);
    }

    // update tool size of object being drawn
    if (m_activeTool != nullptr) {
        updateTool(m_activeTool);
    }

    // update tool size of selected object
    auto toolItem = activeToolObject();
    if (toolItem) {
        // Change thickness
        toolItem->onSizeChanged(t);
        if (!m_existingObjectIsChanged) {
            m_captureToolObjectsBackup = m_captureToolObjects;
            m_existingObjectIsChanged = true;
        }
        drawToolsData();
        updateTool(toolItem);
    }

    // Force a repaint to prevent artifacting
    syncToolPropertyBar();
    this->repaint();
}

void CaptureWidget::setDrawColor(const QColor& c)
{
    m_context.color = c;
    if (m_context.color.isValid()) {
        ConfigHandler().setDrawColor(m_context.color);
        emit colorChanged(c);
        // Update mouse preview
        updateTool(activeButtonTool());

        // change color for the active tool
        auto toolItem = activeToolObject();
        if (toolItem) {
            // Change color
            toolItem->onColorChanged(c);
            drawToolsData();
        }
        syncToolPropertyBar();
    }
}

void CaptureWidget::updateActiveLayer(int layer)
{
    // TODO - refactor this part, make all objects to work with
    // m_activeTool->isChanged() and remove m_existingObjectIsChanged
    if (m_activeTool && m_activeTool->type() == CaptureTool::TYPE_TEXT &&
        m_activeTool->isChanged()) {
        commitCurrentTool();
    }

    if (m_toolWidget) {
        // Release active tool if it is in the editing mode but not changed and
        // has editing widget (ex: text tool)
        releaseActiveTool();
    }

    if (m_existingObjectIsChanged) {
        m_existingObjectIsChanged = false;
        pushObjectsStateToUndoStack();
    }
    drawToolsData();
    drawObjectSelection();
    updateSelectionState();
}

void CaptureWidget::onMoveCaptureToolUp(int captureToolIndex)
{
    m_captureToolObjectsBackup = m_captureToolObjects;
    pushObjectsStateToUndoStack();
    auto tool = m_captureToolObjects.at(captureToolIndex);
    m_captureToolObjects.removeAt(captureToolIndex);
    m_captureToolObjects.insert(captureToolIndex - 1, tool);
    updateLayersPanel();
}

void CaptureWidget::onMoveCaptureToolDown(int captureToolIndex)
{
    m_captureToolObjectsBackup = m_captureToolObjects;
    pushObjectsStateToUndoStack();
    auto tool = m_captureToolObjects.at(captureToolIndex);
    m_captureToolObjects.removeAt(captureToolIndex);
    m_captureToolObjects.insert(captureToolIndex + 1, tool);
    updateLayersPanel();
}

void CaptureWidget::selectAll()
{
    m_hoverDetectMode = false;
    m_hoverRect = QRect();
    m_pressedHoverRect = QRect();
    m_hoverCandidates.clear();
    {
        QSignalBlocker blocker(m_selection);
        m_selection->setIgnoreMouse(false);
        m_selection->setGeometry(rect());
        m_selection->show();
        QCoreApplication::sendPostedEvents(m_selection, QEvent::Resize);
        QCoreApplication::sendPostedEvents(m_selection, QEvent::Move);
    }
    m_context.selection =
      extendedRect(m_selection->geometry().intersected(rect()));
    updateSizeIndicator();
    emit m_selection->geometrySettled();
    m_buttonHandler->show();
    updateSelectionState();
}

void CaptureWidget::removeToolObject(int index)
{
    --index;
    if (index >= 0 && index < m_captureToolObjects.size()) {
        // in case this tool is circle counter
        const CaptureTool::Type currentToolType =
          m_captureToolObjects.at(index)->type();
        m_captureToolObjectsBackup = m_captureToolObjects;
        update(
          paddedUpdateRect(m_captureToolObjects.at(index)->boundingRect()));
        if (currentToolType == CaptureTool::TYPE_CIRCLECOUNT) {
            int removedCircleCount = m_captureToolObjects.at(index)->count();
            --m_context.circleCount;
            // Decrement circle counter numbers starting from deleted circle
            for (int cnt = 0; cnt < m_captureToolObjects.size(); cnt++) {
                auto toolItem = m_captureToolObjects.at(cnt);
                if (toolItem->type() != CaptureTool::TYPE_CIRCLECOUNT) {
                    continue;
                }
                auto circleTool = m_captureToolObjects.at(cnt);
                if (circleTool->count() >= removedCircleCount) {
                    circleTool->setCount(circleTool->count() - 1);
                }
            }
        }
        m_captureToolObjects.removeAt(index);
        pushObjectsStateToUndoStack();
        drawToolsData();
        updateLayersPanel();
    }
}

void CaptureWidget::initShortcuts()
{
    newShortcut(
      QKeySequence(ConfigHandler().shortcut("TYPE_UNDO")), this, SLOT(undo()));

    newShortcut(
      QKeySequence(ConfigHandler().shortcut("TYPE_REDO")), this, SLOT(redo()));

    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_RESIZE_LEFT")),
                m_selection,
                SLOT(resizeLeft()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_RESIZE_RIGHT")),
                m_selection,
                SLOT(resizeRight()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_RESIZE_UP")),
                m_selection,
                SLOT(resizeUp()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_RESIZE_DOWN")),
                m_selection,
                SLOT(resizeDown()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_SYM_RESIZE_LEFT")),
                m_selection,
                SLOT(symResizeLeft()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_SYM_RESIZE_RIGHT")),
                m_selection,
                SLOT(symResizeRight()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_SYM_RESIZE_UP")),
                m_selection,
                SLOT(symResizeUp()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_SYM_RESIZE_DOWN")),
                m_selection,
                SLOT(symResizeDown()));

    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_MOVE_LEFT")),
                m_selection,
                SLOT(moveLeft()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_MOVE_RIGHT")),
                m_selection,
                SLOT(moveRight()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_MOVE_UP")),
                m_selection,
                SLOT(moveUp()));
    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_MOVE_DOWN")),
                m_selection,
                SLOT(moveDown()));

    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_CANCEL")),
                this,
                SLOT(cancel()));

    newShortcut(
      QKeySequence(ConfigHandler().shortcut("TYPE_DELETE_CURRENT_TOOL")),
      this,
      SLOT(deleteCurrentTool()));

    newShortcut(
      QKeySequence(ConfigHandler().shortcut("TYPE_COMMIT_CURRENT_TOOL")),
      this,
      SLOT(commitCurrentTool()));

    newShortcut(QKeySequence(ConfigHandler().shortcut("TYPE_SELECT_ALL")),
                this,
                SLOT(selectAll()));

    newShortcut(Qt::Key_Escape, this, SLOT(deleteToolWidgetOrClose()));
}

void CaptureWidget::deleteCurrentTool()
{
    int oldToolSize = m_context.toolSize;
    m_panel->slotButtonDelete(true);
    drawObjectSelection();
    if (oldToolSize != m_context.toolSize) {
        emit toolSizeChanged(m_context.toolSize);
    }
}

void CaptureWidget::updateSizeIndicator()
{
    if (m_sizeIndButton) {
        const QRect& selection = extendedSelection();
        m_sizeIndButton->setText(
          QStringLiteral("%1\n%2").arg(selection.width(), selection.height()));
    }
    update();
}

void CaptureWidget::updateCursor()
{
    if (m_colorPicker && m_colorPicker->isVisible()) {
        setCursor(Qt::ArrowCursor);
    } else if (m_activeButton != nullptr &&
               activeButtonToolType() != CaptureTool::TYPE_MOVESELECTION) {
        setCursor(Qt::CrossCursor);
    } else if (m_selection->getMouseSide(mapFromGlobal(QCursor::pos())) !=
               SelectionWidget::NO_SIDE) {
        setCursor(m_selection->cursor());
    } else if (activeButtonToolType() == CaptureTool::TYPE_MOVESELECTION) {
        setCursor(Qt::OpenHandCursor);
    } else {
        setCursor(Qt::CrossCursor);
    }
}

void CaptureWidget::updateSelectionState()
{
    auto toolType = activeButtonToolType();
    if (toolType == CaptureTool::TYPE_MOVESELECTION) {
        m_selection->setIdleCentralCursor(Qt::OpenHandCursor);
        m_selection->setIgnoreMouse(false);
    } else {
        m_selection->setIdleCentralCursor(Qt::ArrowCursor);
        if (toolType == CaptureTool::NONE) {
            m_selection->setIgnoreMouse(m_panel->activeLayerIndex() != -1);
        } else {
            m_selection->setIgnoreMouse(true);
        }
    }
}

void CaptureWidget::updateTool(CaptureTool* tool)
{
    if (!tool || !tool->showMousePreview()) {
        return;
    }

    static QRect oldPreviewRect, oldToolObjectRect;

    QRect previewRect(tool->mousePreviewRect(m_context));
    previewRect += QMargins(previewRect.width(),
                            previewRect.height(),
                            previewRect.width(),
                            previewRect.height());

    QRect toolObjectRect = paddedUpdateRect(tool->boundingRect());

    // old rects are united with current rects to handle sudden mouse movement
    update(previewRect);
    update(toolObjectRect);
    update(oldPreviewRect);
    update(oldToolObjectRect);

    oldPreviewRect = previewRect;
    oldToolObjectRect = toolObjectRect;
}

void CaptureWidget::updateLayersPanel()
{
    m_panel->fillCaptureTools(m_captureToolObjects.captureToolObjects());
}

void CaptureWidget::pushToolToStack()
{
    // append current tool to the new state
    if (m_activeTool && m_activeButton) {
        disconnect(this,
                   &CaptureWidget::colorChanged,
                   m_activeTool,
                   &CaptureTool::onColorChanged);
        disconnect(this,
                   &CaptureWidget::toolSizeChanged,
                   m_activeTool,
                   &CaptureTool::onSizeChanged);
        if (m_panel->toolWidget()) {
            disconnect(m_panel->toolWidget(), nullptr, m_activeTool, nullptr);
        }

        // disable signal connect for updating layer because it may call this
        // function again on text objects
        m_panel->blockSignals(true);

        m_captureToolObjectsBackup = m_captureToolObjects;
        m_captureToolObjects.append(m_activeTool);
        pushObjectsStateToUndoStack();
        releaseActiveTool();
        drawToolsData();
        updateLayersPanel();

        // restore signal connection for updating layer
        m_panel->blockSignals(false);
    }
}

void CaptureWidget::drawToolsData(bool drawSelection)
{
    // TODO refactor this for performance. The objects should not all be updated
    // at once every time
    QPixmap pixmapItem = m_context.origScreenshot;
    for (const auto& toolItem : m_captureToolObjects.captureToolObjects()) {
        processPixmapWithTool(&pixmapItem, toolItem);
        update(paddedUpdateRect(toolItem->boundingRect()));
    }

    m_context.screenshot = pixmapItem;
    if (drawSelection) {
        drawObjectSelection();
    }
}

void CaptureWidget::drawObjectSelection()
{
    auto toolItem = activeToolObject();
    if (toolItem && !toolItem->editMode()) {
        QPainter painter(&m_context.screenshot);
        toolItem->drawObjectSelection(painter);
        // TODO move this elsewhere
        if (m_context.toolSize != toolItem->size()) {
            m_context.toolSize = toolItem->size();
        }
        if (activeToolObject() && m_activeButton) {
            uncheckActiveTool();
        }
    }
}

void CaptureWidget::processPixmapWithTool(QPixmap* pixmap, CaptureTool* tool)
{
    QPainter painter(pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    tool->process(painter, *pixmap);
}

CaptureTool* CaptureWidget::activeButtonTool() const
{
    if (m_activeButton == nullptr) {
        return nullptr;
    }
    return m_activeButton->tool();
}

CaptureTool::Type CaptureWidget::activeButtonToolType() const
{
    auto* activeTool = activeButtonTool();
    if (activeTool == nullptr) {
        return CaptureTool::NONE;
    }
    return activeTool->type();
}

QPoint CaptureWidget::snapToGrid(const QPoint& point) const
{
    QPoint snapPoint = mapToGlobal(point);

    const auto scale{ m_context.screenshot.devicePixelRatio() };

    snapPoint.setX((qRound(snapPoint.x() / double(m_gridSize)) * m_gridSize));
    snapPoint.setY((qRound(snapPoint.y() / double(m_gridSize)) * m_gridSize));

    return mapFromGlobal(snapPoint);
}

QPointer<CaptureTool> CaptureWidget::activeToolObject()
{
    return m_captureToolObjects.at(m_panel->activeLayerIndex());
}

void CaptureWidget::makeChild(QWidget* w)
{
    w->setParent(this);
    w->installEventFilter(m_eventFilter);
}

void CaptureWidget::restoreCircleCountState()
{
    int largest = 0;
    for (int cnt = 0; cnt < m_captureToolObjects.size(); cnt++) {
        auto toolItem = m_captureToolObjects.at(cnt);
        if (toolItem->type() != CaptureTool::TYPE_CIRCLECOUNT) {
            continue;
        }
        if (toolItem->count() > largest) {
            largest = toolItem->count();
        }
    }
    m_context.circleCount = largest + 1;
}

/**
 * @brief Wrapper around `new QShortcut`, properly handling Enter/Return.
 */
QList<QShortcut*> CaptureWidget::newShortcut(const QKeySequence& key,
                                             QWidget* parent,
                                             const char* slot)
{
    QList<QShortcut*> shortcuts;
    QString strKey = key.toString();
    if (strKey.contains("Enter") || strKey.contains("Return")) {
        strKey.replace("Enter", "Return");
        shortcuts << new QShortcut(strKey, parent, slot);
        strKey.replace("Return", "Enter");
        shortcuts << new QShortcut(strKey, parent, slot);
    } else {
        shortcuts << new QShortcut(key, parent, slot);
    }
    return shortcuts;
}

void CaptureWidget::togglePanel()
{
    m_panel->toggle();
}

void CaptureWidget::childEnter()
{
    m_previewEnabled = false;
    updateTool(activeButtonTool());
}

void CaptureWidget::childLeave()
{
    m_previewEnabled = true;
    updateTool(activeButtonTool());
}

void CaptureWidget::setCaptureToolObjects(
  const CaptureToolObjects& captureToolObjects)
{
    // Used for undo/redo
    m_captureToolObjects = captureToolObjects;
    drawToolsData();
    updateLayersPanel();
    drawObjectSelection();
}

void CaptureWidget::undo()
{
    if (m_activeTool &&
        (m_activeTool->isChanged() || m_activeTool->editMode())) {
        // Remove selection on undo, at the same time commit current tool will
        // be called
        m_panel->setActiveLayer(-1);
    }

    // drawToolsData is called twice to update both previous and new regions
    // FIXME this is a temporary workaround
    drawToolsData();
    m_undoStack.undo();
    drawToolsData();
    updateLayersPanel();

    restoreCircleCountState();
}

void CaptureWidget::redo()
{
    // drawToolsData is called twice to update both previous and new regions
    // FIXME this is a temporary workaround
    drawToolsData();
    m_undoStack.redo();
    drawToolsData();
    update();
    updateLayersPanel();

    restoreCircleCountState();
}

void CaptureWidget::cancel()
{
    if (m_activeButton != nullptr) {
        uncheckActiveTool();
    }
    if (m_panel) {
        m_panel->setActiveLayer(-1);
    }
    if (m_toolWidget) {
        m_toolWidget->hide();
        delete m_toolWidget;
        m_toolWidget = nullptr;
    }
    m_selection->hide();
    emit m_selection->geometrySettled();
    resetToHoverDetect();
}

QRect CaptureWidget::extendedSelection() const
{
    if (m_selection == nullptr) {
        return {};
    }
    QRect r = m_selection->geometry();
    return extendedRect(r);
}

QRect CaptureWidget::extendedRect(const QRect& r) const
{
    const qreal dpr = m_context.screenshot.devicePixelRatio() > 0.0
                        ? m_context.screenshot.devicePixelRatio()
                        : 1.0;
    const QRect mapped(qRound(r.left() * dpr),
                       qRound(r.top() * dpr),
                       std::max(1, qRound(r.width() * dpr)),
                       std::max(1, qRound(r.height() * dpr)));
    if (m_context.screenshot.isNull()) {
        return mapped;
    }
    return mapped.intersected(m_context.screenshot.rect());
}

QRect CaptureWidget::paddedUpdateRect(const QRect& r) const
{
    if (r.isNull()) {
        return r;
    } else {
        return r + QMargins(20, 20, 20, 20);
    }
}

void CaptureWidget::drawErrorMessage(const QString& msg, QPainter* painter)
{
    auto textRect = painter->fontMetrics().boundingRect(msg);
    int w = textRect.width(), h = textRect.height();
    textRect = {
        size().width() - w - 10, size().height() - h - 5, w + 100, h + 100
    };
    QScreen* currentScreen = QGuiAppCurrentScreen().currentScreen();

    if (!textRect.contains(QCursor::pos(currentScreen))) {
        QColor textColor(Qt::white);
        painter->setPen(textColor);
        painter->drawText(textRect, msg);
    }
}

void CaptureWidget::drawInactiveRegion(QPainter* painter)
{
    painter->save();
    QColor overlayColor(0, 0, 0, m_opacity);
    painter->setBrush(overlayColor);
    painter->setPen(Qt::NoPen);
    QRect r;
    if (m_hoverDetectMode && !m_hoverRect.isEmpty()) {
        r = m_hoverRect.normalized();
    } else if (m_selection->isVisible()) {
        r = m_selection->geometry().normalized();
    }
    QRegion grey(rect());
    grey = grey.subtracted(r);

    painter->setClipRegion(grey);
    painter->drawRect(-1, -1, rect().width() + 1, rect().height() + 1);
    painter->restore();
}

void CaptureWidget::captureCursorSnapshot()
{
#ifdef Q_OS_WIN
    CURSORINFO ci{};
    ci.cbSize = sizeof(ci);
    if (!GetCursorInfo(&ci) || !(ci.flags & CURSOR_SHOWING) || !ci.hCursor) {
        return;
    }
    ICONINFO ii{};
    if (!GetIconInfo(ci.hCursor, &ii)) {
        return;
    }
    const int cw = GetSystemMetrics(SM_CXCURSOR);
    const int ch = GetSystemMetrics(SM_CYCURSOR);
    QImage cursorImg(cw, ch, QImage::Format_ARGB32_Premultiplied);
    cursorImg.fill(Qt::transparent);

    HDC screenDC = GetDC(nullptr);
    HDC memDC = CreateCompatibleDC(screenDC);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = cw;
    bmi.bmiHeader.biHeight = -ch; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP hBmp =
      CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (hBmp && bits) {
        HGDIOBJ oldObj = SelectObject(memDC, hBmp);
        memset(bits, 0, size_t(cw) * size_t(ch) * 4);
        DrawIconEx(memDC, 0, 0, ci.hCursor, cw, ch, 0, nullptr, DI_NORMAL);
        SelectObject(memDC, oldObj);
        memcpy(cursorImg.bits(), bits, size_t(cw) * size_t(ch) * 4);

        // If cursor is pure monochrome/XOR without alpha, fix alpha from mask
        bool anyAlpha = false;
        const QRgb* px = reinterpret_cast<const QRgb*>(cursorImg.constBits());
        for (int i = 0; i < cw * ch; ++i) {
            if (qAlpha(px[i]) != 0) {
                anyAlpha = true;
                break;
            }
        }
        if (!anyAlpha) {
            QImage onWhite(cw, ch, QImage::Format_RGB32);
            QImage onBlack(cw, ch, QImage::Format_RGB32);
            void* bitsW = nullptr;
            HBITMAP bmpW = CreateDIBSection(
              screenDC, &bmi, DIB_RGB_COLORS, &bitsW, nullptr, 0);
            if (bmpW && bitsW) {
                HGDIOBJ oldW = SelectObject(memDC, bmpW);
                memset(bitsW, 0xFF, size_t(cw) * size_t(ch) * 4);
                DrawIconEx(
                  memDC, 0, 0, ci.hCursor, cw, ch, 0, nullptr, DI_NORMAL);
                SelectObject(memDC, oldW);
                memcpy(onWhite.bits(), bitsW, size_t(cw) * size_t(ch) * 4);
            }
            if (bmpW) {
                DeleteObject(bmpW);
            }
            void* bitsB = nullptr;
            HBITMAP bmpB = CreateDIBSection(
              screenDC, &bmi, DIB_RGB_COLORS, &bitsB, nullptr, 0);
            if (bmpB && bitsB) {
                HGDIOBJ oldB = SelectObject(memDC, bmpB);
                memset(bitsB, 0x00, size_t(cw) * size_t(ch) * 4);
                DrawIconEx(
                  memDC, 0, 0, ci.hCursor, cw, ch, 0, nullptr, DI_NORMAL);
                SelectObject(memDC, oldB);
                memcpy(onBlack.bits(), bitsB, size_t(cw) * size_t(ch) * 4);
            }
            if (bmpB) {
                DeleteObject(bmpB);
            }
            for (int y = 0; y < ch; ++y) {
                for (int x = 0; x < cw; ++x) {
                    QRgb w = onWhite.pixel(x, y);
                    QRgb b = onBlack.pixel(x, y);
                    int diff = std::max({ std::abs(qRed(w) - qRed(b)),
                                          std::abs(qGreen(w) - qGreen(b)),
                                          std::abs(qBlue(w) - qBlue(b)) });
                    int alpha = 255 - diff;
                    cursorImg.setPixel(
                      x, y, qRgba(qRed(b), qGreen(b), qBlue(b), alpha));
                }
            }
        }
    }
    if (hBmp) {
        DeleteObject(hBmp);
    }
    DeleteDC(memDC);
    ReleaseDC(nullptr, screenDC);

    if (ii.hbmMask)
        DeleteObject(ii.hbmMask);
    if (ii.hbmColor)
        DeleteObject(ii.hbmColor);

    m_cursorPixmap = QPixmap::fromImage(cursorImg);
    const QPoint pt = QCursor::pos();
    const qreal dpr = m_rawBaseScreenshot.devicePixelRatio() > 0.0
                        ? m_rawBaseScreenshot.devicePixelRatio()
                        : qApp->devicePixelRatio();
    if (dpr > 0.0) {
        m_cursorPixmap.setDevicePixelRatio(dpr);
    }
    m_cursorGlobalTopLeft =
      pt - QPoint(qRound(ii.xHotspot / dpr), qRound(ii.yHotspot / dpr));
#endif
}

void CaptureWidget::rebuildBaseScreenshot()
{
    m_context.origScreenshot = m_rawBaseScreenshot;
    if (m_includeCursor && !m_cursorPixmap.isNull()) {
        QPainter p(&m_context.origScreenshot);
        p.drawPixmap(m_cursorGlobalTopLeft - pos(), m_cursorPixmap);
    }
    m_blurredBackdrop =
      LiquidGlass::createBlurredBackdrop(m_context.origScreenshot);
    if (m_buttonHandler) {
        m_buttonHandler->setGlassBackdrop(m_blurredBackdrop, size());
    }
    if (m_toolPropertyBar) {
        m_toolPropertyBar->setGlassBackdrop(m_blurredBackdrop, size());
    }
    if (m_sideQuickBar) {
        m_sideQuickBar->setGlassBackdrop(m_blurredBackdrop, size());
    }
    if (m_shortcutOverlay) {
        m_shortcutOverlay->setGlassBackdrop(m_blurredBackdrop, size());
    }
    drawToolsData();
    if (m_magnifier) {
        m_magnifier->updateScreenshot(m_context.screenshot);
        m_magnifier->update();
    }
    update();
}

void CaptureWidget::updateHoverDetection(const QPoint& pos, bool forceVisualOnly)
{
    if (!m_smartDetector || !m_hoverDetectMode) {
        return;
    }

    const QVector<QRect> regions =
      m_smartDetector->detectRegionsAt(pos, forceVisualOnly);
    if (regions != m_hoverCandidates) {
        m_hoverCandidates = regions;
        m_hoverCandidateIndex = 0;
    }
    QRect nextHover;
    if (!m_hoverCandidates.isEmpty()) {
        m_hoverCandidateIndex =
          qBound(0, m_hoverCandidateIndex, m_hoverCandidates.size() - 1);
        nextHover = m_hoverCandidates.at(m_hoverCandidateIndex);
    }
    if (nextHover != m_hoverRect) {
        m_hoverRect = nextHover;
        update();
    }
}

bool CaptureWidget::isMagnifierActive() const
{
    return m_magnifier && !m_activeButton &&
           !(m_panel && m_panel->activeLayerIndex() >= 0) &&
           !(m_colorPicker && m_colorPicker->isVisible());
}

void CaptureWidget::lockHoverSelection(const QRect& rect)
{
    const QRect target = rect.intersected(this->rect());
    if (target.isEmpty()) {
        return;
    }
    m_hoverDetectMode = false;
    m_hoverRect = QRect();
    m_pressedHoverRect = QRect();
    m_hoverCandidates.clear();
    {
        QSignalBlocker blocker(m_selection);
        m_selection->setIgnoreMouse(false);
        m_selection->setGeometry(target);
        m_selection->show();
        // Flush synchronous Resize/Move so updateAreas() completes while
        // geometryChanged signals are still blocked (prevents hiding toolbars).
        QCoreApplication::sendPostedEvents(m_selection, QEvent::Resize);
        QCoreApplication::sendPostedEvents(m_selection, QEvent::Move);
    }
    m_context.selection =
      extendedRect(m_selection->geometry().intersected(this->rect()));
    updateSizeIndicator();
    emit m_selection->geometrySettled();
    updateCursor();
    update();
}

void CaptureWidget::syncToolPropertyBar()
{
    const CaptureTool::Type activeType = activeButtonToolType();

    if (auto* selBtn = m_buttonsByType.value(CaptureTool::TYPE_SELECTION, nullptr)) {
        if (activeType == CaptureTool::TYPE_RECTANGLE) {
            selBtn->setSelected(true);
        } else if (m_activeButton != selBtn) {
            selBtn->setSelected(false);
        }
    }

    if (activeType == CaptureTool::TYPE_RECTANGLE) {
        m_context.shapeFilled = true;
    } else if (activeType == CaptureTool::TYPE_SELECTION) {
        m_context.shapeFilled = false;
    }

    if (m_toolPropertyBar) {
        m_toolPropertyBar->syncState(
          activeType, m_context.shapeFilled, m_context.toolSize, m_context.color);
        repositionOverlayWidgets();
    }
}

void CaptureWidget::repositionOverlayWidgets()
{
    if (m_selection && m_selection->isVisible() && !m_hoverDetectMode) {
        const QRect selGeom = m_selection->geometry();
        if (m_sideQuickBar) {
            m_sideQuickBar->updatePosition(selGeom, rect());
        }
        if (m_toolPropertyBar && m_buttonHandler && m_buttonHandler->isVisible()) {
            m_toolPropertyBar->reposition(m_buttonHandler->toolbarGeometry(),
                                          m_buttonHandler->isPlacedAboveSelection(),
                                          rect());
        }
    } else {
        if (m_sideQuickBar) {
            m_sideQuickBar->hide();
        }
        if (m_toolPropertyBar) {
            m_toolPropertyBar->hide();
        }
    }
}

void CaptureWidget::drawDimensionBadge(QPainter& painter,
                                       const QRect& activeRect)
{
    const qreal scale = m_context.screenshot.devicePixelRatio();
    const int px = qRound(activeRect.left() * scale);
    const int py = qRound(activeRect.top() * scale);
    const int pw = std::max(1, qRound(activeRect.width() * scale));
    const int ph = std::max(1, qRound(activeRect.height() * scale));

    const QString text =
      QStringLiteral("%1,%2  |  %3 × %4 px").arg(px).arg(py).arg(pw).arg(ph);

    painter.save();
    QFont badgeFont(QStringLiteral("Consolas"), 9);
    badgeFont.setWeight(QFont::DemiBold);
    painter.setFont(badgeFont);
    QFontMetrics fm(badgeFont);
    const int w = fm.horizontalAdvance(text) + 18;
    const int h = 23;

    int bx = qBound(4, activeRect.left(), std::max(4, width() - w - 4));
    int by = activeRect.top() - h - 5;
    if (by < 4) {
        by = qBound(4, activeRect.top() + 6, std::max(4, height() - h - 4));
        bx = qBound(4, activeRect.left() + 6, std::max(4, width() - w - 4));
    }

    QRectF pill(bx, by, w, h);
    const auto pal = LiquidGlass::currentPalette();
    LiquidGlass::paintFrostedPanel(
      painter, pill, 7.0, m_blurredBackdrop, size(), QPoint(0, 0), pal);

    painter.setPen(pal.accent);
    painter.drawText(pill, Qt::AlignCenter, text);
    painter.restore();
}

void CaptureWidget::copyActiveSelectionAndClose()
{
    if (m_selection && m_selection->isVisible()) {
        m_context.selection =
          extendedRect(m_selection->geometry().intersected(rect()));
    }
    CopyTool copyTool;
    connect(&copyTool,
            &CopyTool::requestAction,
            this,
            &CaptureWidget::handleToolSignal);
    copyTool.pressed(m_context);
    qApp->processEvents(QEventLoop::ExcludeUserInputEvents);
}

void CaptureWidget::toggleShortcutOverlay()
{
    if (!m_shortcutOverlay) {
        return;
    }
    m_shortcutOverlay->setVisible(!m_shortcutOverlay->isVisible());
}

void CaptureWidget::toggleCursorCapture()
{
    m_includeCursor = !m_includeCursor;
    if (m_sideQuickBar) {
        m_sideQuickBar->setCursorIncluded(m_includeCursor);
    }
    rebuildBaseScreenshot();
}

void CaptureWidget::autoFitCurrentSelection()
{
    if (m_hoverDetectMode || !m_selection || !m_selection->isVisible() ||
        m_rawBaseScreenshot.isNull()) {
        return;
    }
    const qreal dpr = m_rawBaseScreenshot.devicePixelRatio() > 0.0
                        ? m_rawBaseScreenshot.devicePixelRatio()
                        : 1.0;
    const QRect curLog = m_selection->geometry().normalized();
    const QRect curImg(qRound(curLog.x() * dpr),
                       qRound(curLog.y() * dpr),
                       std::max(1, qRound(curLog.width() * dpr)),
                       std::max(1, qRound(curLog.height() * dpr)));
    const QImage img = m_rawBaseScreenshot.toImage();

    QRect targetImg = SmartRegionDetector::shrinkRectToContent(img, curImg);
    auto closeEnough = [](const QRect& a, const QRect& b) {
        return std::abs(a.left() - b.left()) <= 4 &&
               std::abs(a.top() - b.top()) <= 4 &&
               std::abs(a.right() - b.right()) <= 4 &&
               std::abs(a.bottom() - b.bottom()) <= 4;
    };
    if (closeEnough(targetImg, curImg)) {
        targetImg = SmartRegionDetector::expandRectToBorder(img, curImg);
    }

    QRect targetLog(qRound(targetImg.x() / dpr),
                    qRound(targetImg.y() / dpr),
                    std::max(8, qRound(targetImg.width() / dpr)),
                    std::max(8, qRound(targetImg.height() / dpr)));
    targetLog = targetLog.intersected(rect());
    if (targetLog.width() >= 8 && targetLog.height() >= 8 &&
        !closeEnough(targetLog, curLog)) {
        m_selection->setGeometryAnimated(targetLog);
    }
}

void CaptureWidget::clearAllAnnotations()
{
    if (m_captureToolObjects.size() == 0 && !m_activeTool) {
        return;
    }
    commitCurrentTool();
    m_captureToolObjectsBackup = m_captureToolObjects;
    m_captureToolObjects.clear();
    pushObjectsStateToUndoStack();
    if (m_panel) {
        m_panel->setActiveLayer(-1);
    }
    drawToolsData();
    updateLayersPanel();
    restoreCircleCountState();
    update();
}

void CaptureWidget::resetToHoverDetect()
{
    if (m_activeButton != nullptr) {
        uncheckActiveTool();
    }
    if (m_panel) {
        m_panel->setActiveLayer(-1);
    }
    m_hoverDetectMode = true;
    m_pressedHoverRect = QRect();
    m_selection->hide();
    m_selection->setIgnoreMouse(true);
    m_buttonHandler->hide();
    if (m_toolPropertyBar) {
        m_toolPropertyBar->hide();
    }
    if (m_sideQuickBar) {
        m_sideQuickBar->hide();
    }
    updateHoverDetection(mapFromGlobal(QCursor::pos()), false);
    updateCursor();
    update();
}

void CaptureWidget::triggerPinAction()
{
    if (m_hoverDetectMode && !m_hoverRect.isEmpty()) {
        lockHoverSelection(m_hoverRect);
    }
    if (auto* btn = m_buttonsByType.value(CaptureTool::TYPE_PIN, nullptr)) {
        setState(btn);
    }
}

void CaptureWidget::triggerShapeTool()
{
    m_shiftPressedAlone = false;
    if (m_hoverDetectMode && !m_hoverRect.isEmpty()) {
        lockHoverSelection(m_hoverRect);
    }
    if (m_toolWidget || (m_activeTool && m_activeTool->editMode())) {
        return;
    }
    CaptureTool::Type target = m_context.shapeFilled
                                 ? CaptureTool::TYPE_RECTANGLE
                                 : CaptureTool::TYPE_SELECTION;
    if (auto* btn = m_buttonsByType.value(target, nullptr)) {
        setState(btn);
    }
}

void CaptureWidget::triggerOcrAction()
{
    m_shiftPressedAlone = false;
    if (m_toolWidget || (m_activeTool && m_activeTool->editMode())) {
        return;
    }
    if (m_activeTool) {
        commitCurrentTool();
    }
    if (m_hoverDetectMode && !m_hoverRect.isEmpty()) {
        lockHoverSelection(m_hoverRect);
    }
    if (!m_selection || !m_selection->isVisible() ||
        m_context.selection.isEmpty()) {
        return;
    }
    const QPixmap capture = pixmap();
    if (capture.isNull()) {
        return;
    }
    m_captureDone = true;
    hide();
    FlameshotDaemon::runOcr(capture);
    close();
}

bool CaptureWidget::computeSelectedRects(QRect& outGlobalLogical,
                                         QRect& outPhysicalRect)
{
    m_shiftPressedAlone = false;
    if (m_toolWidget || (m_activeTool && m_activeTool->editMode())) {
        return false;
    }
    if (m_activeTool) {
        commitCurrentTool();
    }
    if (m_hoverDetectMode && !m_hoverRect.isEmpty()) {
        lockHoverSelection(m_hoverRect);
    }
    if (!m_selection || !m_selection->isVisible()) {
        return false;
    }
    const QRect localSel = m_selection->geometry().normalized();
    if (!localSel.isValid() || localSel.width() < 4 || localSel.height() < 4) {
        return false;
    }

    const QPoint globalTopLeft = mapToGlobal(localSel.topLeft());
    outGlobalLogical = QRect(globalTopLeft, localSel.size());

    QScreen* scr = m_selectedScreen;
    if (!scr) {
        scr = QGuiApplication::screenAt(outGlobalLogical.center());
    }
    if (!scr) {
        scr = QGuiApplication::primaryScreen();
    }

#ifdef Q_OS_WIN
    struct MonItem
    {
        QRect phys;
        QString dev;
    };
    QVector<MonItem> mons;
    EnumDisplayMonitors(
      nullptr,
      nullptr,
      [](HMONITOR hMon, HDC, LPRECT lprc, LPARAM data) -> BOOL {
          auto* list = reinterpret_cast<QVector<MonItem>*>(data);
          MONITORINFOEXW mi{};
          mi.cbSize = sizeof(mi);
          QString dev;
          if (GetMonitorInfoW(hMon, &mi)) {
              dev = QString::fromWCharArray(mi.szDevice);
          }
          list->append({ QRect(lprc->left,
                               lprc->top,
                               lprc->right - lprc->left,
                               lprc->bottom - lprc->top),
                         dev });
          return TRUE;
      },
      reinterpret_cast<LPARAM>(&mons));

    if (scr && !mons.isEmpty()) {
        QRect matchedPhys;
        for (const auto& m : mons) {
            if (!m.dev.isEmpty() && m.dev == scr->name()) {
                matchedPhys = m.phys;
                break;
            }
        }
        const QRect scrGeo = scr->geometry();
        if (matchedPhys.isValid() && scrGeo.isValid()) {
            const double sx =
              static_cast<double>(matchedPhys.width()) / scrGeo.width();
            const double sy =
              static_cast<double>(matchedPhys.height()) / scrGeo.height();
            const int pxL =
              matchedPhys.left() +
              qRound((outGlobalLogical.left() - scrGeo.left()) * sx);
            const int pxT =
              matchedPhys.top() +
              qRound((outGlobalLogical.top() - scrGeo.top()) * sy);
            const int pxR =
              matchedPhys.left() +
              qRound((outGlobalLogical.left() + outGlobalLogical.width() -
                      scrGeo.left()) *
                     sx);
            const int pxB =
              matchedPhys.top() +
              qRound((outGlobalLogical.top() + outGlobalLogical.height() -
                      scrGeo.top()) *
                     sy);
            outPhysicalRect =
              QRect(pxL, pxT, std::max(2, pxR - pxL), std::max(2, pxB - pxT));
            return true;
        }
    }
#endif

    const qreal dpr = scr ? scr->devicePixelRatio() : devicePixelRatioF();
    const QPoint scrTopLeft = scr ? scr->geometry().topLeft() : QPoint(0, 0);
    outPhysicalRect = QRect(
      scrTopLeft.x() + qRound((outGlobalLogical.left() - scrTopLeft.x()) * dpr),
      scrTopLeft.y() + qRound((outGlobalLogical.top() - scrTopLeft.y()) * dpr),
      std::max(2, qRound(outGlobalLogical.width() * dpr)),
      std::max(2, qRound(outGlobalLogical.height() * dpr)));
    return true;
}

void CaptureWidget::triggerLongCaptureAction()
{
    QRect logicalRect;
    QRect physicalRect;
    if (!computeSelectedRects(logicalRect, physicalRect)) {
        return;
    }
    hide();
    close();
    FlameshotDaemon::startLongCapture(logicalRect, physicalRect);
}

void CaptureWidget::triggerRecordAction()
{
    QRect logicalRect;
    QRect physicalRect;
    if (!computeSelectedRects(logicalRect, physicalRect)) {
        return;
    }
    hide();
    close();
    FlameshotDaemon::startRecording(logicalRect, physicalRect);
}

void CaptureWidget::triggerBeautifyAction()
{
    m_shiftPressedAlone = false;
    if (m_toolWidget || (m_activeTool && m_activeTool->editMode())) {
        return;
    }
    if (m_activeTool) {
        commitCurrentTool();
    }
    if (m_hoverDetectMode && !m_hoverRect.isEmpty()) {
        lockHoverSelection(m_hoverRect);
    }
    if (!m_selection || !m_selection->isVisible() ||
        m_context.selection.isEmpty()) {
        return;
    }
    const QPixmap capture = pixmap();
    if (capture.isNull()) {
        return;
    }
    m_captureDone = true;
    hide();
    FlameshotDaemon::openBeautify(capture);
    close();
}

void CaptureWidget::triggerLanSendAction()
{
    m_shiftPressedAlone = false;
    if (m_toolWidget || (m_activeTool && m_activeTool->editMode())) {
        return;
    }
    if (m_activeTool) {
        commitCurrentTool();
    }
    if (m_hoverDetectMode && !m_hoverRect.isEmpty()) {
        lockHoverSelection(m_hoverRect);
    }
    if (!m_selection || !m_selection->isVisible() ||
        m_context.selection.isEmpty()) {
        return;
    }
    const QPixmap capture = pixmap();
    if (capture.isNull()) {
        return;
    }
    m_captureDone = true;
    hide();
    FlameshotDaemon::sendImageToLan(capture);
    close();
}
