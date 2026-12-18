// SPDX-License-Identifier: GPL-3.0-or-later

#include "utils/shortcutmatcher.h"

#include <QtTest/QtTest>

class TestShortcutMatcher : public QObject
{
    Q_OBJECT

private slots:
    void testBasicAndComboMatches()
    {
        QVERIFY(ShortcutMatcher::matches(Qt::Key_L, Qt::NoModifier, QStringLiteral("L")));
        QVERIFY(!ShortcutMatcher::matches(Qt::Key_L, Qt::ControlModifier, QStringLiteral("L")));

        QVERIFY(ShortcutMatcher::matches(
          Qt::Key_C, Qt::ShiftModifier, QStringLiteral("Shift+c")));
        QVERIFY(ShortcutMatcher::matches(
          Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier, QStringLiteral("Ctrl+Shift+z")));
        QVERIFY(ShortcutMatcher::matches(
          Qt::Key_T, Qt::ControlModifier, QStringLiteral("Ctrl+T")));
        QVERIFY(ShortcutMatcher::matches(
          Qt::Key_A, Qt::AltModifier, QStringLiteral("Alt+A")));
        QVERIFY(ShortcutMatcher::matches(
          Qt::Key_F1, Qt::NoModifier, QStringLiteral("F1")));
        QVERIFY(ShortcutMatcher::matches(
          Qt::Key_QuoteLeft, Qt::NoModifier, QStringLiteral("`")));
        QVERIFY(ShortcutMatcher::matches(
          Qt::Key_Space, Qt::NoModifier, QStringLiteral("Space")));
    }

    void testSpecialCasesAndEmpty()
    {
        // Return / Enter equivalence + KeypadModifier stripping
        QVERIFY(ShortcutMatcher::matches(
          Qt::Key_Enter, Qt::KeypadModifier, QStringLiteral("Return")));
        QVERIFY(ShortcutMatcher::matches(
          Qt::Key_Return, Qt::ControlModifier, QStringLiteral("Ctrl+Enter")));

        // Shift+digit Windows symbol / virtual-key fallback
        QVERIFY(ShortcutMatcher::matches(
          Qt::Key_Exclam, Qt::ShiftModifier, QStringLiteral("Shift+1"), '1'));

        // Empty or whitespace shortcut never matches
        QVERIFY(!ShortcutMatcher::matches(Qt::Key_L, Qt::NoModifier, QString()));
        QVERIFY(!ShortcutMatcher::matches(Qt::Key_Space, Qt::NoModifier, QStringLiteral("   ")));

        QCOMPARE(ShortcutMatcher::displayLabel(QString()), QStringLiteral("未设置"));
        QCOMPARE(ShortcutMatcher::displayLabel(QStringLiteral("Return")), QStringLiteral("Enter"));
    }
};

QTEST_MAIN(TestShortcutMatcher)
#include "test_shortcut_matcher.moc"
