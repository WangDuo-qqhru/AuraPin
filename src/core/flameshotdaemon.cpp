#include "flameshotdaemon.h"
#include "beautify/beautifydialog.h"
#include "core/flameshot.h"
#include "lanshare/lanreceiveprompt.h"
#include "lanshare/lansenddialog.h"
#include "lanshare/lanshareservice.h"
#include "longcapture/longcapturewidget.h"
#include "ocr/ocrformatter.h"
#include "ocr/ocrresultdialog.h"
#include "ocr/rapidocrengine.h"
#include "recording/recordinghudwidget.h"
#include "tools/pin/clipboardpinmanager.h"
#include "tools/pin/pinwidget.h"
#include "utils/abstractlogger.h"
#include "utils/confighandler.h"
#include "utils/crashdiag.h"
#include "utils/globalvalues.h"
#include "utils/memorytrimmer.h"
#include "utils/screenshotsaver.h"
#include "widgets/capture/capturewidget.h"
#include "widgets/glasstoast.h"
#include "widgets/trayicon.h"
#include "widgets/welcomeguidedialog.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QIODevice>
#include <QMimeData>
#include <QPixmap>
#include <QRect>
#include <QSettings>
#include <QSharedPointer>
#include <QTimer>
#include <functional>
#include <memory>

#if !(defined(Q_OS_MACOS) || defined(Q_OS_WIN))
#include <QDBusConnection>
#include <QDBusMessage>
#endif

#if !defined(DISABLE_UPDATE_CHECKER)
#include <QDesktopServices>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <QUrl>
#endif

#if defined(USE_KDSINGLEAPPLICATION) &&                                        \
  (defined(Q_OS_MACOS) || defined(Q_OS_WIN))
#include <QBuffer>
#include <kdsingleapplication.h>
#endif

#ifdef Q_OS_WIN
#include "core/globalshortcutfilter.h"
#include <qt_windows.h>
#endif

namespace {
/**
 * @brief Read a pin message written by FlameshotDaemon::createPin.
 *
 * A QPixmap loses its device pixel ratio when it goes through a QDataStream,
 * so it travels next to the pixmap and is restored here. Without it the pin is
 * laid out in device pixels and comes out too big on a scaled screen. Messages
 * from an older flameshot don't carry it, in which case the pixmap keeps the
 * ratio it was created with.
 */
void readPin(QDataStream& stream, QPixmap& pixmap, QRect& geometry)
{
    qreal devicePixelRatio = 0;
    stream >> pixmap >> geometry >> devicePixelRatio;
    if (stream.status() == QDataStream::Ok && devicePixelRatio > 0) {
        pixmap.setDevicePixelRatio(devicePixelRatio);
    }
}

QString ocrConfigFilePath()
{
    static QString s_cachedOcrCfg;
    if (s_cachedOcrCfg.isEmpty()) {
        const QFileInfo cfgInfo(ConfigHandler().configFilePath());
        s_cachedOcrCfg = cfgInfo.dir().filePath(QStringLiteral("ocr-config.ini"));
    }
    return s_cachedOcrCfg;
}

bool& ocrDirectCopyCacheLoaded()
{
    static bool s_loaded = false;
    return s_loaded;
}

bool& ocrDirectCopyCacheValue()
{
    static bool s_val = false;
    return s_val;
}
}

/**
 * @brief A way of accessing the flameshot daemon both from the daemon itself,
 * and from subcommands.
 *
 * The daemon is necessary in order to:
 * - Host the system tray,
 * - Listen for hotkey events that will trigger captures,
 * - Host pinned screenshot widgets,
 * - Host the clipboard on X11, where the clipboard gets lost once flameshot
 *   quits.
 *
 * If the `autoCloseIdleDaemon` option is true, the daemon will close as soon as
 * it is not needed to host pinned screenshots and the clipboard.
 *
 * Both the daemon and non-daemon flameshot processes use the same public API,
 * which is implemented as static methods. In the daemon process, this class is
 * also instantiated as a singleton, so it can listen to D-Bus calls via the
 * sigslot mechanism. The instantiation is done by calling `start` (this must be
 * done only in the daemon process). Any instance (as opposed to static) members
 * can only be used if the current process is a daemon.
 *
 * @note The daemon will be automatically launched where necessary, via D-Bus.
 * This applies only to Linux.
 */
FlameshotDaemon::FlameshotDaemon()
  : m_persist(false)
  , m_hostingClipboard(false)
  , m_clipboardSignalBlocked(false)
  , m_trayIcon(nullptr)
#if !defined(DISABLE_UPDATE_CHECKER)
  , m_appLatestVersion(QStringLiteral(APP_VERSION).replace("v", ""))
  , m_showManualCheckAppUpdateStatus(false)
  , m_networkCheckUpdates(nullptr)
#endif
{
    connect(
      QApplication::clipboard(), &QClipboard::dataChanged, this, [this]() {
          if (!m_hostingClipboard || m_clipboardSignalBlocked) {
              m_clipboardSignalBlocked = false;
              return;
          }
          m_hostingClipboard = false;
          quitIfIdle();
      });

    m_persist = !ConfigHandler().autoCloseIdleDaemon();
    connect(ConfigHandler::getInstance(),
            &ConfigHandler::fileChanged,
            this,
            [this]() {
                ConfigHandler config;
                enableTrayIcon(!config.disabledTrayIcon());
                m_persist = !config.autoCloseIdleDaemon();
            });

    m_idleTrimTimer = new QTimer(this);
    m_idleTrimTimer->setSingleShot(true);
    connect(m_idleTrimTimer,
            &QTimer::timeout,
            this,
            &FlameshotDaemon::performIdleTrim);

#if !defined(DISABLE_UPDATE_CHECKER)
    if (ConfigHandler().checkForUpdates()) {
        getLatestAvailableVersion();
    }
#endif
}

