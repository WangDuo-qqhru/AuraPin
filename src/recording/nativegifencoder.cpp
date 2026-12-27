// SPDX-License-Identifier: GPL-3.0-or-later

#include "nativegifencoder.h"

#include <QDir>
#include <QFileInfo>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

constexpr int kBayer4x4[4][4] = {
    { 0, 8, 2, 10 },
    { 12, 4, 14, 6 },
    { 3, 11, 1, 9 },
    { 15, 7, 13, 5 },
};

inline uint8_t quantizeToGlobalPalette(int r, int g, int b, int x, int y)
{
    const int dither = kBayer4x4[y & 3][x & 3] - 8;
    const int rq = std::clamp(r + dither * 3, 0, 255);
    const int gq = std::clamp(g + dither * 2, 0, 255);
    const int bq = std::clamp(b + dither * 3, 0, 255);

    // 接近纯灰阶时优先映射至 4 级灰阶或色彩立方体灰度对角线
    const int ri = (rq * 5 + 127) / 255; // 0..5 (6 档)
    const int gi = (gq * 6 + 127) / 255; // 0..6 (7 档)
    const int bi = (bq * 5 + 127) / 255; // 0..5 (6 档)
    return static_cast<uint8_t>(ri * 42 + gi * 6 + bi);
}

class LzwBitWriter
{
public:
    explicit LzwBitWriter(QFile& outFile)
      : m_file(outFile)
    {
        m_block.reserve(256);
    }

    void writeCode(int code, int bits)
    {
        m_bitBuf |= (static_cast<uint32_t>(code) << m_bitCount);
        m_bitCount += bits;
        while (m_bitCount >= 8) {
            emitByte(static_cast<uint8_t>(m_bitBuf & 0xFF));
            m_bitBuf >>= 8;
            m_bitCount -= 8;
        }
    }

    bool flush()
    {
        if (m_bitCount > 0) {
            emitByte(static_cast<uint8_t>(m_bitBuf & 0xFF));
            m_bitBuf = 0;
            m_bitCount = 0;
        }
        if (!flushSubBlock()) {
            return false;
        }
        const uint8_t terminator = 0;
        return m_file.write(reinterpret_cast<const char*>(&terminator), 1) == 1;
    }

    bool ok() const { return m_ok; }

private:
    void emitByte(uint8_t byte)
    {
        m_block.push_back(byte);
        if (m_block.size() == 255) {
            flushSubBlock();
        }
    }

    bool flushSubBlock()
    {
        if (m_block.empty()) {
            return true;
        }
        const uint8_t len = static_cast<uint8_t>(m_block.size());
        if (m_file.write(reinterpret_cast<const char*>(&len), 1) != 1 ||
            m_file.write(reinterpret_cast<const char*>(m_block.data()), len) !=
              static_cast<qint64>(len)) {
            m_ok = false;
            return false;
        }
        m_block.clear();
        return true;
    }

    QFile& m_file;
    std::vector<uint8_t> m_block;
    uint32_t m_bitBuf{ 0 };
    int m_bitCount{ 0 };
    bool m_ok{ true };
};

} // namespace

NativeGifEncoder::~NativeGifEncoder()
{
    if (m_open) {
        abort();
    }
}

void NativeGifEncoder::buildPalette()
{
    int idx = 0;
    for (int r = 0; r < 6; ++r) {
        for (int g = 0; g < 7; ++g) {
            for (int b = 0; b < 6; ++b) {
                m_palette[idx][0] = static_cast<uint8_t>(r * 255 / 5);
                m_palette[idx][1] = static_cast<uint8_t>(g * 255 / 6);
                m_palette[idx][2] = static_cast<uint8_t>(b * 255 / 5);
                ++idx;
            }
        }
    }
    // 余下 4 个槽位（252..255）补充中灰与纯白/黑
    const uint8_t extra[4][3] = {
        { 42, 42, 42 },
        { 128, 128, 128 },
        { 212, 212, 212 },
        { 255, 255, 255 },
    };
    for (int i = 0; i < 4; ++i) {
        m_palette[252 + i][0] = extra[i][0];
        m_palette[252 + i][1] = extra[i][1];
        m_palette[252 + i][2] = extra[i][2];
    }
}

bool NativeGifEncoder::writeBytes(const void* data, qint64 len)
{
    return m_file.write(static_cast<const char*>(data), len) == len;
}

bool NativeGifEncoder::writeByte(uint8_t b)
{
    return writeBytes(&b, 1);
}

