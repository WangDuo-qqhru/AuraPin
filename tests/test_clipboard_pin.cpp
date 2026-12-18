// SPDX-License-Identifier: GPL-3.0-or-later

#include "tools/pin/clipboardpinmanager.h"
#include "tools/pin/colorpinwidget.h"
#include "tools/pin/filepinwidget.h"
#include "tools/pin/textpinwidget.h"

#include <QCoreApplication>
#include <QtTest/QtTest>

class TestClipboardPin : public QObject
{
    Q_OBJECT

private slots:
    void testParseColorStrings()
    {
        QColor c;

        QVERIFY(ClipboardPinManager::tryParseColorString(QStringLiteral("#fff"), c));
        QCOMPARE(c, QColor(255, 255, 255));

        QVERIFY(ClipboardPinManager::tryParseColorString(
          QStringLiteral("  #3388FF  "), c));
        QCOMPARE(c, QColor(0x33, 0x88, 0xFF));

        QVERIFY(ClipboardPinManager::tryParseColorString(
          QStringLiteral("#803388FF"), c));
        QCOMPARE(c.alpha(), 0x80);
        QCOMPARE(c.red(), 0x33);

        QVERIFY(ClipboardPinManager::tryParseColorString(
          QStringLiteral("0x3388ff"), c));
        QCOMPARE(c, QColor(0x33, 0x88, 0xFF));

        QVERIFY(ClipboardPinManager::tryParseColorString(
          QStringLiteral("rgb(51, 136, 255)"), c));
        QCOMPARE(c, QColor(51, 136, 255));

        QVERIFY(ClipboardPinManager::tryParseColorString(
          QStringLiteral("rgba(51, 136, 255, 0.5)"), c));
        QCOMPARE(c.red(), 51);
        QCOMPARE(c.green(), 136);
        QCOMPARE(c.blue(), 255);
        QVERIFY(qAbs(c.alpha() - 128) <= 1);

        QVERIFY(ClipboardPinManager::tryParseColorString(
          QStringLiteral("hsl(215, 100%, 60%)"), c));
        QVERIFY(c.isValid());
        QVERIFY(c.blue() > c.red());

        QVERIFY(ClipboardPinManager::tryParseColorString(
          QStringLiteral("hsv(215, 80%, 100%)"), c));
        QVERIFY(c.isValid());

        // Negative cases
        QVERIFY(!ClipboardPinManager::tryParseColorString(
          QStringLiteral("hello world"), c));
        QVERIFY(!ClipboardPinManager::tryParseColorString(
          QStringLiteral("123456"), c));
        QVERIFY(!ClipboardPinManager::tryParseColorString(
          QStringLiteral("rgb(300, 0, 0)"), c));
        QVERIFY(!ClipboardPinManager::tryParseColorString(
          QStringLiteral("#12345"), c));
        QVERIFY(!ClipboardPinManager::tryParseColorString(
          QStringLiteral("#3388ff\n#000000"), c));
    }

    void testFormatFileSize()
    {
        QCOMPARE(ClipboardPinManager::formatFileSize(0), QStringLiteral("0 B"));
        QCOMPARE(ClipboardPinManager::formatFileSize(512),
                 QStringLiteral("512 B"));
        QCOMPARE(ClipboardPinManager::formatFileSize(1024),
                 QStringLiteral("1.00 KB"));
        QCOMPARE(ClipboardPinManager::formatFileSize(101345),
                 QStringLiteral("98.97 KB"));
        QCOMPARE(ClipboardPinManager::formatFileSize(5LL * 1024 * 1024 / 2),
                 QStringLiteral("2.50 MB"));
        QCOMPARE(ClipboardPinManager::formatFileSize(3LL * 1024 * 1024 * 1024 / 2),
                 QStringLiteral("1.50 GB"));
    }

    void testCreatePinWidgets()
    {
        ColorPinWidget colorWidget(QColor(0x33, 0x88, 0xFF));
        QVERIFY(colorWidget.sizeHint().width() >= 200);
        QVERIFY(colorWidget.sizeHint().height() >= 150);

        FilePinWidget fileWidget({ QCoreApplication::applicationFilePath() });
        QVERIFY(fileWidget.sizeHint().width() >= 250);
        QVERIFY(fileWidget.sizeHint().height() >= 60);

        TextPinWidget textWidget(
          QStringLiteral("Line 1: PixPin style text pin\nLine 2: 测试中文"));
        QVERIFY(textWidget.width() >= 260);
        QVERIFY(textWidget.height() >= 120);
    }
};

QTEST_MAIN(TestClipboardPin)
#include "test_clipboard_pin.moc"
