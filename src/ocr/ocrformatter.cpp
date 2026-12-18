// SPDX-License-Identifier: GPL-3.0-or-later

#include "ocrformatter.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>

namespace {

bool isCjkChar(QChar ch)
{
    const ushort u = ch.unicode();
    return (u >= 0x4E00 && u <= 0x9FFF) || (u >= 0x3400 && u <= 0x4DBF) ||
           (u >= 0x3040 && u <= 0x30FF) || (u >= 0xAC00 && u <= 0xD7AF) ||
           (u >= 0x3000 && u <= 0x303F) || (u >= 0xFF00 && u <= 0xFFEF);
}

QString smartJoinText(const QString& left, const QString& right)
{
    if (left.isEmpty()) {
        return right;
    }
    if (right.isEmpty()) {
        return left;
    }
    const QChar last = left.at(left.size() - 1);
    const QChar first = right.at(0);
    if (isCjkChar(last) || isCjkChar(first) || last.isSpace() ||
        first.isSpace()) {
        return left + right;
    }
    return left + QLatin1Char(' ') + right;
}

} // namespace

OcrResult OcrFormatter::parseRapidOcrJson(const QByteArray& jsonLine)
{
    OcrResult res;
    const QByteArray trimmed = jsonLine.trimmed();
    if (trimmed.isEmpty()) {
        res.ok = false;
        res.errorMessage = QStringLiteral("OCR 引擎返回了空响应");
        return res;
    }

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(trimmed, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        res.ok = false;
        res.errorMessage =
          QStringLiteral("无法解析 OCR 引擎 JSON 输出: %1").arg(err.errorString());
        return res;
    }

    const QJsonObject root = doc.object();
    const int code = root.value(QStringLiteral("code")).toInt(-1);
    if (code == 101) {
        // RapidOCR-json code 101 = no text detected
        res.ok = true;
        return res;
    }
    if (code != 100) {
        res.ok = false;
        res.errorMessage =
          root.value(QStringLiteral("data"))
            .toString(QStringLiteral("OCR 识别返回错误码 %1").arg(code));
        return res;
    }

    const QJsonArray arr = root.value(QStringLiteral("data")).toArray();
    res.lines.reserve(arr.size());
    for (const QJsonValue& itemVal : arr) {
        if (!itemVal.isObject()) {
            continue;
        }
        const QJsonObject obj = itemVal.toObject();
        OcrLine line;
        line.text = obj.value(QStringLiteral("text")).toString();
        line.score = obj.value(QStringLiteral("score")).toDouble(0.0);

        const QJsonArray boxArr = obj.value(QStringLiteral("box")).toArray();
        if (boxArr.size() >= 4) {
            double minX = 1e12, minY = 1e12, maxX = -1e12, maxY = -1e12;
            for (const QJsonValue& ptVal : boxArr) {
                const QJsonArray pt = ptVal.toArray();
                if (pt.size() >= 2) {
                    const double x = pt.at(0).toDouble();
                    const double y = pt.at(1).toDouble();
                    minX = std::min(minX, x);
                    minY = std::min(minY, y);
                    maxX = std::max(maxX, x);
                    maxY = std::max(maxY, y);
                }
            }
            if (maxX > minX && maxY > minY) {
                line.boundingBox = QRectF(minX, minY, maxX - minX, maxY - minY);
            }
        }
        if (!line.text.isEmpty()) {
            res.lines.append(line);
        }
    }

    res.ok = true;
    return res;
}

QString OcrFormatter::formatText(const QVector<OcrLine>& lines,
                                 OcrLayoutMode mode)
{
    if (lines.isEmpty()) {
        return {};
    }

    if (mode == OcrLayoutMode::PreserveLines) {
        QStringList out;
        out.reserve(lines.size());
        for (const OcrLine& l : lines) {
            out.append(l.text);
        }
        return out.join(QLatin1Char('\n'));
    }

    if (mode == OcrLayoutMode::StripSpaces) {
        static const QRegularExpression wsRe(QStringLiteral("\\s+"));
        QStringList out;
        out.reserve(lines.size());
        for (const OcrLine& l : lines) {
            QString cleaned = l.text;
            cleaned.replace(wsRe, QString());
            if (!cleaned.isEmpty()) {
                out.append(cleaned);
            }
        }
        return out.join(QLatin1Char('\n'));
    }

    // MergeParagraphs: heuristic paragraph merging using bounding boxes
    double maxRight = 0.0;
    for (const OcrLine& l : lines) {
        if (l.boundingBox.isValid()) {
            maxRight = std::max(maxRight, l.boundingBox.right());
        }
    }

    QString result = lines.first().text;
    for (int i = 1; i < lines.size(); ++i) {
        const OcrLine& prev = lines.at(i - 1);
        const OcrLine& cur = lines.at(i);

        const QRectF pb = prev.boundingBox;
        const QRectF cb = cur.boundingBox;

        if (!pb.isValid() || !cb.isValid()) {
            result = smartJoinText(result, cur.text);
            continue;
        }

        const double prevH = std::max(8.0, pb.height());
        const double curH = std::max(8.0, cb.height());
        const double avgH = 0.5 * (prevH + curH);

        // Same visual horizontal row (e.g., two columns on the same line)
        if (std::abs(cb.center().y() - pb.center().y()) < avgH * 0.45 &&
            cb.left() >= pb.left()) {
            result.append(QLatin1Char(' ') + cur.text);
            continue;
        }

        const double verticalGap = cb.top() - pb.bottom();
        const bool smallGap = verticalGap <= avgH * 0.85 && verticalGap >= -avgH * 0.3;
        const bool prevNearFullWidth =
          maxRight > 0.0 && pb.right() >= maxRight * 0.78;
        const bool similarLeft = std::abs(cb.left() - pb.left()) <= avgH * 2.5;
        const bool endsSentence =
          prev.text.endsWith(QChar(0x3002)) || // '。'
          prev.text.endsWith(QLatin1Char('.')) ||
          prev.text.endsWith(QChar(0xFF1B)) || // '；'
          prev.text.endsWith(QChar(0xFF01)) || // '！'
          prev.text.endsWith(QChar(0xFF1F));   // '？'

        if (smallGap && similarLeft && prevNearFullWidth && !endsSentence) {
            result = smartJoinText(result, cur.text);
        } else {
            result.append(QLatin1Char('\n') + cur.text);
        }
    }
    return result;
}
