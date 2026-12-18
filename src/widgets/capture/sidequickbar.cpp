// SPDX-License-Identifier: GPL-3.0-or-later

#include "sidequickbar.h"
#include "utils/confighandler.h"
#include "utils/liquidglasstheme.h"
#include "utils/shortcutmatcher.h"

#include <QEnterEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QVBoxLayout>
#include <algorithm>

namespace {

QIcon drawAutoFitIcon(const QColor& ink)
{
    QPixmap pm(18, 18);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(ink, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(3, 6, 3, 3);
    p.drawLine(3, 3, 6, 3);
    p.drawLine(12, 3, 15, 3);
    p.drawLine(15, 3, 15, 6);
    p.drawLine(3, 12, 3, 15);
    p.drawLine(3, 15, 6, 15);
    p.drawLine(12, 15, 15, 15);
    p.drawLine(15, 15, 15, 12);
    p.drawRect(QRectF(6, 6, 6, 6));
    return QIcon(pm);
}

QIcon drawFullScreenIcon(const QColor& ink)
{
    QPixmap pm(18, 18);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(ink, 1.6, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(3, 7, 3, 3);
    p.drawLine(3, 3, 7, 3);
    p.drawLine(11, 15, 15, 15);
    p.drawLine(15, 15, 15, 11);
    p.drawLine(4, 4, 7, 7);
    p.drawLine(14, 14, 11, 11);
    return QIcon(pm);
}

QIcon drawCursorIcon(bool active, const QColor& ink, const QColor& accent)
{
    QPixmap pm(18, 18);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath arrow;
    arrow.moveTo(5, 3);
    arrow.lineTo(5, 14);
    arrow.lineTo(8.5, 11);
    arrow.lineTo(11, 15);
    arrow.lineTo(12.6, 14.1);
    arrow.lineTo(10.1, 10.1);
    arrow.lineTo(14, 9.6);
    arrow.closeSubpath();
    const QColor c = active ? accent : ink;
    p.setPen(QPen(c, 1.2));
    p.setBrush(c);
    p.drawPath(arrow);
    return QIcon(pm);
}

QIcon drawReselectIcon(const QColor& ink)
{
    QPixmap pm(18, 18);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(ink, 1.6, Qt::SolidLine, Qt::RoundCap));
    p.drawArc(QRectF(3.5, 3.5, 11, 11), 35 * 16, 285 * 16);
    p.drawLine(13.5, 3.5, 14.5, 6.5);
    p.drawLine(14.5, 6.5, 11.5, 6.5);
    return QIcon(pm);
}

class FrostedGlassOrbButton : public QPushButton
{
public:
    FrostedGlassOrbButton(const QPixmap* blurred,
                          const QSize* canvasSize,
                          QWidget* parent = nullptr)
      : QPushButton(parent)
      , m_blurred(blurred)
      , m_canvasSize(canvasSize)
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setFixedSize(32, 32);
        setIconSize(QSize(18, 18));
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::PointingHandCursor);
    }

protected:
    void enterEvent(QEnterEvent* e) override
    {
        m_hovered = true;
        update();
        QPushButton::enterEvent(e);
    }

    void leaveEvent(QEvent* e) override
    {
        m_hovered = false;
        update();
        QPushButton::leaveEvent(e);
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        if (!p.isActive()) {
            return;
        }
        p.setRenderHint(QPainter::Antialiasing, true);

        const auto pal = LiquidGlass::currentPalette();
        const QPoint topLeftInCanvas =
          parentWidget() ? (parentWidget()->pos() + pos()) : pos();
        const QRectF orbRect = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        LiquidGlass::paintFrostedPanel(
          p,
          orbRect,
          orbRect.width() * 0.5,
          m_blurred ? *m_blurred : QPixmap(),
          m_canvasSize ? *m_canvasSize : QSize(),
          topLeftInCanvas,
          pal);

        if (m_hovered || isDown()) {
            p.setPen(QPen(pal.accent, 1.4));
            p.setBrush(isDown() ? pal.pressedBg : pal.accentSoft);
            p.drawEllipse(orbRect.adjusted(0.6, 0.6, -0.6, -0.6));
        }

        const QPixmap pm = icon().pixmap(iconSize());
        const QPoint iconPos((width() - pm.width() / pm.devicePixelRatio()) / 2,
                             (height() - pm.height() / pm.devicePixelRatio()) / 2);
        p.drawPixmap(iconPos, pm);
    }

private:
    const QPixmap* m_blurred{ nullptr };
    const QSize* m_canvasSize{ nullptr };
    bool m_hovered{ false };
};

} // namespace

