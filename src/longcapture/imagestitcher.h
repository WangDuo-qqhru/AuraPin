// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QImage>

struct StitchResult
{
    enum class Status
    {
        Initialized,
        Appended,
        NoChange,
        NoMatch,
        MaxHeightReached,
        Invalid
    };

    Status status{ Status::Invalid };
    int deltaY{ 0 };
    int totalHeight{ 0 };
    double matchError{ 0.0 };
};

class ImageStitcher
{
public:
    explicit ImageStitcher(int maxHeight = 20000);

    void reset();
    bool isEmpty() const { return m_stitched.isNull(); }
    int frameCount() const { return m_frameCount; }
    int maxHeight() const { return m_maxHeight; }
    const QImage& result() const { return m_stitched; }

    StitchResult appendFrame(const QImage& frame);

private:
    QImage m_stitched;
    QImage m_lastFrame;
    int m_frameCount{ 0 };
    int m_maxHeight{ 20000 };
};
