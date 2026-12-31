// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

class CrashDiag
{
public:
    static void install();
    static void logEvent(const QString& tag, const QString& detail = QString());
    static QString logFilePath();
};
