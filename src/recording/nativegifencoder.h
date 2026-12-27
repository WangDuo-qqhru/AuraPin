// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QFile>
#include <QString>
#include <cstdint>
#include <vector>

// 纯 C++ GIF89a 流式编码器：256 色全局调色板（6x7x6 色彩立方 + 4 级灰阶）+
// 4x4 Bayer 有序抖动 + 帧间脏矩形裁剪 + 可变位宽 LZW 压缩，零第三方依赖。
class NativeGifEncoder
{
public:
    NativeGifEncoder() = default;
    ~NativeGifEncoder();

    NativeGifEncoder(const NativeGifEncoder&) = delete;
    NativeGifEncoder& operator=(const NativeGifEncoder&) = delete;

    bool begin(const QString& outputPath,
               int width,
               int height,
               int fps,
               QString* errorOut = nullptr);

    // 输入为 top-down 32-bit BGRA / RGB32 像素数据（至少 width * 4 字节）
    bool addFrame(const uint8_t* bgraData,
                  int strideBytes,
                  QString* errorOut = nullptr);

    bool finish(QString* errorOut = nullptr);
    void abort();

    bool isOpen() const { return m_open; }

private:
    void buildPalette();
    void writeLzwImageData(const std::vector<uint8_t>& indices);
    bool writeBytes(const void* data, qint64 len);
    bool writeByte(uint8_t b);
    bool writeU16(uint16_t v);

    QFile m_file;
    QString m_outputPath;
    int m_width{ 0 };
    int m_height{ 0 };
    int m_delayCs{ 7 };
    bool m_open{ false };
    bool m_hasFirstFrame{ false };

    uint8_t m_palette[256][3]{};
    std::vector<uint8_t> m_prevIndices;
    std::vector<uint8_t> m_currIndices;
};
