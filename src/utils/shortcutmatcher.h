// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QKeySequence>
#include <QString>
#include <Qt>

class QKeyEvent;

class ShortcutMatcher
{
public:
    static bool matches(const QKeyEvent* event, const QString& shortcutText);
    static bool matches(int key,
                        Qt::KeyboardModifiers modifiers,
                        const QString& shortcutText,
                        quint32 nativeVirtualKey = 0);
    static QString displayLabel(const QString& shortcutText);
};