void FlameshotDaemon::start()
{
    if (!m_instance) {
        m_instance = new FlameshotDaemon();
        // Tray icon needs FlameshotDaemon::instance() to be non-null
        m_instance->initTrayIcon();
        qApp->setQuitOnLastWindowClosed(false);
        // 冷启动 5 秒后整理一次空闲页，保持低内存常驻
        scheduleIdleTrim(5000);
    }
}

void FlameshotDaemon::createPin(const QPixmap& capture, QRect geometry)
{
    if (instance()) {
        instance()->attachPin(capture, geometry);
        return;
    }

    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);

    // A QPixmap loses its device pixel ratio when streamed, so send it along.
#if defined(USE_KDSINGLEAPPLICATION) &&                                        \
  (defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    auto kdsa = KDSingleApplication(QStringLiteral("org.aurapin.AuraPin"));
    stream << QStringLiteral("attachPin") << capture << geometry
           << capture.devicePixelRatio();
    kdsa.sendMessage(data);
#else
    stream << capture << geometry << capture.devicePixelRatio();
    QDBusMessage m = createMethodCall(QStringLiteral("attachPin"));
    m << data;
    call(m);
#endif
}

void FlameshotDaemon::pinFromClipboard()
{
    if (instance()) {
        instance()->attachPinFromClipboard();
        return;
    }
#if defined(USE_KDSINGLEAPPLICATION) &&                                        \
  (defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    auto kdsa = KDSingleApplication(QStringLiteral("org.aurapin.AuraPin"));
    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream << QStringLiteral("pinFromClipboard");
    kdsa.sendMessage(data);
#endif
}

void FlameshotDaemon::runOcr(const QPixmap& capture)
{
    if (capture.isNull()) {
        return;
    }
    if (instance()) {
        instance()->startOcr(capture);
        return;
    }
#if defined(USE_KDSINGLEAPPLICATION) &&                                        \
  (defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    auto kdsa = KDSingleApplication(QStringLiteral("org.aurapin.AuraPin"));
    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream << QStringLiteral("runOcr") << capture << capture.devicePixelRatio();
    kdsa.sendMessage(data);
#endif
}

void FlameshotDaemon::startLongCapture(const QRect& logicalRect,
                                       const QRect& physicalRect)
{
    if (!logicalRect.isValid() || !physicalRect.isValid()) {
        return;
    }
    if (instance()) {
        instance()->openLongCapture(logicalRect, physicalRect);
        return;
    }
#if defined(USE_KDSINGLEAPPLICATION) &&                                        \
  (defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    auto kdsa = KDSingleApplication(QStringLiteral("org.aurapin.AuraPin"));
    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream << QStringLiteral("startLongCapture") << logicalRect << physicalRect;
    kdsa.sendMessage(data);
#endif
}

void FlameshotDaemon::startRecording(const QRect& logicalRect,
                                     const QRect& physicalRect)
{
    if (!logicalRect.isValid() || !physicalRect.isValid()) {
        return;
    }
    if (instance()) {
        instance()->openRecording(logicalRect, physicalRect);
        return;
    }
#if defined(USE_KDSINGLEAPPLICATION) &&                                        \
  (defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    auto kdsa = KDSingleApplication(QStringLiteral("org.aurapin.AuraPin"));
    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream << QStringLiteral("startRecording") << logicalRect << physicalRect;
    kdsa.sendMessage(data);
#endif
}

void FlameshotDaemon::openBeautify(const QPixmap& capture)
{
    if (capture.isNull()) {
        return;
    }
    if (instance()) {
        instance()->showBeautifyDialog(capture);
        return;
    }
#if defined(USE_KDSINGLEAPPLICATION) &&                                        \
  (defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    auto kdsa = KDSingleApplication(QStringLiteral("org.aurapin.AuraPin"));
    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream << QStringLiteral("openBeautify") << capture
           << capture.devicePixelRatio();
    kdsa.sendMessage(data);
#endif
}

void FlameshotDaemon::sendImageToLan(const QPixmap& capture)
{
    if (capture.isNull()) {
        return;
    }
    if (instance()) {
        instance()->showLanSendImage(capture);
        return;
    }
#if defined(USE_KDSINGLEAPPLICATION) &&                                        \
  (defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    auto kdsa = KDSingleApplication(QStringLiteral("org.aurapin.AuraPin"));
    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream << QStringLiteral("sendImageToLan") << capture
           << capture.devicePixelRatio();
    kdsa.sendMessage(data);
#endif
}

void FlameshotDaemon::sendTextToLan(const QString& text)
{
    if (instance()) {
        instance()->showLanSendText(text);
        return;
    }
#if defined(USE_KDSINGLEAPPLICATION) &&                                        \
  (defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    auto kdsa = KDSingleApplication(QStringLiteral("org.aurapin.AuraPin"));
    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream << QStringLiteral("sendTextToLan") << text;
    kdsa.sendMessage(data);
#endif
}

void FlameshotDaemon::sendClipboardToLan()
{
    if (instance()) {
        instance()->showLanSendClipboard();
        return;
    }
#if defined(USE_KDSINGLEAPPLICATION) &&                                        \
  (defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    auto kdsa = KDSingleApplication(QStringLiteral("org.aurapin.AuraPin"));
    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream << QStringLiteral("sendClipboardToLan");
    kdsa.sendMessage(data);
#endif
}

bool FlameshotDaemon::isOcrDirectCopy()
{
    if (!ocrDirectCopyCacheLoaded()) {
        QSettings s(ocrConfigFilePath(), QSettings::IniFormat);
        s.beginGroup(QStringLiteral("OCR"));
        ocrDirectCopyCacheValue() =
          s.value(QStringLiteral("directCopy"), false).toBool();
        s.endGroup();
        ocrDirectCopyCacheLoaded() = true;
    }
    return ocrDirectCopyCacheValue();
}

void FlameshotDaemon::setOcrDirectCopy(bool enabled)
{
    ocrDirectCopyCacheValue() = enabled;
    ocrDirectCopyCacheLoaded() = true;
    QSettings s(ocrConfigFilePath(), QSettings::IniFormat);
    s.beginGroup(QStringLiteral("OCR"));
    s.setValue(QStringLiteral("directCopy"), enabled);
    s.endGroup();
}

void FlameshotDaemon::scheduleIdleTrim(int delayMs)
{
    if (!m_instance || !m_instance->m_idleTrimTimer) {
        return;
    }
    m_instance->m_idleTrimTimer->start(std::max(250, delayMs));
}

bool FlameshotDaemon::isOcrEngineRunning() const
{
    return m_ocrEngine && m_ocrEngine->isProcessRunning();
}

void FlameshotDaemon::trimMemoryNow()
{
    if (m_idleTrimTimer) {
        m_idleTrimTimer->stop();
    }
    if (m_ocrEngine) {
        m_ocrEngine->releaseIdleProcessNow();
    }
    MemoryTrimmer::trimProcessMemory(true);
}

void FlameshotDaemon::performIdleTrim()
{
    if (m_pendingSilentOcr > 0 || !m_widgets.isEmpty()) {
        return;
    }
    // 确认无任何可见交互窗口（如设置页、引导页、长截图、录屏、CaptureWidget）
    for (QWidget* w : QApplication::topLevelWidgets()) {
        if (!w || !w->isVisible()) {
            continue;
        }
        if (w->inherits("GlassToast")) {
            continue;
        }
        return;
    }
    MemoryTrimmer::trimProcessMemory(false);
}

void FlameshotDaemon::copyToClipboard(const QPixmap& capture)
{
    if (instance()) {
        instance()->attachScreenshotToClipboard(capture);
        return;
    }

    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);

#if defined(USE_KDSINGLEAPPLICATION) &&                                        \
  (defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    auto kdsa = KDSingleApplication(QStringLiteral("org.aurapin.AuraPin"));
    stream << QStringLiteral("attachScreenshotToClipboard") << capture;
    kdsa.sendMessage(data);
#else
    stream << capture;
    QDBusMessage m =
      createMethodCall(QStringLiteral("attachScreenshotToClipboard"));

    m << data;
    call(m);
#endif
}

void FlameshotDaemon::copyToClipboard(const QString& text,
                                      const QString& notification)
{
    if (instance()) {
        instance()->attachTextToClipboard(text, notification);
        return;
    }

#if defined(USE_KDSINGLEAPPLICATION) &&                                        \
  (defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    auto kdsa = KDSingleApplication(QStringLiteral("org.aurapin.AuraPin"));
    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream << QStringLiteral("attachTextToClipboard") << text << notification;
    kdsa.sendMessage(data);
#else
    auto m = createMethodCall(QStringLiteral("attachTextToClipboard"));
    m << text << notification;
    call(m);
#endif
}

/**
 * @brief Is this instance of flameshot hosting any windows as a daemon?
 */
bool FlameshotDaemon::isThisInstanceHostingWidgets()
{
    return instance() && !instance()->m_widgets.isEmpty();
}

void FlameshotDaemon::sendTrayNotification(const QString& text,
                                           const QString& title,
                                           const int timeout)
{
    if (m_trayIcon) {
        m_trayIcon->showMessage(
          title, text, QIcon(GlobalValues::iconPath()), timeout);
    }
}

#if !defined(DISABLE_UPDATE_CHECKER)
void FlameshotDaemon::showUpdateNotificationIfAvailable(CaptureWidget* widget)
{
    if (!m_appLatestUrl.isEmpty() &&
        ConfigHandler().ignoreUpdateToVersion().compare(m_appLatestVersion) <
          0) {
        widget->showAppUpdateNotification(m_appLatestVersion, m_appLatestUrl);
    }
}

void FlameshotDaemon::getLatestAvailableVersion()
{
    // This features is required for MacOS and Windows user and for Linux users
    // who installed Flameshot not from the repository.
    QNetworkRequest requestCheckUpdates(QUrl(FLAMESHOT_APP_VERSION_URL));
    if (nullptr == m_networkCheckUpdates) {
        m_networkCheckUpdates = new QNetworkAccessManager(this);
        connect(m_networkCheckUpdates,
                &QNetworkAccessManager::finished,
                this,
                &FlameshotDaemon::handleReplyCheckUpdates);
    }
    m_networkCheckUpdates->get(requestCheckUpdates);

    // check for updates each 24 hours
    QTimer::singleShot(1000 * 60 * 60 * 24, [this]() {
        if (ConfigHandler().checkForUpdates()) {
            this->getLatestAvailableVersion();
        }
    });
}

void FlameshotDaemon::checkForUpdates()
{
    bool autoCheckEnabled = ConfigHandler().checkForUpdates();

    if (autoCheckEnabled) {
        if (!m_appLatestUrl.isEmpty()) {
            QDesktopServices::openUrl(QUrl(m_appLatestUrl));
        }
    } else {
        m_showManualCheckAppUpdateStatus = true;

        if (m_appLatestUrl.isEmpty()) {
            getLatestAvailableVersion();
        } else {
            QVersionNumber appLatestVersion =
              QVersionNumber::fromString(m_appLatestVersion);
            if (Flameshot::instance()->getVersion() < appLatestVersion) {
                QDesktopServices::openUrl(QUrl(m_appLatestUrl));
            } else {
                sendTrayNotification(tr("You have the latest version"),
                                     "Flameshot");
            }
        }
    }
}
#endif

/**
 * @brief Return the daemon instance.
 *
 * If this instance of flameshot is the daemon, a singleton instance of
 * `FlameshotDaemon` is returned. As a side effect`start` will called if it
 * wasn't called earlier. If this instance of flameshot is not the daemon,
 * `nullptr` is returned.
 *
 * This strategy is used because the daemon needs to receive signals from D-Bus,
 * for which an instance of a `QObject` is required. The singleton serves as
 * that object.
 */
FlameshotDaemon* FlameshotDaemon::instance()
{
    // Because we don't use DBus on MacOS, each instance of flameshot is its own
    // mini-daemon, responsible for hosting its own persistent widgets (e.g.
    // pins).
#if defined(Q_OS_MACOS)
    start();
#endif
    return m_instance;
}

/**
 * @brief Quit the daemon if it has nothing to do and the 'persist' flag is not
 * set.
 */
void FlameshotDaemon::quitIfIdle()
{
    if (m_persist) {
        return;
    }
    if (!m_hostingClipboard && m_widgets.isEmpty() && m_pendingSilentOcr <= 0) {
        qApp->exit(E_OK);
    }
}

RapidOcrEngine* FlameshotDaemon::ensureOcrEngine()
{
    if (!m_ocrEngine) {
        m_ocrEngine = new RapidOcrEngine(this);
        connect(m_ocrEngine,
                &RapidOcrEngine::idleStopped,
                this,
                []() { FlameshotDaemon::scheduleIdleTrim(1000); });
    }
    return m_ocrEngine;
}

void FlameshotDaemon::startOcr(const QPixmap& capture)
{
    if (capture.isNull()) {
        return;
    }

    RapidOcrEngine* engine = ensureOcrEngine();
    const QString cfgPath = ocrConfigFilePath();
    QSettings settings(cfgPath, QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("OCR"));
    const QString profile =
      settings.value(QStringLiteral("language"), QStringLiteral("简体中文(V4)"))
        .toString();
    const auto layoutMode = static_cast<OcrLayoutMode>(
      settings.value(QStringLiteral("layoutMode"), 0).toInt());
    const bool directCopy =
      settings.value(QStringLiteral("directCopy"), false).toBool();
    settings.endGroup();

    auto showDialog = [this, engine, capture, cfgPath](const QString& prof,
                                                       OcrLayoutMode mode,
                                                       bool direct,
                                                       bool autoStart,
                                                       const OcrResult* preset) {
        auto* dlg = new OcrResultDialog(
          engine, capture, prof, mode, direct, autoStart);
        if (preset) {
            dlg->setInitialResult(*preset);
        }
        connect(dlg, &OcrResultDialog::layoutModeChanged, this, [cfgPath](OcrLayoutMode m) {
            QSettings s(cfgPath, QSettings::IniFormat);
            s.beginGroup(QStringLiteral("OCR"));
            s.setValue(QStringLiteral("layoutMode"), static_cast<int>(m));
            s.endGroup();
        });
        connect(dlg, &OcrResultDialog::directCopyChanged, this, [](bool on) {
            FlameshotDaemon::setOcrDirectCopy(on);
        });
        connect(dlg, &OcrResultDialog::languageChanged, this, [cfgPath](const QString& lang) {
            QSettings s(cfgPath, QSettings::IniFormat);
            s.beginGroup(QStringLiteral("OCR"));
            s.setValue(QStringLiteral("language"), lang);
            s.endGroup();
        });
        attachWidget(dlg);
    };

    if (!directCopy) {
        showDialog(profile, layoutMode, false, true, nullptr);
        return;
    }

    ++m_pendingSilentOcr;
    const quint64 reqId = engine->recognize(capture.toImage(), profile);
    auto conn = QSharedPointer<QMetaObject::Connection>::create();
    *conn = connect(
      engine,
      &RapidOcrEngine::finished,
      this,
      [this, reqId, conn, cfgPath, profile, layoutMode, showDialog](
        quint64 id, const OcrResult& res) {
          if (id != reqId) {
              return;
          }
          disconnect(*conn);
          m_pendingSilentOcr = std::max(0, m_pendingSilentOcr - 1);

          if (!res.ok) {
              sendTrayNotification(
                QStringLiteral("静默识别失败：%1").arg(res.errorMessage),
                QStringLiteral("文字识别"));
              showDialog(profile, layoutMode, true, false, &res);
              quitIfIdle();
              return;
          }
          if (res.lines.isEmpty()) {
              sendTrayNotification(QStringLiteral("图像中未检测到可识别文本"),
                                   QStringLiteral("文字识别"));
              quitIfIdle();
              return;
          }

          QSettings s(cfgPath, QSettings::IniFormat);
          s.beginGroup(QStringLiteral("OCR"));
          const auto curLayout = static_cast<OcrLayoutMode>(
            s.value(QStringLiteral("layoutMode"),
                    static_cast<int>(layoutMode))
              .toInt());
          s.endGroup();

          const QString formatted = OcrFormatter::formatText(res.lines, curLayout);
          attachTextToClipboard(formatted, QString());
          sendTrayNotification(
            QStringLiteral("已提取并复制 %1 字到剪贴板").arg(formatted.size()),
            QStringLiteral("文字识别"));
          quitIfIdle();
      });
}

// SERVICE METHODS

void FlameshotDaemon::attachWidget(QWidget* widget)
{
    if (!widget) {
        return;
    }
    m_widgets.append(widget);
    connect(widget, &QObject::destroyed, this, [=, this]() {
        m_widgets.removeOne(widget);
        if (m_widgets.isEmpty()) {
            scheduleIdleTrim(3000);
        }
        quitIfIdle();
    });

    widget->show();
    widget->activateWindow();
}

void FlameshotDaemon::openLongCapture(const QRect& logicalRect,
                                      const QRect& physicalRect)
{
    if (m_activeLongCapture) {
        m_activeLongCapture->close();
        m_activeLongCapture = nullptr;
    }
    auto* w = new LongCaptureWidget(logicalRect, physicalRect);
    m_activeLongCapture = w;
    attachWidget(w);
}

void FlameshotDaemon::openRecording(const QRect& logicalRect,
                                    const QRect& physicalRect)
{
    if (m_activeRecorder) {
        m_activeRecorder->close();
        m_activeRecorder = nullptr;
    }
    auto* w = new RecordingHudWidget(logicalRect, physicalRect);
    m_activeRecorder = w;
    attachWidget(w);
}

void FlameshotDaemon::showBeautifyDialog(const QPixmap& capture)
{
    if (capture.isNull()) {
        return;
    }
    attachWidget(new BeautifyDialog(capture));
}

LanShareService* FlameshotDaemon::ensureLanShareService()
{
    if (m_lanShareService) {
        return m_lanShareService;
    }
    m_lanShareService = new LanShareService(this);
    connect(m_lanShareService,
            &LanShareService::payloadReceived,
            this,
            [this](const LanProtocol::Payload& payload) {
                if (payload.type == LanProtocol::PayloadType::Image) {
                    const QPixmap pm = QPixmap::fromImage(payload.image);
                    if (!pm.isNull()) {
                        m_hostingClipboard = true;
                        QClipboard* clipboard = QApplication::clipboard();
                        clipboard->blockSignals(true);
                        m_clipboardSignalBlocked = true;
                        saveToClipboard(pm);
                        clipboard->blockSignals(false);
                        GlassToast::showMessage(
                          QStringLiteral("已接收来自「%1」的图片 (%2×%3)，可直接 Ctrl+V 粘贴")
                            .arg(payload.senderName)
                            .arg(payload.width)
                            .arg(payload.height));
                    }
                } else if (payload.type == LanProtocol::PayloadType::Text) {
                    attachTextToClipboard(
                      payload.text,
                      QStringLiteral("已接收来自「%1」的文字 (%2 字)，可直接 Ctrl+V 粘贴")
                        .arg(payload.senderName)
                        .arg(payload.charCount));
                }
                scheduleIdleTrim(3000);
            });
    connect(m_lanShareService,
            &LanShareService::incomingConfirmationRequired,
            this,
            [this](quint64 transferId, const LanProtocol::Payload& payload) {
                auto* prompt = new LanReceivePrompt(transferId, payload);
                QPointer<LanReceivePrompt> promptPtr(prompt);
                connect(prompt,
                        &LanReceivePrompt::decided,
                        m_lanShareService,
                        &LanShareService::respondToIncoming);
                auto cancelConn = connect(
                  m_lanShareService,
                  &LanShareService::incomingConfirmationCancelled,
                  prompt,
                  [promptPtr, transferId](quint64 cancelledId) {
                      if (cancelledId == transferId && promptPtr) {
                          promptPtr->cancelExternally();
                      }
                  });
                Q_UNUSED(cancelConn)
                prompt->show();
                prompt->raise();
            });
    m_lanShareService->start();
    return m_lanShareService;
}

void FlameshotDaemon::showLanSendImage(const QPixmap& capture)
{
    if (capture.isNull()) {
        return;
    }
    auto* svc = ensureLanShareService();
    if (m_activeLanSendDialog) {
        m_activeLanSendDialog->close();
    }
    auto* dlg = new LanSendDialog(svc);
    m_activeLanSendDialog = dlg;
    dlg->setImagePayload(capture.toImage());
    attachWidget(dlg);
}

void FlameshotDaemon::showLanSendText(const QString& text)
{
    auto* svc = ensureLanShareService();
    if (m_activeLanSendDialog) {
        m_activeLanSendDialog->close();
    }
    auto* dlg = new LanSendDialog(svc);
    m_activeLanSendDialog = dlg;
    dlg->setTextPayload(text);
    attachWidget(dlg);
}

void FlameshotDaemon::showLanSendClipboard()
{
    const QClipboard* cb = QApplication::clipboard();
    const QMimeData* mime = cb ? cb->mimeData() : nullptr;
    if (mime && mime->hasImage()) {
        const QImage img = cb->image();
        if (!img.isNull()) {
            showLanSendImage(QPixmap::fromImage(img));
            return;
        }
    }
    const QString txt = cb ? cb->text() : QString();
    showLanSendText(txt);
}

void FlameshotDaemon::showWelcomeGuide()
{
    if (m_welcomeDialog) {
        m_welcomeDialog->show();
        m_welcomeDialog->raise();
        m_welcomeDialog->activateWindow();
        return;
    }
    auto* dlg = new WelcomeGuideDialog();
    m_welcomeDialog = dlg;
    attachWidget(dlg);
}

void FlameshotDaemon::attachPin(const QPixmap& pixmap, QRect geometry)
{
    auto* pin = new PinWidget(pixmap, geometry);
    pin->setProperty("aurapinIsPin", true);
    attachWidget(pin);
}

void FlameshotDaemon::attachPinFromClipboard()
{
    QWidget* w = ClipboardPinManager::createPinFromClipboard(
      [](const QPixmap& pixmap, const QRect& geometry) -> QWidget* {
          return new PinWidget(pixmap, geometry);
      });
    if (w) {
        w->setProperty("aurapinIsPin", true);
        attachWidget(w);
    } else {
        sendTrayNotification(
          QStringLiteral("剪贴板中没有可贴出的图像、文件、颜色或文本"),
          QStringLiteral("AuraPin"));
    }
}

void FlameshotDaemon::disableAllPinClickThrough()
{
    for (QWidget* w : m_widgets) {
        if (w && w->property("aurapinIsPin").toBool() &&
            ClipboardPinManager::isWindowClickThrough(w)) {
            ClipboardPinManager::setWindowClickThrough(w, false);
        }
    }
}

void FlameshotDaemon::closeAllPins()
{
    const QList<QWidget*> snapshot = m_widgets;
    for (QWidget* w : snapshot) {
        if (w && w->property("aurapinIsPin").toBool()) {
            w->close();
        }
    }
}

void FlameshotDaemon::attachScreenshotToClipboard(const QPixmap& pixmap)
{
    m_hostingClipboard = true;
    QClipboard* clipboard = QApplication::clipboard();
    clipboard->blockSignals(true);
    // This variable is necessary because the signal doesn't get blocked on
    // windows for some reason
    m_clipboardSignalBlocked = true;
    saveToClipboard(pixmap);
    clipboard->blockSignals(false);
    GlassToast::showMessage(QStringLiteral("已复制截图到剪贴板"));
}

// D-BUS / KDSingleApplication METHODS

void FlameshotDaemon::attachPin(const QByteArray& data)
{
    QDataStream stream(data);
    QPixmap pixmap;
    QRect geometry;

    readPin(stream, pixmap, geometry);

    attachPin(pixmap, geometry);
}

void FlameshotDaemon::attachScreenshotToClipboard(const QByteArray& screenshot)
{
    QDataStream stream(screenshot);
    QPixmap p;
    stream >> p;

    attachScreenshotToClipboard(p);
}

void FlameshotDaemon::attachTextToClipboard(const QString& text,
                                            const QString& notification)
{
    // Must send notification before clipboard modification on linux
    if (!notification.isEmpty()) {
        AbstractLogger::info() << notification;
    }

    m_hostingClipboard = true;
    auto commitText = [this, text]() {
        QClipboard* clipboard = QApplication::clipboard();
        if (!clipboard) {
            return;
        }
        clipboard->blockSignals(true);
        // This variable is necessary because the signal doesn't get blocked on
        // windows for some reason
        m_clipboardSignalBlocked = true;
        clipboard->setText(text);
        clipboard->blockSignals(false);
        QTimer::singleShot(0, this, [this]() {
            m_clipboardSignalBlocked = false;
        });
    };

#ifdef Q_OS_WIN
    static constexpr int kTextRetryDelaysMs[] = { 40, 100, 200 };
    if (OpenClipboard(nullptr)) {
        CloseClipboard();
        commitText();
    } else {
        auto retryFn = std::make_shared<std::function<void(int)>>();
        *retryFn = [this, commitText, retryFn](int attempt) {
            if (attempt < 3) {
                if (OpenClipboard(nullptr)) {
                    CloseClipboard();
                } else {
                    QTimer::singleShot(
                      kTextRetryDelaysMs[attempt], this, [retryFn, attempt]() {
                          (*retryFn)(attempt + 1);
                      });
                    return;
                }
            }
            commitText();
        };
        QTimer::singleShot(kTextRetryDelaysMs[0], this, [retryFn]() {
            (*retryFn)(1);
        });
    }
#else
    commitText();
#endif

    if (!notification.isEmpty()) {
        GlassToast::showMessage(notification);
    }
}

void FlameshotDaemon::restoreTrayIconWithRetry(int attempt)
{
    if (ConfigHandler().disabledTrayIcon() || !m_trayIcon) {
        return;
    }
    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        m_trayIcon->hide();
        m_trayIcon->show();
        CrashDiag::logEvent(
          QStringLiteral("TRAY"),
          QStringLiteral("restored after taskbar recreate (attempt=%1)").arg(attempt));
        return;
    }
    static constexpr int kRetryDelaysMs[] = { 800, 2500, 5000 };
    if (attempt < 3) {
        QTimer::singleShot(kRetryDelaysMs[attempt], this, [this, attempt]() {
            restoreTrayIconWithRetry(attempt + 1);
        });
    } else {
        CrashDiag::logEvent(QStringLiteral("TRAY"),
                            QStringLiteral("restore skipped: system tray unavailable"));
    }
}

void FlameshotDaemon::initTrayIcon()
{
    if (!ConfigHandler().disabledTrayIcon()) {
        enableTrayIcon(true);
    }
#if defined(Q_OS_WIN)
    if (!m_globalShortcutFilter) {
        m_globalShortcutFilter = new GlobalShortcutFilter(this);
        qApp->installNativeEventFilter(m_globalShortcutFilter);
        connect(m_globalShortcutFilter,
                &GlobalShortcutFilter::taskbarRecreated,
                this,
                [this]() { restoreTrayIconWithRetry(0); });
        connect(m_globalShortcutFilter,
                &GlobalShortcutFilter::systemResumedOrUnlocked,
                this,
                [this]() {
                    CrashDiag::logEvent(QStringLiteral("SYS"),
                                        QStringLiteral("resumed or unlocked; refreshing services"));
                    if (m_lanShareService) {
                        m_lanShareService->ensureHealthy();
                    }
                });
        connect(m_globalShortcutFilter,
                &GlobalShortcutFilter::systemEndingSession,
                this,
                []() {
                    ConfigHandler::flushToDisk();
                    CrashDiag::logEvent(QStringLiteral("SYS"),
                                        QStringLiteral("ending session; config flushed"));
                });
    }
#endif
    ensureLanShareService();
}

#if defined(Q_OS_WIN)
GlobalShortcutFilter::HotkeyRegisterResult FlameshotDaemon::reloadGlobalHotkeys()
{
    if (!m_globalShortcutFilter) {
        m_globalShortcutFilter = new GlobalShortcutFilter(this);
        qApp->installNativeEventFilter(m_globalShortcutFilter);
    }
    return m_globalShortcutFilter->reloadHotkeys();
}
#endif

void FlameshotDaemon::enableTrayIcon(bool enable)
{
    if (enable) {
        if (m_trayIcon == nullptr) {
            m_trayIcon = new TrayIcon();
        } else {
            m_trayIcon->show();
            return;
        }
    } else if (m_trayIcon) {
        m_trayIcon->hide();
    }
}

#if !defined(DISABLE_UPDATE_CHECKER)
void FlameshotDaemon::handleReplyCheckUpdates(QNetworkReply* reply)
{
    if (!ConfigHandler().checkForUpdates() &&
        !m_showManualCheckAppUpdateStatus) {
        return;
    }

    if (reply->error() == QNetworkReply::NoError) {
        QJsonDocument response = QJsonDocument::fromJson(reply->readAll());
        QJsonObject json = response.object();
        m_appLatestVersion = json["tag_name"].toString().replace("v", "");

        QVersionNumber appLatestVersion =
          QVersionNumber::fromString(m_appLatestVersion);
        if (Flameshot::instance()->getVersion() < appLatestVersion) {
            emit newVersionAvailable(appLatestVersion);
            m_appLatestUrl = json["html_url"].toString();
            if (m_showManualCheckAppUpdateStatus) {
                QDesktopServices::openUrl(QUrl(m_appLatestUrl));
            }
        } else if (m_showManualCheckAppUpdateStatus) {
            sendTrayNotification(tr("You have the latest version"),
                                 "Flameshot");
        }
    } else {
        qWarning() << "Failed to get information about the latest version. "
                   << reply->errorString();
        if (m_showManualCheckAppUpdateStatus) {
            if (FlameshotDaemon::instance()) {
                FlameshotDaemon::instance()->sendTrayNotification(
                  tr("Failed to get information about the latest version."),
                  "Flameshot");
            }
        }
    }
    m_showManualCheckAppUpdateStatus = false;
}
#endif

#if !(defined(Q_OS_MACOS) || defined(Q_OS_WIN))
QDBusMessage FlameshotDaemon::createMethodCall(const QString& method)
{
    QDBusMessage m =
      QDBusMessage::createMethodCall(QStringLiteral("org.aurapin.AuraPin"),
                                     QStringLiteral("/"),
                                     QLatin1String(""),
                                     method);
    return m;
}

void FlameshotDaemon::checkDBusConnection(const QDBusConnection& connection)
{
    if (!connection.isConnected()) {
        AbstractLogger::error() << tr("Unable to connect via DBus");
        qApp->exit(E_DBUSCONN);
    }
}

void FlameshotDaemon::call(const QDBusMessage& m)
{
    QDBusConnection sessionBus = QDBusConnection::sessionBus();
    checkDBusConnection(sessionBus);
    sessionBus.call(m);
}
#endif

#if defined(USE_KDSINGLEAPPLICATION) &&                                        \
  (defined(Q_OS_MACOS) || defined(Q_OS_WIN))
void FlameshotDaemon::messageReceivedFromSecondaryInstance(
  const QByteArray& message)
{
    // qDebug() << "Received message from second instance:" << message;

    QByteArray messageCopy = message;
    QBuffer buffer(&messageCopy);
    buffer.open(QIODevice::ReadOnly);
    QDataStream stream(&buffer);
    QString methodCall;
    stream >> methodCall;
    // qDebug() << "Method:" << methodCall;

    if (methodCall == QStringLiteral("attachPin")) {
        QPixmap capture;
        QRect geometry;
        readPin(stream, capture, geometry);
        // qDebug() << "Pixmap:" << capture;
        // qDebug() << "Geometry:" << geometry;
        if (!capture.isNull()) {
            FlameshotDaemon::instance()->attachPin(capture, geometry);
        } else {
            qWarning() << "Received \"attachPin\" from second instance, but "
                          "pixmap is empty!";
        }
    } else if (methodCall == QStringLiteral("attachScreenshotToClipboard")) {
        QPixmap capture;
        stream >> capture;
        // qDebug() << "Pixmap:" << capture;
        if (!capture.isNull()) {
            FlameshotDaemon::instance()->attachScreenshotToClipboard(capture);
        } else {
            qWarning() << "Received \"attachScreenshotToClipboard\" from "
                          "second instance, but pixmap is empty!";
        }
    } else if (methodCall == (QStringLiteral("attachTextToClipboard"))) {
        QString text;
        QString notification;
        stream >> text >> notification;
        // qDebug() << "Text:" << text;
        // qDebug() << "Notification:" << notification;
        if (!text.isEmpty()) {
            FlameshotDaemon::instance()->attachTextToClipboard(text,
                                                               notification);
        } else {
            qWarning() << "Received \"attachTextToClipboard\" from second "
                          "instance, but text is empty!";
        }
    } else if (methodCall == QStringLiteral("pinFromClipboard")) {
        FlameshotDaemon::instance()->attachPinFromClipboard();
    } else if (methodCall == QStringLiteral("showWelcomeGuide")) {
        FlameshotDaemon::instance()->showWelcomeGuide();
    } else if (methodCall == QStringLiteral("notifyAlreadyRunning")) {
        if (!WelcomeGuideDialog::isCompleted()) {
            FlameshotDaemon::instance()->showWelcomeGuide();
        } else {
            FlameshotDaemon::instance()->sendTrayNotification(
              QStringLiteral("AuraPin 已在后台托盘运行，按全局快捷键或点击托盘图标即可截图"),
              QStringLiteral("AuraPin 极光贴图"));
        }
    } else if (methodCall == QStringLiteral("runOcr")) {
        QPixmap capture;
        qreal dpr = 0.0;
        stream >> capture >> dpr;
        if (stream.status() == QDataStream::Ok && dpr > 0.0) {
            capture.setDevicePixelRatio(dpr);
        }
        if (!capture.isNull()) {
            FlameshotDaemon::instance()->startOcr(capture);
        }
    } else if (methodCall == QStringLiteral("startLongCapture")) {
        QRect logicalRect;
        QRect physicalRect;
        stream >> logicalRect >> physicalRect;
        if (stream.status() == QDataStream::Ok && logicalRect.isValid() &&
            physicalRect.isValid()) {
            FlameshotDaemon::instance()->openLongCapture(logicalRect,
                                                         physicalRect);
        }
    } else if (methodCall == QStringLiteral("startRecording")) {
        QRect logicalRect;
        QRect physicalRect;
        stream >> logicalRect >> physicalRect;
        if (stream.status() == QDataStream::Ok && logicalRect.isValid() &&
            physicalRect.isValid()) {
            FlameshotDaemon::instance()->openRecording(logicalRect,
                                                       physicalRect);
        }
    } else if (methodCall == QStringLiteral("openBeautify")) {
        QPixmap capture;
        qreal dpr = 0.0;
        stream >> capture >> dpr;
        if (stream.status() == QDataStream::Ok && dpr > 0.0) {
            capture.setDevicePixelRatio(dpr);
        }
        if (!capture.isNull()) {
            FlameshotDaemon::instance()->showBeautifyDialog(capture);
        }
    } else if (methodCall == QStringLiteral("sendImageToLan")) {
        QPixmap capture;
        qreal dpr = 0.0;
        stream >> capture >> dpr;
        if (stream.status() == QDataStream::Ok && dpr > 0.0) {
            capture.setDevicePixelRatio(dpr);
        }
        if (!capture.isNull()) {
            FlameshotDaemon::instance()->showLanSendImage(capture);
        }
    } else if (methodCall == QStringLiteral("sendTextToLan")) {
        QString text;
        stream >> text;
        if (stream.status() == QDataStream::Ok) {
            FlameshotDaemon::instance()->showLanSendText(text);
        }
    } else if (methodCall == QStringLiteral("sendClipboardToLan")) {
        FlameshotDaemon::instance()->showLanSendClipboard();
    } else {
        qWarning() << "Received unknown message from second instance:"
                   << message;
    }
}
#endif

// STATIC ATTRIBUTES
FlameshotDaemon* FlameshotDaemon::m_instance = nullptr;
