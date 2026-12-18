// SPDX-License-Identifier: GPL-3.0-or-later

#include "imagestitcher.h"

#include <QVector>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace {

constexpr int kMaxSampleCols = 160;

QVector<int> buildSampleColumns(int width)
{
    QVector<int> cols;
    if (width <= 0) {
        return cols;
    }
    const int leftMargin = std::min(width / 4, std::max(0, static_cast<int>(width * 0.04)));
    const int rightMargin = std::min(width / 4, std::max(0, static_cast<int>(width * 0.08)));
    int xStart = leftMargin;
    int xEnd = width - rightMargin;
    if (xEnd - xStart < 8) {
        xStart = 0;
        xEnd = width;
    }
    const int span = xEnd - xStart;
    const int count = std::min(span, kMaxSampleCols);
    cols.reserve(count);
    for (int i = 0; i < count; ++i) {
        const int x = xStart + (i * span) / count;
        cols.append(std::clamp(x, 0, width - 1));
    }
    return cols;
}

inline quint8 rgb32Luma(QRgb px)
{
    const int r = qRed(px);
    const int g = qGreen(px);
    const int b = qBlue(px);
    return static_cast<quint8>((r * 77 + g * 150 + b * 29) >> 8);
}

QVector<quint8> extractLumaMatrix(const QImage& img, const QVector<int>& cols)
{
    const int h = img.height();
    const int c = cols.size();
    QVector<quint8> buf(h * c);
    for (int y = 0; y < h; ++y) {
        const QRgb* row = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        quint8* dst = buf.data() + y * c;
        for (int i = 0; i < c; ++i) {
            dst[i] = rgb32Luma(row[cols[i]]);
        }
    }
    return buf;
}

double rowLumaMad(const quint8* a, const quint8* b, int cols, int yA, int yB)
{
    const quint8* pA = a + yA * cols;
    const quint8* pB = b + yB * cols;
    quint64 sum = 0;
    for (int i = 0; i < cols; ++i) {
        sum += static_cast<quint64>(std::abs(static_cast<int>(pA[i]) - static_cast<int>(pB[i])));
    }
    return cols > 0 ? static_cast<double>(sum) / cols : 255.0;
}

double blockLumaMad(const quint8* a,
                    const quint8* b,
                    int cols,
                    int yStartA,
                    int yStartB,
                    int height,
                    int rowStep = 1)
{
    if (height <= 0 || cols <= 0) {
        return 255.0;
    }
    quint64 sum = 0;
    quint64 samples = 0;
    for (int dy = 0; dy < height; dy += rowStep) {
        const quint8* pA = a + (yStartA + dy) * cols;
        const quint8* pB = b + (yStartB + dy) * cols;
        for (int i = 0; i < cols; ++i) {
            sum += static_cast<quint64>(std::abs(static_cast<int>(pA[i]) - static_cast<int>(pB[i])));
        }
        samples += static_cast<quint64>(cols);
    }
    return samples > 0 ? static_cast<double>(sum) / static_cast<double>(samples) : 255.0;
}

double blockLumaStdDev(const quint8* data, int cols, int yStart, int height)
{
    if (height <= 0 || cols <= 0) {
        return 0.0;
    }
    double sum = 0.0;
    double sumSq = 0.0;
    const int n = height * cols;
    for (int dy = 0; dy < height; ++dy) {
        const quint8* p = data + (yStart + dy) * cols;
        for (int i = 0; i < cols; ++i) {
            const double v = static_cast<double>(p[i]);
            sum += v;
            sumSq += v * v;
        }
    }
    const double mean = sum / n;
    const double var = std::max(0.0, (sumSq / n) - (mean * mean));
    return std::sqrt(var);
}

void copyScanlines(const QImage& src, int srcStartY, int rowCount, QImage& dst, int dstStartY)
{
    if (rowCount <= 0) {
        return;
    }
    const int bytesPerRow = std::min(src.bytesPerLine(), dst.bytesPerLine());
    for (int i = 0; i < rowCount; ++i) {
        std::memcpy(dst.scanLine(dstStartY + i),
                    src.constScanLine(srcStartY + i),
                    static_cast<size_t>(bytesPerRow));
    }
}

} // namespace

ImageStitcher::ImageStitcher(int maxHeight)
  : m_maxHeight(std::max(100, maxHeight))
{
}

void ImageStitcher::reset()
{
    m_stitched = QImage();
    m_lastFrame = QImage();
    m_frameCount = 0;
}

