// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "globalshortcutfilter.h"
#ifndef AURAPIN_HOTKEY_TEST_ONLY
#include "core/flameshot.h"
#include "core/flameshotdaemon.h"
#include <QApplication>
#include <QWidget>
#endif
#include "utils/liquidglasstheme.h"

#include <QKeySequence>
#include <QMetaObject>
#include <QSettings>
#include <QStringList>
#include <QTimer>
#include <qt_windows.h>
#include <wtsapi32.h>

namespace {

constexpr int kHotkeyIdPrintScreen = 1;
constexpr int kHotkeyIdCapture = 3;
constexpr int kHotkeyIdPin = 4;
constexpr int kHotkeyIdLanSend = 5;
constexpr wchar_t kHotkeyWindowClass[] = L"AuraPinHotkeyMsgWin";

#ifndef PBT_APMRESUMEAUTOMATIC
#define PBT_APMRESUMEAUTOMATIC 0x0012
#endif
#ifndef PBT_APMRESUMESUSPEND
#define PBT_APMRESUMESUSPEND 0x0007
#endif
#ifndef PBT_APMRESUMECRITICAL
#define PBT_APMRESUMECRITICAL 0x0006
#endif

#ifndef MOD_NOREPEAT
#define MOD_NOREPEAT 0x4000
#endif
#ifndef WM_WTSSESSION_CHANGE
#define WM_WTSSESSION_CHANGE 0x02B1
#endif
#ifndef WTS_CONSOLE_CONNECT
#define WTS_CONSOLE_CONNECT 0x1
#endif
#ifndef WTS_REMOTE_CONNECT
#define WTS_REMOTE_CONNECT 0x3
#endif
#ifndef WTS_SESSION_UNLOCK
#define WTS_SESSION_UNLOCK 0x8
#endif

quint32 qtKeyToWinVk(int key)
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z) {
        return static_cast<quint32>('A' + (key - Qt::Key_A));
    }
    if (key >= Qt::Key_0 && key <= Qt::Key_9) {
        return static_cast<quint32>('0' + (key - Qt::Key_0));
    }
    if (key >= Qt::Key_F1 && key <= Qt::Key_F24) {
        return static_cast<quint32>(VK_F1 + (key - Qt::Key_F1));
    }

    switch (key) {
        case Qt::Key_Print:
        case Qt::Key_SysReq:
            return VK_SNAPSHOT;
        case Qt::Key_Space:
            return VK_SPACE;
        case Qt::Key_Tab:
            return VK_TAB;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            return VK_RETURN;
        case Qt::Key_Escape:
            return VK_ESCAPE;
        case Qt::Key_Backspace:
            return VK_BACK;
        case Qt::Key_Insert:
            return VK_INSERT;
        case Qt::Key_Delete:
            return VK_DELETE;
        case Qt::Key_Home:
            return VK_HOME;
        case Qt::Key_End:
            return VK_END;
        case Qt::Key_PageUp:
            return VK_PRIOR;
        case Qt::Key_PageDown:
            return VK_NEXT;
        case Qt::Key_Left:
            return VK_LEFT;
        case Qt::Key_Up:
            return VK_UP;
        case Qt::Key_Right:
            return VK_RIGHT;
        case Qt::Key_Down:
            return VK_DOWN;
        case Qt::Key_Pause:
            return VK_PAUSE;
        case Qt::Key_CapsLock:
            return VK_CAPITAL;
        case Qt::Key_Minus:
            return VK_OEM_MINUS;
        case Qt::Key_Equal:
        case Qt::Key_Plus:
            return VK_OEM_PLUS;
        case Qt::Key_BracketLeft:
            return VK_OEM_4;
        case Qt::Key_Backslash:
            return VK_OEM_5;
        case Qt::Key_BracketRight:
            return VK_OEM_6;
        case Qt::Key_Semicolon:
            return VK_OEM_1;
        case Qt::Key_Apostrophe:
            return VK_OEM_7;
        case Qt::Key_Comma:
            return VK_OEM_COMMA;
        case Qt::Key_Period:
            return VK_OEM_PERIOD;
        case Qt::Key_Slash:
            return VK_OEM_2;
        case Qt::Key_QuoteLeft:
            return VK_OEM_3;
        default:
            return 0;
    }
}

