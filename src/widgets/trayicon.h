#include <QElapsedTimer>
#include <QPointer>
#include <QSystemTrayIcon>

#pragma once

class QAction;
class DelayCountdownWidget;

class TrayIcon : public QSystemTrayIcon
{
    Q_OBJECT
public:
    TrayIcon(QObject* parent = nullptr);
    virtual ~TrayIcon();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void initTrayIcon();
    void initMenu();
    void rebuildScreenMenu();
    void updateCaptureActionShortcut();
    void hideAllPopups();
    void showContextMenuSafely();

    void startGuiCapture();
    void startGuiCaptureOnScreen(int screenIndex);
    void startDelayedCapture(int seconds);

    QMenu* m_menu;
    QMenu* m_screenMenu;
    QMenu* m_delayMenu{ nullptr };
    QAction* m_captureAction;
    QPointer<DelayCountdownWidget> m_delayCountdown;
    QElapsedTimer m_menuPopupTimer;
};
