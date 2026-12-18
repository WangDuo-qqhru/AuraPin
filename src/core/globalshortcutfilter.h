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
        bool printScreenOk{ true };
        QString errorMessage;
    };

    explicit GlobalShortcutFilter(QObject* parent = nullptr);
    ~GlobalShortcutFilter() override;

    HotkeyRegisterResult reloadHotkeys();

    bool nativeEventFilter(const QByteArray& eventType,
                           void* message,
                           qintptr* result) override;

    static ParsedHotkey parseKeySequence(const QString& seqText);
    static QString loadCaptureHotkey();
    static QString loadPinHotkey();
    static bool loadPrintScreenEnabled();
    static void saveHotkeys(const QString& captureSeq,
                            const QString& pinSeq,
                            bool printScreenEnabled);

private:
    void unregisterAll();

    bool m_printScreenRegistered{ false };
    bool m_captureRegistered{ false };
    bool m_pinRegistered{ false };
};
