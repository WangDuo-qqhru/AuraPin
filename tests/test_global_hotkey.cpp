// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/globalshortcutfilter.h"
#include "utils/liquidglasstheme.h"

#include <QFile>
#include <QtTest/QtTest>
#include <qt_windows.h>

class TestGlobalHotkey : public QObject
{
    Q_OBJECT

private slots:
    void testParseKeySequences()
    {
        const auto hk1 = GlobalShortcutFilter::parseKeySequence(QStringLiteral("Ctrl+1"));
        QVERIFY(hk1.valid);
        QCOMPARE(hk1.mods, static_cast<quint32>(MOD_CONTROL));
        QCOMPARE(hk1.vk, static_cast<quint32>('1'));

        const auto hk2 =
          GlobalShortcutFilter::parseKeySequence(QStringLiteral("Ctrl+Shift+S"));
        QVERIFY(hk2.valid);
        QCOMPARE(hk2.mods, static_cast<quint32>(MOD_CONTROL | MOD_SHIFT));
        QCOMPARE(hk2.vk, static_cast<quint32>('S'));

        const auto hk3 = GlobalShortcutFilter::parseKeySequence(QStringLiteral("Alt+A"));
        QVERIFY(hk3.valid);
        QCOMPARE(hk3.mods, static_cast<quint32>(MOD_ALT));
        QCOMPARE(hk3.vk, static_cast<quint32>('A'));

        const auto hk4 = GlobalShortcutFilter::parseKeySequence(QStringLiteral("F2"));
        QVERIFY(hk4.valid);
        QCOMPARE(hk4.mods, static_cast<quint32>(0));
        QCOMPARE(hk4.vk, static_cast<quint32>(VK_F2));

        const auto hk5 = GlobalShortcutFilter::parseKeySequence(QStringLiteral("Print"));
        QVERIFY(hk5.valid);
        QCOMPARE(hk5.vk, static_cast<quint32>(VK_SNAPSHOT));

        const auto invalid = GlobalShortcutFilter::parseKeySequence(QStringLiteral(""));
        QVERIFY(!invalid.valid);
    }

    void testSaveAndLoadRoundTrip()
    {
        const QString iniPath = LiquidGlass::uiConfigFilePath();
        const bool hadExisting = QFile::exists(iniPath);
        QByteArray backup;
        if (hadExisting) {
            QFile f(iniPath);
            if (f.open(QIODevice::ReadOnly)) {
                backup = f.readAll();
            }
        }

        GlobalShortcutFilter::saveHotkeys(
          QStringLiteral("Alt+Q"), QStringLiteral("Ctrl+Shift+2"), false, QStringLiteral("Ctrl+Shift+3"));

        QCOMPARE(GlobalShortcutFilter::loadCaptureHotkey(), QStringLiteral("Alt+Q"));
        QCOMPARE(GlobalShortcutFilter::loadPinHotkey(), QStringLiteral("Ctrl+Shift+2"));
        QCOMPARE(GlobalShortcutFilter::loadLanSendHotkey(), QStringLiteral("Ctrl+Shift+3"));
        QCOMPARE(GlobalShortcutFilter::loadPrintScreenEnabled(), false);

        if (hadExisting) {
            QFile f(iniPath);
            if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                f.write(backup);
            }
        } else {
            QFile::remove(iniPath);
        }
    }

    void testMessageWindowLifecycleAndReload()
    {
        GlobalShortcutFilter filter;
        QVERIFY(filter.hasMessageWindow());
        const auto res = filter.reloadHotkeys();
        Q_UNUSED(res)
        const auto res2 = filter.reloadHotkeys();
        Q_UNUSED(res2)
    }
};

QTEST_MAIN(TestGlobalHotkey)
#include "test_global_hotkey.moc"
