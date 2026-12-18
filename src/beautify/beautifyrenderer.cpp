// SPDX-License-Identifier: GPL-3.0-or-later

#include "beautifyrenderer.h"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QRectF>
#include <algorithm>

QVector<BeautifyPresetInfo> BeautifyRenderer::presets()
{
    return {
        { BeautifyPreset::AuroraCyan,
          QStringLiteral("极光青蓝"),
          QColor(0x0E, 0xA5, 0xE9),
          QColor(0x25, 0x63, 0xEB),
          false,
          false },
        { BeautifyPreset::NebulaPurple,
          QStringLiteral("星云幻紫"),
          QColor(0x7C, 0x3A, 0xED),
          QColor(0xEC, 0x48, 0x99),
          true,
          false },
        { BeautifyPreset::LiquidFrost,
          QStringLiteral("冰晶液态"),
          QColor(0xE0, 0xF2, 0xFE),
          QColor(0xC7, 0xD2, 0xFE),
          false,
          false },
        { BeautifyPreset::ObsidianDark,
          QStringLiteral("曜石暗夜"),
          QColor(0x0F, 0x17, 0x2A),
          QColor(0x1E, 0x29, 0x3B),
          true,
          false },
        { BeautifyPreset::PureLight,
          QStringLiteral("纯净浅灰"),
          QColor(0xF8, 0xFA, 0xFC),
          QColor(0xE2, 0xE8, 0xF0),
          false,
          false },
        { BeautifyPreset::Transparent,
          QStringLiteral("透明背景"),
          QColor(0, 0, 0, 0),
          QColor(0, 0, 0, 0),
          false,
          true },
    };
}

BeautifyPresetInfo BeautifyRenderer::presetInfo(BeautifyPreset preset)
{
    const auto all = presets();
    for (const auto& p : all) {
        if (p.preset == preset) {
            return p;
        }
    }
    return all.first();
}

QImage BeautifyRenderer::render(const QImage& source,
                                const BeautifyOptions& options)
{
    if (source.isNull() || source.width() <= 0 || source.height() <= 0) {
        return {};
    }

    const int pad = std::clamp(options.padding, 0, 96);
    const int frameH = options.windowFrame ? kWindowFrameHeight : 0;
    const int cardW = source.width();
    const int cardH = source.height() + frameH;
    const int outW = cardW + pad * 2;
    const int outH = cardH + pad * 2;
    const qreal maxRadius = std::min(cardW, cardH) * 0.5;
    const qreal radius =
      std::min<qreal>(std::clamp(options.cornerRadius, 0, 48), maxRadius);
    const int shadowR =
      options.shadowEnabled ? std::clamp(options.shadowRadius, 0, 48) : 0;

    QImage out(outW, outH, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);

    QPainter p(&out);
    if (!p.isActive()) {
        return out;
    }
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const BeautifyPresetInfo info = presetInfo(options.preset);

    // 1. 渐变背景层（透明预设跳过）
    if (!info.transparent) {
        QLinearGradient bgGrad(0, 0, outW, outH);
        bgGrad.setColorAt(0.0, info.startColor);
        bgGrad.setColorAt(1.0, info.endColor);
        p.fillRect(QRectF(0, 0, outW, outH), bgGrad);

        // 柔和极光局部光晕提升层次感
        QRadialGradient gloss(QPointF(outW * 0.22, outH * 0.16),
                              std::max(outW, outH) * 0.68);
        gloss.setColorAt(0.0, QColor(255, 255, 255, info.darkFrame ? 36 : 74));
        gloss.setColorAt(1.0, Qt::transparent);
        p.fillRect(QRectF(0, 0, outW, outH), gloss);
    }

    const QRectF cardRect(pad, pad, cardW, cardH);

    // 2. 多层平滑扩散阴影（避免 Qt GraphicsEffect 离屏限制，支持任意线程与单测）
    if (shadowR > 0) {
        constexpr int kLayers = 8;
        const qreal yShift = std::max<qreal>(2.0, shadowR * 0.25);
        for (int i = kLayers; i >= 1; --i) {
            const qreal frac = static_cast<qreal>(i) / kLayers;
            const qreal spread = shadowR * frac * 0.68;
            const int alpha = qRound((1.0 - frac * 0.78) * 34.0);
            if (alpha <= 0) {
                continue;
            }
            const QRectF sr = cardRect.adjusted(-spread,
                                                -spread + yShift * frac,
                                                spread,
                                                spread + yShift * frac);
            QPainterPath sp;
            sp.addRoundedRect(sr, radius + spread * 0.45, radius + spread * 0.45);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(8, 12, 24, alpha));
            p.drawPath(sp);
        }
    }

    // 3. 卡片裁剪区域（圆角 + 可选窗口装饰顶栏 + 截图主体）
    QPainterPath cardClip;
    cardClip.addRoundedRect(cardRect, radius, radius);
    p.save();
    p.setClipPath(cardClip);

    if (frameH > 0) {
        const QRectF barRect(cardRect.left(), cardRect.top(), cardW, frameH);
        const QColor barBg =
          info.darkFrame ? QColor(24, 30, 44) : QColor(245, 247, 250);
        const QColor barSep =
          info.darkFrame ? QColor(255, 255, 255, 28) : QColor(0, 0, 0, 22);
        p.fillRect(barRect, barBg);
        p.setPen(QPen(barSep, 1.0));
        p.drawLine(QPointF(barRect.left(), barRect.bottom() - 0.5),
                   QPointF(barRect.right(), barRect.bottom() - 0.5));

        const QColor dots[3] = { QColor(0xFF, 0x5F, 0x56),
                                 QColor(0xFF, 0xBD, 0x2E),
                                 QColor(0x27, 0xC9, 0x3F) };
        const qreal cy = barRect.top() + frameH * 0.5;
        p.setPen(Qt::NoPen);
        for (int i = 0; i < 3; ++i) {
            p.setBrush(dots[i]);
            p.drawEllipse(QPointF(barRect.left() + 16.0 + i * 18.0, cy), 5.0, 5.0);
        }
    }

    const QRectF imgTarget(
      cardRect.left(), cardRect.top() + frameH, source.width(), source.height());
    p.drawImage(imgTarget, source);
    p.restore();

    // 4. 极细晶透描边收口
    p.setPen(QPen(QColor(255, 255, 255, info.transparent ? 115 : 85), 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(cardRect.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);

    p.end();
    return out;
}