StitchResult ImageStitcher::appendFrame(const QImage& frame)
{
    StitchResult res;
    if (frame.isNull() || frame.width() <= 0 || frame.height() <= 0) {
        res.status = StitchResult::Status::Invalid;
        return res;
    }

    QImage norm = (frame.format() == QImage::Format_RGB32 ||
                   frame.format() == QImage::Format_ARGB32 ||
                   frame.format() == QImage::Format_ARGB32_Premultiplied)
                    ? frame.convertToFormat(QImage::Format_RGB32)
                    : frame.convertToFormat(QImage::Format_RGB32);
    if (norm.isNull()) {
        res.status = StitchResult::Status::Invalid;
        return res;
    }

    if (m_stitched.isNull()) {
        if (norm.height() > m_maxHeight) {
            m_stitched = norm.copy(0, 0, norm.width(), m_maxHeight);
        } else {
            m_stitched = norm;
        }
        m_lastFrame = norm;
        m_frameCount = 1;
        res.status = StitchResult::Status::Initialized;
        res.totalHeight = m_stitched.height();
        return res;
    }

    if (norm.width() != m_stitched.width() || norm.height() != m_lastFrame.height()) {
        res.status = StitchResult::Status::Invalid;
        res.totalHeight = m_stitched.height();
        return res;
    }

    const int frameH = norm.height();
    const QVector<int> cols = buildSampleColumns(norm.width());
    const int numCols = cols.size();
    if (numCols <= 0) {
        res.status = StitchResult::Status::Invalid;
        res.totalHeight = m_stitched.height();
        return res;
    }

    const QVector<quint8> prevLuma = extractLumaMatrix(m_lastFrame, cols);
    const QVector<quint8> currLuma = extractLumaMatrix(norm, cols);

    // 1. 静止帧检测：中心 60% 区域对比上一帧
    const int centerStart = frameH / 5;
    const int centerH = std::max(1, (frameH * 3) / 5);
    const double stillMad = blockLumaMad(
      prevLuma.constData(), currLuma.constData(), numCols, centerStart, centerStart, centerH, 2);
    if (stillMad < 1.8) {
        res.status = StitchResult::Status::NoChange;
        res.totalHeight = m_stitched.height();
        res.matchError = stillMad;
        return res;
    }

    // 2. 自适应吸顶栏 (Sticky Header) 与吸底栏 (Sticky Footer) 检测
    int stickyTop = 0;
    const int maxStickyTop = static_cast<int>(frameH * 0.30);
    for (int y = 0; y < maxStickyTop; ++y) {
        if (rowLumaMad(prevLuma.constData(), currLuma.constData(), numCols, y, y) < 2.0) {
            ++stickyTop;
        } else {
            break;
        }
    }
    if (stickyTop < 4) {
        stickyTop = 0;
    }

    int stickyBottom = 0;
    const int maxStickyBottom = static_cast<int>(frameH * 0.25);
    for (int i = 0; i < maxStickyBottom; ++i) {
        const int y = frameH - 1 - i;
        if (y <= stickyTop) {
            break;
        }
        if (rowLumaMad(prevLuma.constData(), currLuma.constData(), numCols, y, y) < 2.0) {
            ++stickyBottom;
        } else {
            break;
        }
    }
    if (stickyBottom < 4) {
        stickyBottom = 0;
    }

    int contentTop = stickyTop;
    int contentBottom = frameH - stickyBottom;
    if (contentBottom - contentTop < 32) {
        stickyTop = 0;
        stickyBottom = 0;
        contentTop = 0;
        contentBottom = frameH;
    }
    const int contentH = contentBottom - contentTop;

    // 3. 向下滚动垂直位移搜索 (deltaY = prevY - probeStart)
    // 探测带尽量贴近内容顶部（前 15% 且偏移 <= 24px）且保持适中高度（20..48px），
    // 确保单次向下滚动高达 75%+ 视口高度时真实 deltaY 仍完整落在搜索范围内
    int probeH = std::clamp(contentH / 6, 20, 48);
    int probeStart = contentTop;
    const int maxProbeStart =
      std::min(contentTop + std::min(24, static_cast<int>(contentH * 0.15)),
               std::max(contentTop, contentBottom - probeH - 12));
    double probeStd = -1.0;
    for (int candY = contentTop; candY <= maxProbeStart; candY += 4) {
        const double s = blockLumaStdDev(currLuma.constData(), numCols, candY, probeH);
        if (s > probeStd) {
            probeStd = s;
            probeStart = candY;
        }
    }
    if (probeStd < 0.0) {
        probeStd = blockLumaStdDev(currLuma.constData(), numCols, probeStart, probeH);
    }
    const int minDeltaY = 2;
    const int maxDeltaY = contentBottom - probeH - probeStart;
    if (maxDeltaY < minDeltaY) {
        res.status = StitchResult::Status::NoMatch;
        res.totalHeight = m_stitched.height();
        return res;
    }

    struct Candidate
    {
        int deltaY;
        double err;
    };
    QVector<Candidate> allCoarse;
    allCoarse.reserve((maxDeltaY - minDeltaY) / 2 + 2);

    for (int dy = minDeltaY; dy <= maxDeltaY; dy += 2) {
        const int prevY = probeStart + dy;
        const double err = blockLumaMad(
          prevLuma.constData(), currLuma.constData(), numCols, prevY, probeStart, probeH, 1);
        allCoarse.append({ dy, err });
    }
    std::sort(allCoarse.begin(), allCoarse.end(), [](const Candidate& a, const Candidate& b) {
        return a.err < b.err;
    });

    // 挑选最多 10 个互相间隔 >= 6px 的分散候选谷底，防止周期性列表背景导致候选挤在同一假峰附近
    QVector<Candidate> diversePeaks;
    diversePeaks.reserve(10);
    for (const Candidate& c : allCoarse) {
        bool nearExisting = false;
        for (const Candidate& chosen : diversePeaks) {
            if (std::abs(chosen.deltaY - c.deltaY) < 6) {
                nearExisting = true;
                break;
            }
        }
        if (!nearExisting) {
            diversePeaks.append(c);
            if (diversePeaks.size() >= 10) {
                break;
            }
        }
    }

    int bestDelta = -1;
    double bestFullErr = std::numeric_limits<double>::max();
    QVector<int> checked;

    for (const Candidate& cand : diversePeaks) {
        const int dMin = std::max(minDeltaY, cand.deltaY - 2);
        const int dMax = std::min(maxDeltaY, cand.deltaY + 2);
        for (int dy = dMin; dy <= dMax; ++dy) {
            if (checked.contains(dy)) {
                continue;
            }
            checked.append(dy);

            const int overlapH = contentBottom - contentTop - dy;
            if (overlapH < 16) {
                continue;
            }
            // 新帧 [contentTop .. contentBottom - dy) 与上一帧 [contentTop + dy .. contentBottom) 全重叠校验
            const double fullErr = blockLumaMad(prevLuma.constData(),
                                                currLuma.constData(),
                                                numCols,
                                                contentTop + dy,
                                                contentTop,
                                                overlapH,
                                                1);
            if (fullErr < bestFullErr) {
                bestFullErr = fullErr;
                bestDelta = dy;
            }
        }
    }

    // 若探测带纹理过低，扩大全候选精细检验前移到完整内容区
    if (probeStd < 3.0 && bestDelta < 0) {
        res.status = StitchResult::Status::NoMatch;
        res.totalHeight = m_stitched.height();
        return res;
    }

    constexpr double kMaxAcceptMad = 14.0;
    if (bestDelta < minDeltaY || bestFullErr >= kMaxAcceptMad) {
        res.status = StitchResult::Status::NoMatch;
        res.totalHeight = m_stitched.height();
        res.matchError = bestFullErr;
        return res;
    }

    // 4. 执行拼接：保留 m_stitched 顶部到旧内容末行 [0..baseH)，再接新帧新增区及新底栏 [contentBottom - bestDelta .. frameH)
    const int baseH = std::max(0, m_stitched.height() - stickyBottom);
    const int appendSrcY = contentBottom - bestDelta;
    const int appendRows = frameH - appendSrcY;
    const int rawNewH = baseH + appendRows;
    const bool hitCap = (rawNewH > m_maxHeight);
    const int finalH = std::min(rawNewH, m_maxHeight);

    QImage next(m_stitched.width(), finalH, QImage::Format_RGB32);
    const int copyBaseRows = std::min(baseH, finalH);
    copyScanlines(m_stitched, 0, copyBaseRows, next, 0);

    const int copyAppendRows = std::max(0, finalH - copyBaseRows);
    copyScanlines(norm, appendSrcY, copyAppendRows, next, copyBaseRows);

    m_stitched = std::move(next);
    m_lastFrame = std::move(norm);
    ++m_frameCount;

    res.status = hitCap ? StitchResult::Status::MaxHeightReached
                        : StitchResult::Status::Appended;
    res.deltaY = bestDelta;
    res.totalHeight = m_stitched.height();
    res.matchError = bestFullErr;
    return res;
}