SideQuickBar::SideQuickBar(QWidget* parent)
  : QWidget(parent)
{
    setAttribute(Qt::WA_NoMousePropagation);
    setAttribute(Qt::WA_TranslucentBackground);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(7);

    ConfigHandler cfg;
    auto tipWithKey = [&cfg](const QString& label, const QString& key) {
        const QString hk = cfg.shortcut(key);
        if (hk.trimmed().isEmpty()) {
            return label;
        }
        return QStringLiteral("%1 (%2)").arg(label,
                                             ShortcutMatcher::displayLabel(hk));
    };

    m_autoFitBtn = makeCircleButton(
      tipWithKey(QStringLiteral("自适应贴合内容边缘"),
                 QStringLiteral("TYPE_AUTO_FIT")));
    m_fullScreenBtn = makeCircleButton(
      tipWithKey(QStringLiteral("全屏选区"), QStringLiteral("TYPE_SELECT_ALL")));
    m_cursorBtn = makeCircleButton(
      tipWithKey(QStringLiteral("显示/隐藏光标"),
                 QStringLiteral("TYPE_TOGGLE_CURSOR")));
    m_reselectBtn = makeCircleButton(QStringLiteral("重新识别/框选"));

    connect(
      m_autoFitBtn, &QPushButton::clicked, this, &SideQuickBar::autoFitClicked);
    connect(m_fullScreenBtn,
            &QPushButton::clicked,
            this,
            &SideQuickBar::selectAllClicked);
    connect(
      m_cursorBtn, &QPushButton::clicked, this, &SideQuickBar::toggleCursorClicked);
    connect(
      m_reselectBtn, &QPushButton::clicked, this, &SideQuickBar::reselectClicked);

    layout->addWidget(m_autoFitBtn);
    layout->addWidget(m_fullScreenBtn);
    layout->addWidget(m_cursorBtn);
    layout->addWidget(m_reselectBtn);

    refreshIcons();
    adjustSize();
    hide();
}

QPushButton* SideQuickBar::makeCircleButton(const QString& tooltip)
{
    auto* btn = new FrostedGlassOrbButton(&m_blurredBackdrop, &m_canvasSize, this);
    btn->setToolTip(tooltip);
    return btn;
}

void SideQuickBar::setGlassBackdrop(const QPixmap& blurred,
                                    const QSize& canvasSize)
{
    m_blurredBackdrop = blurred;
    m_canvasSize = canvasSize;
    refreshIcons();
    update();
}

void SideQuickBar::setCursorIncluded(bool included)
{
    m_cursorIncluded = included;
    refreshIcons();
}

void SideQuickBar::refreshIcons()
{
    const auto pal = LiquidGlass::currentPalette();
    m_autoFitBtn->setIcon(drawAutoFitIcon(pal.textPrimary));
    m_fullScreenBtn->setIcon(drawFullScreenIcon(pal.textPrimary));
    m_cursorBtn->setIcon(
      drawCursorIcon(m_cursorIncluded, pal.textPrimary, pal.accent));
    m_reselectBtn->setIcon(drawReselectIcon(pal.textPrimary));
}

void SideQuickBar::updatePosition(const QRect& selection, const QRect& bounds)
{
    if (selection.isEmpty()) {
        hide();
        return;
    }

    adjustSize();
    const QSize sz = sizeHint();
    const int gap = 8;

    int x = selection.right() + gap;
    if (x + sz.width() > bounds.right() - 4) {
        x = std::max(bounds.left() + 8, selection.right() - sz.width() - 8);
    }
    int y = selection.top();
    y = qBound(bounds.top() + 6,
               y,
               std::max(bounds.top() + 6, bounds.bottom() - sz.height() - 6));

    move(x, y);
    raise();
    update();
    show();
}