quint32 parseTokenVk(const QString& upper)
{
    if (upper.size() == 1) {
        const QChar ch = upper.at(0);
        if (ch >= QLatin1Char('A') && ch <= QLatin1Char('Z')) {
            return static_cast<quint32>(ch.toLatin1());
        }
        if (ch >= QLatin1Char('0') && ch <= QLatin1Char('9')) {
            return static_cast<quint32>(ch.toLatin1());
        }
    }
    if (upper.startsWith(QLatin1Char('F')) && upper.size() <= 3) {
        bool ok = false;
        const int fnum = upper.mid(1).toInt(&ok);
        if (ok && fnum >= 1 && fnum <= 24) {
            return static_cast<quint32>(VK_F1 + fnum - 1);
        }
    }
    if (upper == QLatin1String("PRINT") ||
        upper == QLatin1String("PRINTSCREEN") ||
        upper == QLatin1String("PRTSCR") ||
        upper == QLatin1String("SNAPSHOT")) {
        return VK_SNAPSHOT;
    }
    if (upper == QLatin1String("SPACE")) {
        return VK_SPACE;
    }
    if (upper == QLatin1String("TAB")) {
        return VK_TAB;
    }
    if (upper == QLatin1String("RETURN") || upper == QLatin1String("ENTER")) {
        return VK_RETURN;
    }
    if (upper == QLatin1String("ESC") || upper == QLatin1String("ESCAPE")) {
        return VK_ESCAPE;
    }
    if (upper == QLatin1String("BACKSPACE")) {
        return VK_BACK;
    }
    if (upper == QLatin1String("INS") || upper == QLatin1String("INSERT")) {
        return VK_INSERT;
    }
    if (upper == QLatin1String("DEL") || upper == QLatin1String("DELETE")) {
        return VK_DELETE;
    }
    if (upper == QLatin1String("HOME")) {
        return VK_HOME;
    }
    if (upper == QLatin1String("END")) {
        return VK_END;
    }
    if (upper == QLatin1String("PGUP") || upper == QLatin1String("PAGEUP")) {
        return VK_PRIOR;
    }
    if (upper == QLatin1String("PGDOWN") ||
        upper == QLatin1String("PAGEDOWN")) {
        return VK_NEXT;
    }
    if (upper == QLatin1String("LEFT")) {
        return VK_LEFT;
    }
    if (upper == QLatin1String("UP")) {
        return VK_UP;
    }
    if (upper == QLatin1String("RIGHT")) {
        return VK_RIGHT;
    }
    if (upper == QLatin1String("DOWN")) {
        return VK_DOWN;
    }
    if (upper == QLatin1String("`")) {
        return VK_OEM_3;
    }
    if (upper == QLatin1String("-")) {
        return VK_OEM_MINUS;
    }
    if (upper == QLatin1String("=")) {
        return VK_OEM_PLUS;
    }
    return 0;
}

