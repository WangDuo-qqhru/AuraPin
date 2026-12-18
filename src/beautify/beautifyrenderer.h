// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QColor>
#include <QImage>
#include <QString>
#include <QVector>

enum class BeautifyPreset
{
    AuroraCyan = 0,
    NebulaPurple,
    LiquidFrost,
    ObsidianDark,
    PureLight,
    Transparent
};

struct BeautifyOptions
{
    BeautifyPreset preset{ BeautifyPreset::AuroraCyan };
    int padding{ 36 };
    int cornerRadius{ 14 };
    int shadowRadius{ 24 };
    bool shadowEnabled{ true };
    bool windowFrame{ false };
};

struct BeautifyPresetInfo
{
    BeautifyPreset preset;
    QString name;
    QColor startColor;
    QColor endColor;
    bool darkFrame{ false };
    bool transparent{ false };
};

class BeautifyRenderer
{
public:
    static constexpr int kWindowFrameHeight = 28;

    static QVector<BeautifyPresetInfo> presets();
    static BeautifyPresetInfo presetInfo(BeautifyPreset preset);
    static QImage render(const QImage& source, const BeautifyOptions& options);
};
