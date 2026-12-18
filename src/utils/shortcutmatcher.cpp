// SPDX-License-Identifier: GPL-3.0-or-later

#include "shortcutmatcher.h"

#include <QKeyEvent>

namespace {

int normalizeKeyCode(int k)
{
    if (k == Qt::Key_Enter) {
        return Qt::Key_Return;
    }
    if (k >= 'a' && k <= 'z') {
        return k - ('a' - 'A');
    }
    return k;
}

int shiftedSymbolToDigitKey(int k)
{
    switch (k) {
        case Qt::Key_ParenRight:
            return Qt::Key_0;
        case Qt::Key_Exclam:
            return Qt::Key_1;
        case Qt::Key_At:
            return Qt::Key_2;
        case Qt::Key_NumberSign:
            return Qt::Key_3;
        case Qt::Key_Dollar:
            return Qt::Key_4;
        case Qt::Key_Percent:
            return Qt::Key_5;
        case Qt::Key_AsciiCircum:
            return Qt::Key_6;
        case Qt::Key_Ampersand:
            return Qt::Key_7;
        case Qt::Key_Asterisk:
            return Qt::Key_8;
        case Qt::Key_ParenLeft:
            return Qt::Key_9;
        default:
            return 0;
    }
}

} // namespace

bool ShortcutMatcher::matches(const QKeyEvent* event,
                              const QString& shortcutText)
{
    if (!event) {
        return false;
    }
    return matches(event->key(),
                   event->modifiers(),
                   shortcutText,
                   event->nativeVirtualKey());
}

bool ShortcutMatcher::matches(int key,
                              Qt::KeyboardModifiers modifiers,
                              const QString& shortcutText,
                              quint32 nativeVirtualKey)
{
    const QString trimmed = shortcutText.trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }

    const QKeySequence seq =
      QKeySequence::fromString(trimmed, QKeySequence::PortableText);
    if (seq.isEmpty()) {
        return false;
    }

    const QKeyCombination target = seq[0];
    const Qt::KeyboardModifiers targetMods =
      target.keyboardModifiers() &
      ~(Qt::KeypadModifier | Qt::GroupSwitchModifier);
    const Qt::KeyboardModifiers actualMods =
      modifiers & ~(Qt::KeypadModifier | Qt::GroupSwitchModifier);

    if (actualMods != targetMods) {
        return false;
    }

    const int targetKey = normalizeKeyCode(static_cast<int>(target.key()));
    const int actualKey = normalizeKeyCode(key);
    if (actualKey == targetKey) {
        return true;
    }

    if ((targetMods & Qt::ShiftModifier) &&
        targetKey >= Qt::Key_0 && targetKey <= Qt::Key_9) {
        if (shiftedSymbolToDigitKey(actualKey) == targetKey) {
            return true;
        }
        if (nativeVirtualKey == static_cast<quint32>('0' + (targetKey - Qt::Key_0))) {
            return true;
        }
    }

    return false;
}

QString ShortcutMatcher::displayLabel(const QString& shortcutText)
{
    const QString trimmed = shortcutText.trimmed();
    if (trimmed.isEmpty()) {
        return QStringLiteral("未设置");
    }
    if (trimmed.compare(QLatin1String("Return"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("Enter");
    }
    const QKeySequence seq =
      QKeySequence::fromString(trimmed, QKeySequence::PortableText);
    if (seq.isEmpty()) {
        return trimmed;
    }
    return seq.toString(QKeySequence::PortableText);
}