LRESULT CALLBACK hotkeyWndProc(HWND hwnd,
                                 UINT msg,
                                 WPARAM wParam,
                                 LPARAM lParam)
{
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        if (cs && cs->lpCreateParams) {
            SetWindowLongPtrW(
              hwnd,
              GWLP_USERDATA,
              reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    auto* self = reinterpret_cast<GlobalShortcutFilter*>(
      GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    if (msg == WM_HOTKEY) {
        const int id = static_cast<int>(wParam);
        QMetaObject::invokeMethod(
          self,
          [self, id]() { self->dispatchHotkey(id); },
          Qt::QueuedConnection);
        return 0;
    }

    if (msg == WM_POWERBROADCAST &&
        (wParam == PBT_APMRESUMEAUTOMATIC || wParam == PBT_APMRESUMESUSPEND ||
         wParam == PBT_APMRESUMECRITICAL)) {
        QTimer::singleShot(800, self, [self]() {
            self->reloadHotkeys();
            emit self->systemResumedOrUnlocked();
        });
        return TRUE;
    }

    if (msg == WM_WTSSESSION_CHANGE &&
        (wParam == WTS_SESSION_UNLOCK || wParam == WTS_CONSOLE_CONNECT ||
         wParam == WTS_REMOTE_CONNECT)) {
        QTimer::singleShot(800, self, [self]() {
            self->reloadHotkeys();
            emit self->systemResumedOrUnlocked();
        });
        return 0;
    }

    if (msg == WM_ENDSESSION && wParam != 0) {
        emit self->systemEndingSession();
        return 0;
    }

    if (self->taskbarCreatedMsg() != 0 && msg == self->taskbarCreatedMsg()) {
        QTimer::singleShot(800, self, [self]() {
            self->reloadHotkeys();
            emit self->taskbarRecreated();
        });
        return 0;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace

GlobalShortcutFilter::GlobalShortcutFilter(QObject* parent)
  : QObject(parent)
{
    createMessageWindow();
    reloadHotkeys();
}

GlobalShortcutFilter::~GlobalShortcutFilter()
{
    unregisterAll();
    destroyMessageWindow();
}

void GlobalShortcutFilter::createMessageWindow()
{
    if (m_msgHwnd) {
        return;
    }
    const HINSTANCE hInst = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = hotkeyWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = kHotkeyWindowClass;
    if (!RegisterClassExW(&wc)) {
        const DWORD err = GetLastError();
        if (err != ERROR_CLASS_ALREADY_EXISTS) {
            return;
        }
    }

    m_taskbarCreatedMsg = RegisterWindowMessageW(L"TaskbarCreated");

    // 使用 0x0 WS_POPUP 隐藏顶级窗口（不用 HWND_MESSAGE，以便接收电源唤醒、会话解锁与 TaskbarCreated 广播）
    HWND hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                kHotkeyWindowClass,
                                L"AuraPinHotkeyBridge",
                                WS_POPUP,
                                0,
                                0,
                                0,
                                0,
                                nullptr,
                                nullptr,
                                hInst,
                                this);
    m_msgHwnd = hwnd;
    if (hwnd) {
        m_wtsRegistered =
          WTSRegisterSessionNotification(hwnd, NOTIFY_FOR_THIS_SESSION) != FALSE;
    }
}

void GlobalShortcutFilter::destroyMessageWindow()
{
    if (!m_msgHwnd) {
        return;
    }
    HWND hwnd = static_cast<HWND>(m_msgHwnd);
    if (m_wtsRegistered) {
        WTSUnRegisterSessionNotification(hwnd);
        m_wtsRegistered = false;
    }
    m_msgHwnd = nullptr;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
    DestroyWindow(hwnd);
}

void GlobalShortcutFilter::unregisterAll()
{
    HWND hwnd = static_cast<HWND>(m_msgHwnd);
    if (m_printScreenRegistered) {
        UnregisterHotKey(hwnd, kHotkeyIdPrintScreen);
        m_printScreenRegistered = false;
    }
    if (m_captureRegistered) {
        UnregisterHotKey(hwnd, kHotkeyIdCapture);
        m_captureRegistered = false;
    }
    if (m_pinRegistered) {
        UnregisterHotKey(hwnd, kHotkeyIdPin);
        m_pinRegistered = false;
    }
    if (m_lanSendRegistered) {
        UnregisterHotKey(hwnd, kHotkeyIdLanSend);
        m_lanSendRegistered = false;
    }
}

GlobalShortcutFilter::ParsedHotkey GlobalShortcutFilter::parseKeySequence(
  const QString& seqText)
{
    ParsedHotkey res;
    const QString trimmed = seqText.trimmed();
    if (trimmed.isEmpty()) {
        return res;
    }

    // 优先通过 QKeySequence 解析标准快捷串，能处理绝大多数键名
    const QKeySequence ks =
      QKeySequence::fromString(trimmed, QKeySequence::PortableText);
    if (!ks.isEmpty()) {
        const QKeyCombination comb = ks[0];
        const Qt::KeyboardModifiers km = comb.keyboardModifiers();
        quint32 mods = 0;
        if (km & Qt::ControlModifier) {
            mods |= MOD_CONTROL;
        }
        if (km & Qt::AltModifier) {
            mods |= MOD_ALT;
        }
        if (km & Qt::ShiftModifier) {
            mods |= MOD_SHIFT;
        }
        if (km & Qt::MetaModifier) {
            mods |= MOD_WIN;
        }
        const quint32 vk = qtKeyToWinVk(comb.key());
        if (vk != 0) {
            res.vk = vk;
            res.mods = mods;
            res.valid = true;
            return res;
        }
    }

    // 兜底词法切分（兼容无 QGuiApplication 的测试环境或 "PrintScreen" 等写法）
    const QStringList parts = trimmed.split(QLatin1Char('+'), Qt::SkipEmptyParts);
    if (parts.isEmpty()) {
        return res;
    }
    quint32 mods = 0;
    quint32 vk = 0;
    for (const QString& raw : parts) {
        const QString u = raw.trimmed().toUpper();
        if (u == QLatin1String("CTRL") || u == QLatin1String("CONTROL")) {
            mods |= MOD_CONTROL;
        } else if (u == QLatin1String("ALT")) {
            mods |= MOD_ALT;
        } else if (u == QLatin1String("SHIFT")) {
            mods |= MOD_SHIFT;
        } else if (u == QLatin1String("META") || u == QLatin1String("WIN") ||
                   u == QLatin1String("SUPER")) {
            mods |= MOD_WIN;
        } else {
            vk = parseTokenVk(u);
        }
    }
    if (vk != 0) {
        res.vk = vk;
        res.mods = mods;
        res.valid = true;
    }
    return res;
}

namespace {
struct HotkeyIniCache
{
    bool loaded{ false };
    QString capture{ QStringLiteral("Ctrl+1") };
    QString pin{ QStringLiteral("Ctrl+2") };
    QString lanSend{ QStringLiteral("Ctrl+3") };
    bool printScreen{ true };

    void ensureLoaded()
    {
        if (loaded) {
            return;
        }
        QSettings s(LiquidGlass::uiConfigFilePath(), QSettings::IniFormat);
        s.beginGroup(QStringLiteral("GlobalHotkeys"));
        capture =
          s.value(QStringLiteral("capture"), QStringLiteral("Ctrl+1")).toString().trimmed();
        pin =
          s.value(QStringLiteral("pin"), QStringLiteral("Ctrl+2")).toString().trimmed();
        lanSend =
          s.value(QStringLiteral("lanSend"), QStringLiteral("Ctrl+3")).toString().trimmed();
        printScreen = s.value(QStringLiteral("enablePrintScreen"), true).toBool();
        s.endGroup();
        loaded = true;
    }
};

HotkeyIniCache& hotkeyIniCache()
{
    static HotkeyIniCache cache;
    return cache;
}
} // namespace

QString GlobalShortcutFilter::loadCaptureHotkey()
{
    auto& c = hotkeyIniCache();
    c.ensureLoaded();
    return c.capture;
}

QString GlobalShortcutFilter::loadPinHotkey()
{
    auto& c = hotkeyIniCache();
    c.ensureLoaded();
    return c.pin;
}

QString GlobalShortcutFilter::loadLanSendHotkey()
{
    auto& c = hotkeyIniCache();
    c.ensureLoaded();
    return c.lanSend;
}

bool GlobalShortcutFilter::loadPrintScreenEnabled()
{
    auto& c = hotkeyIniCache();
    c.ensureLoaded();
    return c.printScreen;
}

void GlobalShortcutFilter::saveHotkeys(const QString& captureSeq,
                                       const QString& pinSeq,
                                       bool printScreenEnabled)
{
    saveHotkeys(captureSeq, pinSeq, printScreenEnabled, loadLanSendHotkey());
}

void GlobalShortcutFilter::saveHotkeys(const QString& captureSeq,
                                       const QString& pinSeq,
                                       bool printScreenEnabled,
                                       const QString& lanSendSeq)
{
    const QString capTrimmed = captureSeq.trimmed();
    const QString pinTrimmed = pinSeq.trimmed();
    const QString lanTrimmed = lanSendSeq.trimmed();
    auto& c = hotkeyIniCache();
    c.capture = capTrimmed;
    c.pin = pinTrimmed;
    c.lanSend = lanTrimmed;
    c.printScreen = printScreenEnabled;
    c.loaded = true;

    QSettings s(LiquidGlass::uiConfigFilePath(), QSettings::IniFormat);
    s.beginGroup(QStringLiteral("GlobalHotkeys"));
    s.setValue(QStringLiteral("capture"), capTrimmed);
    s.setValue(QStringLiteral("pin"), pinTrimmed);
    s.setValue(QStringLiteral("lanSend"), lanTrimmed);
    s.setValue(QStringLiteral("enablePrintScreen"), printScreenEnabled);
    s.endGroup();
}

GlobalShortcutFilter::HotkeyRegisterResult GlobalShortcutFilter::reloadHotkeys()
{
    unregisterAll();

    HotkeyRegisterResult out;
    QStringList errs;

    const QString capSeq = loadCaptureHotkey();
    const QString pinSeq = loadPinHotkey();
    const QString lanSeq = loadLanSendHotkey();
    const bool enablePrtScr = loadPrintScreenEnabled();
    HWND hwnd = static_cast<HWND>(m_msgHwnd);

    if (enablePrtScr) {
        if (RegisterHotKey(hwnd,
                           kHotkeyIdPrintScreen,
                           MOD_NOREPEAT,
                           VK_SNAPSHOT)) {
            m_printScreenRegistered = true;
            out.printScreenOk = true;
        } else {
            out.printScreenOk = false;
            errs.append(QStringLiteral("PrintScreen 注册失败（可能被系统截图或其它程序占用）"));
        }
    } else {
        out.printScreenOk = true;
    }

    if (capSeq.isEmpty()) {
        out.captureOk = true;
    } else {
        const ParsedHotkey cap = parseKeySequence(capSeq);
        if (!cap.valid) {
            out.captureOk = false;
            errs.append(QStringLiteral("截图快捷键格式无效：%1").arg(capSeq));
        } else if (RegisterHotKey(
                     hwnd, kHotkeyIdCapture, cap.mods | MOD_NOREPEAT, cap.vk)) {
            m_captureRegistered = true;
            out.captureOk = true;
        } else {
            out.captureOk = false;
            errs.append(QStringLiteral("截图快捷键 %1 注册失败（可能已被其他程序占用）").arg(capSeq));
        }
    }

    if (pinSeq.isEmpty()) {
        out.pinOk = true;
    } else {
        const ParsedHotkey pin = parseKeySequence(pinSeq);
        if (!pin.valid) {
            out.pinOk = false;
            errs.append(QStringLiteral("贴图快捷键格式无效：%1").arg(pinSeq));
        } else if (RegisterHotKey(
                     hwnd, kHotkeyIdPin, pin.mods | MOD_NOREPEAT, pin.vk)) {
            m_pinRegistered = true;
            out.pinOk = true;
        } else {
            out.pinOk = false;
            errs.append(QStringLiteral("贴图快捷键 %1 注册失败（可能已被其他程序占用）").arg(pinSeq));
        }
    }

    if (lanSeq.isEmpty()) {
        out.lanSendOk = true;
    } else {
        const ParsedHotkey lan = parseKeySequence(lanSeq);
        if (!lan.valid) {
            out.lanSendOk = false;
            errs.append(QStringLiteral("快传快捷键格式无效：%1").arg(lanSeq));
        } else if (RegisterHotKey(
                     hwnd, kHotkeyIdLanSend, lan.mods | MOD_NOREPEAT, lan.vk)) {
            m_lanSendRegistered = true;
            out.lanSendOk = true;
        } else {
            out.lanSendOk = false;
            errs.append(QStringLiteral("快传快捷键 %1 注册失败（可能已被其他程序占用）").arg(lanSeq));
        }
    }

    out.errorMessage = errs.join(QStringLiteral("\n"));
    return out;
}

void GlobalShortcutFilter::dispatchHotkey(int hotkeyId)
{
#ifndef AURAPIN_HOTKEY_TEST_ONLY
    while (QWidget* popup = QApplication::activePopupWidget()) {
        popup->hide();
        popup->close();
    }
    if (hotkeyId == kHotkeyIdPrintScreen || hotkeyId == kHotkeyIdCapture) {
        Flameshot::instance()->requestCapture(
          CaptureRequest(CaptureRequest::GRAPHICAL_MODE));
    } else if (hotkeyId == kHotkeyIdPin) {
        FlameshotDaemon::pinFromClipboard();
    } else if (hotkeyId == kHotkeyIdLanSend) {
        FlameshotDaemon::sendClipboardToLan();
    }
#else
    Q_UNUSED(hotkeyId)
#endif
}

bool GlobalShortcutFilter::nativeEventFilter(const QByteArray& eventType,
                                             void* message,
                                             qintptr* result)
{
    Q_UNUSED(eventType)
    Q_UNUSED(result)

    if (m_msgHwnd) {
        return false;
    }

    MSG* msg = static_cast<MSG*>(message);
    if (msg && msg->message == WM_HOTKEY) {
        dispatchHotkey(static_cast<int>(msg->wParam));
        return true;
    }
    return false;
}
