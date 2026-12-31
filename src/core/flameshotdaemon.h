#pragma once

#include <QByteArray>
#include <QObject>
#include <QPointer>

#ifdef Q_OS_WIN
#include "core/globalshortcutfilter.h"
#endif

#if !(defined(Q_OS_MACOS) || defined(Q_OS_WIN))
#include <QtDBus/QDBusAbstractAdaptor>
#endif

class QPixmap;
class QRect;
class QDBusMessage;
class QDBusConnection;
class TrayIcon;
class CaptureWidget;
class RapidOcrEngine;
class LanShareService;
class LanSendDialog;
class QTimer;

#if !defined(DISABLE_UPDATE_CHECKER)
class QNetworkAccessManager;
class QNetworkReply;
class QVersionNumber;
#endif

class FlameshotDaemon : public QObject
{
    Q_OBJECT
public:
    static void start();
    static FlameshotDaemon* instance();
    static void createPin(const QPixmap& capture, QRect geometry);
    static void runOcr(const QPixmap& capture);
    static void startLongCapture(const QRect& logicalRect,
                                 const QRect& physicalRect);
    static void startRecording(const QRect& logicalRect,
                               const QRect& physicalRect);
    static void openBeautify(const QPixmap& capture);
    static void sendImageToLan(const QPixmap& capture);
    static void sendTextToLan(const QString& text);
    static void sendClipboardToLan();
    static void pinFromClipboard();
    static void copyToClipboard(const QPixmap& capture);
    static void copyToClipboard(const QString& text,
                                const QString& notification = "");
    static bool isThisInstanceHostingWidgets();
    static bool isOcrDirectCopy();
    static void setOcrDirectCopy(bool enabled);
    static void scheduleIdleTrim(int delayMs = 3000);

    bool isOcrEngineRunning() const;
    void trimMemoryNow();

    void sendTrayNotification(
      const QString& text,
      const QString& title = QStringLiteral("AuraPin"),
      const int timeout = 5000);

    void attachPinFromClipboard();
    void startOcr(const QPixmap& capture);
    void openLongCapture(const QRect& logicalRect, const QRect& physicalRect);
    void openRecording(const QRect& logicalRect, const QRect& physicalRect);
    void showBeautifyDialog(const QPixmap& capture);
    void showLanSendImage(const QPixmap& capture);
    void showLanSendText(const QString& text);
    void showLanSendClipboard();
    LanShareService* ensureLanShareService();
    void showWelcomeGuide();
    void disableAllPinClickThrough();
    void closeAllPins();
#ifdef Q_OS_WIN
    GlobalShortcutFilter::HotkeyRegisterResult reloadGlobalHotkeys();
#endif

#if defined(USE_KDSINGLEAPPLICATION) &&                                        \
  (defined(Q_OS_MACOS) || defined(Q_OS_WIN))
public slots:
    void messageReceivedFromSecondaryInstance(const QByteArray& message);
#endif

#if !defined(DISABLE_UPDATE_CHECKER)
public:
    void showUpdateNotificationIfAvailable(CaptureWidget* widget);

public slots:
    void checkForUpdates();
    void getLatestAvailableVersion();

private slots:
    void handleReplyCheckUpdates(QNetworkReply* reply);

signals:
    void newVersionAvailable(QVersionNumber version);
#endif

private:
    FlameshotDaemon();
    void quitIfIdle();
    void attachPin(const QPixmap& pixmap, QRect geometry);
    void attachWidget(QWidget* widget);
    void attachScreenshotToClipboard(const QPixmap& pixmap);

    void attachPin(const QByteArray& data);
    void attachScreenshotToClipboard(const QByteArray& screenshot);
    void attachTextToClipboard(const QString& text,
                               const QString& notification);

    void initTrayIcon();
    void restoreTrayIconWithRetry(int attempt = 0);
    void enableTrayIcon(bool enable);
    RapidOcrEngine* ensureOcrEngine();
    void performIdleTrim();

#if !(defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    static QDBusMessage createMethodCall(const QString& method);
    static void checkDBusConnection(const QDBusConnection& connection);
    static void call(const QDBusMessage& m);
#endif

    bool m_persist;
    bool m_hostingClipboard;
    bool m_clipboardSignalBlocked;
    QList<QWidget*> m_widgets;
    TrayIcon* m_trayIcon;
    RapidOcrEngine* m_ocrEngine{ nullptr };
    QTimer* m_idleTrimTimer{ nullptr };
    int m_pendingSilentOcr{ 0 };
    QPointer<QWidget> m_activeLongCapture;
    QPointer<QWidget> m_activeRecorder;
    QPointer<QWidget> m_welcomeDialog;
    LanShareService* m_lanShareService{ nullptr };
    QPointer<LanSendDialog> m_activeLanSendDialog;
#ifdef Q_OS_WIN
    GlobalShortcutFilter* m_globalShortcutFilter{ nullptr };
#endif

#if !defined(DISABLE_UPDATE_CHECKER)
    QString m_appLatestUrl;
    QString m_appLatestVersion;
    bool m_showManualCheckAppUpdateStatus;
    QNetworkAccessManager* m_networkCheckUpdates;
#endif

    static FlameshotDaemon* m_instance;

#if !(defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    friend class FlameshotDBusAdapter;
#endif
};
