// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include <QAbstractNativeEventFilter>
#include <QObject>
#include <QString>

class GlobalShortcutFilter
  : public QObject
  , public QAbstractNativeEventFilter
{
    Q_OBJECT
public:
    struct ParsedHotkey
    {
        quint32 vk{ 0 };
        quint32 mods{ 0 };
        bool valid{ false };
    };

    struct HotkeyRegisterResult
    {
        bool captureOk{ false };
        bool pinOk{ false };
        bool lanSendOk{ true };
        bool printScreenOk{ true };
        QString errorMessage;
    };

    explicit GlobalShortcutFilter(QObject* parent = nullptr);
    ~GlobalShortcutFilter() override;

    HotkeyRegisterResult reloadHotkeys();
    bool hasMessageWindow() const { return m_msgHwnd != nullptr; }
    quint32 taskbarCreatedMsg() const { return m_taskbarCreatedMsg; }
    void dispatchHotkey(int hotkeyId);

    bool nativeEventFilter(const QByteArray& eventType,
                           void* message,
                           qintptr* result) override;

signals:
    void taskbarRecreated();
    void systemResumedOrUnlocked();
    void systemEndingSession();

public:
    static ParsedHotkey parseKeySequence(const QString& seqText);
    static QString loadCaptureHotkey();
    static QString loadPinHotkey();
    static QString loadLanSendHotkey();
    static bool loadPrintScreenEnabled();
    static void saveHotkeys(const QString& captureSeq,
                            const QString& pinSeq,
                            bool printScreenEnabled);
    static void saveHotkeys(const QString& captureSeq,
                            const QString& pinSeq,
                            bool printScreenEnabled,
                            const QString& lanSendSeq);

private:
    void createMessageWindow();
    void destroyMessageWindow();
    void unregisterAll();

    void* m_msgHwnd{ nullptr };
    quint32 m_taskbarCreatedMsg{ 0 };
    bool m_wtsRegistered{ false };
    bool m_printScreenRegistered{ false };
    bool m_captureRegistered{ false };
    bool m_pinRegistered{ false };
    bool m_lanSendRegistered{ false };
};