bool NativeGifEncoder::writeU16(uint16_t v)
{
    const uint8_t buf[2] = { static_cast<uint8_t>(v & 0xFF),
                             static_cast<uint8_t>((v >> 8) & 0xFF) };
    return writeBytes(buf, 2);
}

bool NativeGifEncoder::begin(const QString& outputPath,
                             int width,
                             int height,
                             int fps,
                             QString* errorOut)
{
    if (m_open) {
        abort();
    }
    if (width <= 0 || height <= 0 || width > 65535 || height > 65535) {
        if (errorOut) {
            *errorOut = QStringLiteral("GIF 录制尺寸无效");
        }
        return false;
    }

    QFileInfo info(outputPath);
    QDir().mkpath(info.absolutePath());

    m_outputPath = outputPath;
    m_file.setFileName(outputPath);
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut) {
            *errorOut = QStringLiteral("无法创建 GIF 输出文件: %1")
                          .arg(m_file.errorString());
        }
        return false;
    }

    m_width = width;
    m_height = height;
    const int clampedFps = std::clamp(fps, 1, 50);
    m_delayCs = std::max(2, static_cast<int>(std::lround(100.0 / clampedFps)));
    m_hasFirstFrame = false;

    buildPalette();
    m_prevIndices.assign(static_cast<size_t>(m_width) * m_height, 0);
    m_currIndices.assign(static_cast<size_t>(m_width) * m_height, 0);

    // 1. GIF89a Header
    if (!writeBytes("GIF89a", 6)) {
        abort();
        return false;
    }

    // 2. Logical Screen Descriptor (Global Color Table Flag = 1, 8-bit = 7, size = 256)
    writeU16(static_cast<uint16_t>(m_width));
    writeU16(static_cast<uint16_t>(m_height));
    writeByte(0xF7); // 1(GCT) | 111(8-bit color res) | 0(unsorted) | 111(2^(7+1)=256)
    writeByte(0x00); // Background color index
    writeByte(0x00); // Pixel aspect ratio

    // 3. Global Color Table (256 * 3 = 768 bytes)
    if (!writeBytes(m_palette, sizeof(m_palette))) {
        abort();
        return false;
    }

    // 4. Netscape 2.0 Application Extension (loop=0 无限循环)
    const uint8_t netscapeExt[19] = {
        0x21, 0xFF, 0x0B,
        'N',  'E',  'T',  'S', 'C', 'A', 'P', 'E', '2', '.', '0',
        0x03, 0x01, 0x00, 0x00, 0x00
    };
    if (!writeBytes(netscapeExt, sizeof(netscapeExt))) {
        abort();
        return false;
    }

    m_open = true;
    return true;
}

bool NativeGifEncoder::addFrame(const uint8_t* bgraData,
                                int strideBytes,
                                QString* errorOut)
{
    if (!m_open || !bgraData || strideBytes < m_width * 4) {
        if (errorOut) {
            *errorOut = QStringLiteral("GIF 帧缓冲区无效");
        }
        return false;
    }

    for (int y = 0; y < m_height; ++y) {
        const uint8_t* row = bgraData + static_cast<size_t>(y) * strideBytes;
        uint8_t* dst = m_currIndices.data() + static_cast<size_t>(y) * m_width;
        for (int x = 0; x < m_width; ++x) {
            const uint8_t b = row[x * 4 + 0];
            const uint8_t g = row[x * 4 + 1];
            const uint8_t r = row[x * 4 + 2];
            dst[x] = quantizeToGlobalPalette(r, g, b, x, y);
        }
    }

    int left = 0;
    int top = 0;
    int right = m_width - 1;
    int bottom = m_height - 1;

    if (m_hasFirstFrame) {
        int minX = m_width;
        int minY = m_height;
        int maxX = -1;
        int maxY = -1;
        for (int y = 0; y < m_height; ++y) {
            const size_t rowOff = static_cast<size_t>(y) * m_width;
            for (int x = 0; x < m_width; ++x) {
                if (m_currIndices[rowOff + x] != m_prevIndices[rowOff + x]) {
                    minX = std::min(minX, x);
                    minY = std::min(minY, y);
                    maxX = std::max(maxX, x);
                    maxY = std::max(maxY, y);
                }
            }
        }
        if (maxX < minX || maxY < minY) {
            // 画面完全无变化：写一个 1x1 最小块保持帧节奏
            left = 0;
            top = 0;
            right = 0;
            bottom = 0;
        } else {
            left = minX;
            top = minY;
            right = maxX;
            bottom = maxY;
        }
    }

    const int subW = right - left + 1;
    const int subH = bottom - top + 1;

    // 1. Graphics Control Extension (disposal=1 keep previous, delay=m_delayCs)
    writeByte(0x21);
    writeByte(0xF9);
    writeByte(0x04);
    writeByte(0x04); // disposal method 1 (Do not dispose)
    writeU16(static_cast<uint16_t>(m_delayCs));
    writeByte(0x00); // transparent index (unused)
    writeByte(0x00);

    // 2. Image Descriptor
    writeByte(0x2C);
    writeU16(static_cast<uint16_t>(left));
    writeU16(static_cast<uint16_t>(top));
    writeU16(static_cast<uint16_t>(subW));
    writeU16(static_cast<uint16_t>(subH));
    writeByte(0x00); // no local color table, not interlaced

    // 3. 抽取脏矩形像素并 LZW 编码
    std::vector<uint8_t> subPixels;
    subPixels.resize(static_cast<size_t>(subW) * subH);
    for (int y = 0; y < subH; ++y) {
        const uint8_t* srcRow =
          m_currIndices.data() + static_cast<size_t>(top + y) * m_width + left;
        std::memcpy(subPixels.data() + static_cast<size_t>(y) * subW,
                    srcRow,
                    static_cast<size_t>(subW));
    }
    writeLzwImageData(subPixels);

    m_prevIndices.swap(m_currIndices);
    m_hasFirstFrame = true;
    return m_file.error() == QFile::NoError;
}

