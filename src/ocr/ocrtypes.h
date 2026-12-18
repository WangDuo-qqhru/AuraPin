// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QRectF>
#include <QString>
#include <QVector>

struct OcrLine
{
    QString text;
    QRectF boundingBox;
    double score{ 0.0 };
};

struct OcrResult
{
    bool ok{ false };
    QString errorMessage;
    QVector<OcrLine> lines;
};

struct OcrLanguageProfile
{
    QString name;
    QString det;
    QString cls;
    QString rec;
    QString keys;
};

enum class OcrLayoutMode
{
    PreserveLines = 0,
    MergeParagraphs = 1,
    StripSpaces = 2
};
