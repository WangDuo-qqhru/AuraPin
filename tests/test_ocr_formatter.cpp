// SPDX-License-Identifier: GPL-3.0-or-later

#include "ocr/ocrformatter.h"

#include <QtTest/QtTest>
#include <cmath>

class TestOcrFormatter : public QObject
{
    Q_OBJECT

private slots:
    void testParseValidAndErrorJson()
    {
        const QByteArray okJson =
          R"({"code":100,"data":[{"box":[[10,20],[210,20],[210,48],[10,48]],"score":0.99,"text":"你好世界"},{"box":[[10,55],[150,55],[150,80],[10,80]],"score":0.95,"text":"Hello OCR"}]})";
        const OcrResult r1 = OcrFormatter::parseRapidOcrJson(okJson);
        QVERIFY(r1.ok);
        QCOMPARE(r1.lines.size(), 2);
        QCOMPARE(r1.lines.at(0).text, QStringLiteral("你好世界"));
        QCOMPARE(r1.lines.at(0).boundingBox, QRectF(10, 20, 200, 28));
        QVERIFY(std::abs(r1.lines.at(0).score - 0.99) < 1e-6);
        QCOMPARE(r1.lines.at(1).text, QStringLiteral("Hello OCR"));

        const OcrResult r101 =
          OcrFormatter::parseRapidOcrJson(R"({"code":101,"data":"No text found."})");
        QVERIFY(r101.ok);
        QVERIFY(r101.lines.isEmpty());

        const OcrResult r200 =
          OcrFormatter::parseRapidOcrJson(R"({"code":200,"data":"bad image"})");
        QVERIFY(!r200.ok);
        QCOMPARE(r200.errorMessage, QStringLiteral("bad image"));

        const OcrResult rBad = OcrFormatter::parseRapidOcrJson("not json");
        QVERIFY(!rBad.ok);
        QVERIFY(!rBad.errorMessage.isEmpty());

        const OcrResult rEmpty = OcrFormatter::parseRapidOcrJson("   ");
        QVERIFY(!rEmpty.ok);
        QVERIFY(!rEmpty.errorMessage.isEmpty());
    }

    void testFormatModes()
    {
        QVector<OcrLine> lines = {
            { QStringLiteral("这是一个长段落第一"), QRectF(10, 10, 300, 24), 0.99 },
            { QStringLiteral("行继续内容。"), QRectF(10, 38, 180, 24), 0.98 },
            { QStringLiteral("Hello"), QRectF(10, 68, 300, 24), 0.97 },
            { QStringLiteral("world"), QRectF(10, 96, 120, 24), 0.97 },
            { QStringLiteral("下一段"), QRectF(10, 160, 120, 24), 0.96 },
        };

        const QString preserved =
          OcrFormatter::formatText(lines, OcrLayoutMode::PreserveLines);
        QCOMPARE(
          preserved,
          QStringLiteral("这是一个长段落第一\n行继续内容。\nHello\nworld\n下一段"));

        const QString merged =
          OcrFormatter::formatText(lines, OcrLayoutMode::MergeParagraphs);
        QCOMPARE(
          merged,
          QStringLiteral("这是一个长段落第一行继续内容。\nHello world\n下一段"));

        QVector<OcrLine> spaced = {
            { QStringLiteral("A  B \t C"), QRectF(0, 0, 10, 10), 1.0 },
            { QStringLiteral("   "), QRectF(0, 12, 10, 10), 1.0 },
            { QStringLiteral("中文 空格"), QRectF(0, 24, 10, 10), 1.0 },
        };
        const QString stripped =
          OcrFormatter::formatText(spaced, OcrLayoutMode::StripSpaces);
        QCOMPARE(stripped, QStringLiteral("ABC\n中文空格"));
    }
};

QTEST_MAIN(TestOcrFormatter)
#include "test_ocr_formatter.moc"