void NativeGifEncoder::writeLzwImageData(const std::vector<uint8_t>& indices)
{
    constexpr int kMinCodeSize = 8;
    constexpr int kClearCode = 256;
    constexpr int kEoiCode = 257;
    constexpr int kMaxDictSize = 4096;

    writeByte(static_cast<uint8_t>(kMinCodeSize));
    LzwBitWriter writer(m_file);

    // 开放地址哈希表加速 (prefix << 8 | suffix) -> code 查询
    constexpr int kHashSize = 8192;
    std::vector<int32_t> hashKeys(kHashSize, -1);
    std::vector<int16_t> hashVals(kHashSize, -1);

    int codeSize = kMinCodeSize + 1; // 初始 9 bits
    int nextCode = kEoiCode + 1;     // 258

    auto resetDict = [&]() {
        std::fill(hashKeys.begin(), hashKeys.end(), -1);
        codeSize = kMinCodeSize + 1;
        nextCode = kEoiCode + 1;
    };

    writer.writeCode(kClearCode, codeSize);
    if (indices.empty()) {
        writer.writeCode(kEoiCode, codeSize);
        writer.flush();
        return;
    }

    int prefix = indices[0];
    for (size_t i = 1; i < indices.size(); ++i) {
        const uint8_t k = indices[i];
        const int32_t key = (prefix << 8) | k;
        int slot = static_cast<int>((static_cast<uint32_t>(key) * 2654435761u) &
                                    (kHashSize - 1));
        int found = -1;
        while (hashKeys[slot] != -1) {
            if (hashKeys[slot] == key) {
                found = hashVals[slot];
                break;
            }
            slot = (slot + 1) & (kHashSize - 1);
        }

        if (found != -1) {
            prefix = found;
        } else {
            writer.writeCode(prefix, codeSize);
            if (nextCode < kMaxDictSize) {
                hashKeys[slot] = key;
                hashVals[slot] = static_cast<int16_t>(nextCode);
                if (nextCode == (1 << codeSize) && codeSize < 12) {
                    ++codeSize;
                }
                ++nextCode;
            } else {
                writer.writeCode(kClearCode, codeSize);
                resetDict();
            }
            prefix = k;
        }
    }

    writer.writeCode(prefix, codeSize);
    writer.writeCode(kEoiCode, codeSize);
    writer.flush();
}

bool NativeGifEncoder::finish(QString* errorOut)
{
    if (!m_open) {
        return false;
    }
    const bool trailerOk = writeByte(0x3B);
    m_file.flush();
    const bool ioOk = (m_file.error() == QFile::NoError) && trailerOk;
    if (!ioOk && errorOut) {
        *errorOut = QStringLiteral("写入 GIF 结束标记失败");
    }
    m_file.close();
    m_open = false;
    m_prevIndices.clear();
    m_prevIndices.shrink_to_fit();
    m_currIndices.clear();
    m_currIndices.shrink_to_fit();
    return ioOk;
}

void NativeGifEncoder::abort()
{
    if (m_file.isOpen()) {
        m_file.close();
    }
    if (!m_outputPath.isEmpty()) {
        QFile::remove(m_outputPath);
    }
    m_open = false;
    m_prevIndices.clear();
    m_prevIndices.shrink_to_fit();
    m_currIndices.clear();
    m_currIndices.shrink_to_fit();
}
