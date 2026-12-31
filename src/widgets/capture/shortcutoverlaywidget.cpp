// SPDX-License-Identifier: GPL-3.0-or-later

#include "shortcutoverlaywidget.h"
#include "utils/confighandler.h"
#include "utils/liquidglasstheme.h"
#include "utils/shortcutmatcher.h"

#include <QFont>
#include <QFontMetrics>
#include <QPainter>
#include <algorithm>

ShortcutOverlayWidget::ShortcutOverlayWidget(QWidget* parent)
  : QWidget(parent)
{
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_TranslucentBackground);

    ConfigHandler cfg;
    auto lbl = [&cfg](const QString& key) {
        return ShortcutMatcher::displayLabel(cfg.shortcut(key));
    };

    m_rows = {
        { QStringLiteral("W / A / S / D"), QStringLiteral("移动鼠标光标 / 微调选区") },
        { QStringLiteral("Tab / 滚轮"), QStringLiteral("切换完整窗口与控件层级") },
        { lbl(QStringLiteral("TYPE_OCR")), QStringLiteral("检测文本并复制") },
        { QStringLiteral("%1 / %2")
            .arg(lbl(QStringLiteral("TYPE_LONG_CAPTURE")),
                 lbl(QStringLiteral("TYPE_RECORD_SCREEN"))),
          QStringLiteral("滚动长截图 / 区域录屏 GIF") },
        { lbl(QStringLiteral("TYPE_BEAUTIFY")), QStringLiteral("美化导出（圆角/阴影/渐变）") },
        { lbl(QStringLiteral("TYPE_LAN_SEND")), QStringLiteral("局域网发送到其他电脑") },
        { lbl(QStringLiteral("TYPE_AUTO_FIT")), QStringLiteral("任意位置自适应贴合内容") },
        { QStringLiteral("Alt"), QStringLiteral("视觉边缘吸附") },
        { lbl(QStringLiteral("TYPE_TOGGLE_CURSOR")), QStringLiteral("显示或隐藏光标") },
        { lbl(QStringLiteral("TYPE_PIN")), QStringLiteral("贴图到屏幕") },
        { lbl(QStringLiteral("TYPE_CLEAR_ANNOTATIONS")), QStringLiteral("清除所有标注") },
        { QStringLiteral("Esc"), QStringLiteral("取消本次截图") },
    };

    m_helpKeyLabel = lbl(QStringLiteral("TYPE_TOGGLE_SHORTCUT_HELP"));

    setFixedSize(288, 364);
    repositionInParent();
}

void ShortcutOverlayWidget::setGlassBackdrop(const QPixmap& blurred,
                                             const QSize& canvasSize)
{
    m_blurredBackdrop = blurred;
    m_canvasSize = canvasSize;
    update();
}

void ShortcutOverlayWidget::repositionInParent()
{
    if (!parentWidget()) {
        return;
    }
    const int margin = 14;
    move(margin, std::max(margin, parentWidget()->height() - height() - margin));
    update();
}

void ShortcutOverlayWidget::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    if (!p.isActive()) {
        return;
    }
    p.setRenderHint(QPainter::Antialiasing, true);

    const auto pal = LiquidGlass::currentPalette();
    LiquidGlass::paintFrostedPanel(p,
                                   QRectF(rect()),
                                   12.0,
                                   m_blurredBackdrop,
                                   m_canvasSize,
                                   pos(),
                                   pal);

    QFont keyFont(QStringLiteral("Microsoft YaHei UI"), 8);
    keyFont.setBold(true);
    QFont labelFont(QStringLiteral("Microsoft YaHei UI"), 8);
    QFontMetrics kfm(keyFont);

    int y = 12;
    const int rowH = 26;
    const int keyAreaRight = 108;

    for (const auto& row : m_rows) {
        p.setFont(keyFont);
        const int kw = std::max(24, kfm.horizontalAdvance(row.first) + 14);
        const int kx = keyAreaRight - kw;
        QRectF capRect(kx, y + 2, kw, 20);
        p.setPen(QPen(pal.cardBorder, 1));
        p.setBrush(pal.cardBg);
        p.drawRoundedRect(capRect, 5, 5);

        p.setPen(pal.textPrimary);
        p.drawText(capRect, Qt::AlignCenter, row.first);

        p.setFont(labelFont);
        p.setPen(pal.textPrimary);
        p.drawText(QRect(keyAreaRight + 10, y, width() - keyAreaRight - 18, 24),
                   Qt::AlignLeft | Qt::AlignVCenter,
                   row.second);
        y += rowH;
    }

    p.setPen(pal.divider);
    p.drawLine(14, height() - 32, width() - 14, height() - 32);

    QFont footFont(QStringLiteral("Microsoft YaHei UI"), 8);
    p.setFont(footFont);
    p.setPen(pal.textSecondary);
    p.drawText(QRect(12, height() - 28, width() - 24, 22),
               Qt::AlignCenter,
               QStringLiteral("%1: 显示/隐藏快捷键提示").arg(m_helpKeyLabel));
}
