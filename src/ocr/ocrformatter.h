// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ocrtypes.h"

#include <QByteArray>
#include <QString>

class OcrFormatter
{
public:
    static OcrResult parseRapidOcrJson(const QByteArray& jsonLine);
    static QString formatText(const QVector<OcrLine>& lines,
                              OcrLayoutMode mode);
};
