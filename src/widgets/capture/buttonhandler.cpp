// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "buttonhandler.h"
#include "tools/capturetool.h"
#include "utils/confighandler.h"
#include "utils/liquidglasstheme.h"
#include "utils/shortcutmatcher.h"

#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QIcon>
#include <QPainter>
#include <QPoint>
#include <QPushButton>
#include <QWidget>
#include <algorithm>

namespace {

class FrostedToolbarFrame : public QFrame
{
public:
    explicit FrostedToolbarFrame(QWidget* parent = nullptr)
      : QFrame(parent)
    {
        setAttribute(Qt::WA_TranslucentBackground);
    }

    void setBackdrop(const QPixmap& blurred, const QSize& canvasSize)
    {
        m_blurred = blurred;
        m_canvasSize = canvasSize;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        if (!p.isActive()) {
            return;
        }
        LiquidGlass::paintFrostedPanel(p,
                                       QRectF(rect()),
                                       12.0,
                                       m_blurred,
                                       m_canvasSize,
                                       pos(),
                                       LiquidGlass::currentPalette());
    }

private:
    QPixmap m_blurred;
    QSize m_canvasSize;
};

bool isActionTool(CaptureTool::Type t)
{
    switch (t) {
        case CaptureTool::TYPE_UNDO:
        case CaptureTool::TYPE_REDO:
        case CaptureTool::TYPE_PIN:
        case CaptureTool::TYPE_SAVE:
        case CaptureTool::TYPE_EXIT:
        case CaptureTool::TYPE_COPY:
        case CaptureTool::TYPE_ACCEPT:
#ifdef ENABLE_IMGUR
        case CaptureTool::TYPE_IMAGEUPLOADER:
#endif
#if !defined(Q_OS_MACOS)
        case CaptureTool::TYPE_OPEN_APP:
#endif
            return true;
        default:
            return false;
    }
}

} // namespace

ButtonHandler::ButtonHandler(const QVector<CaptureToolButton*>& v,
                             QObject* parent)
  : QObject(parent)
  , m_parentWidget(qobject_cast<QWidget*>(parent))
{
    init();
    setButtons(v);
}

ButtonHandler::ButtonHandler(QObject* parent)
  : QObject(parent)
  , m_parentWidget(qobject_cast<QWidget*>(parent))
{
    init();
}

void ButtonHandler::init()
{
    if (!m_parentWidget) {
        return;
    }
    const auto pal = LiquidGlass::currentPalette();

    auto* frame = new FrostedToolbarFrame(m_parentWidget);
    frame->setBackdrop(m_blurredBackdrop, m_canvasSize);
    m_toolbar = frame;
    m_toolbar->setObjectName(QStringLiteral("ModernCaptureToolbar"));
    m_toolbar->setAttribute(Qt::WA_NoMousePropagation);
    m_toolbar->setCursor(Qt::ArrowCursor);
    m_toolbar->setStyleSheet(QStringLiteral("QFrame#ModernCaptureToolbar { background: transparent; border: none; }"));

    auto* shadow = new QGraphicsDropShadowEffect(m_toolbar);
    shadow->setBlurRadius(20);
    shadow->setOffset(0, 4);
    shadow->setColor(QColor(0, 0, 0, pal.dark ? 110 : 62));
    m_toolbar->setGraphicsEffect(shadow);

    auto* layout = new QHBoxLayout(m_toolbar);
    layout->setContentsMargins(10, 6, 10, 6);
    layout->setSpacing(3);

    QPixmap ocrPm(20, 20);
    ocrPm.fill(Qt::transparent);
    {
        QPainter op(&ocrPm);
        op.setRenderHint(QPainter::Antialiasing, true);
        const QColor ink = pal.textPrimary;
        op.setPen(QPen(ink, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        // Four scanner corners
        op.drawPolyline(QPolygonF({ QPointF(3.0, 6.5), QPointF(3.0, 3.0), QPointF(6.5, 3.0) }));
        op.drawPolyline(QPolygonF({ QPointF(13.5, 3.0), QPointF(17.0, 3.0), QPointF(17.0, 6.5) }));
        op.drawPolyline(QPolygonF({ QPointF(3.0, 13.5), QPointF(3.0, 17.0), QPointF(6.5, 17.0) }));
        op.drawPolyline(QPolygonF({ QPointF(13.5, 17.0), QPointF(17.0, 17.0), QPointF(17.0, 13.5) }));
        QFont f = op.font();
        f.setPixelSize(10);
        f.setBold(true);
        op.setFont(f);
        op.drawText(QRectF(3.0, 3.0, 14.0, 14.0),
                    Qt::AlignCenter,
                    QStringLiteral("A"));
    }
    auto formatTip = [](const QString& label, const QString& actionKey) {
        const QString hk = ConfigHandler().shortcut(actionKey);
        if (hk.trimmed().isEmpty()) {
            return label;
        }
        return QStringLiteral("%1 (%2)").arg(label,
                                             ShortcutMatcher::displayLabel(hk));
    };

    m_ocrBtn = new QPushButton(m_toolbar);
    m_ocrBtn->setIcon(QIcon(ocrPm));
    m_ocrBtn->setIconSize(QSize(18, 18));
    m_ocrBtn->setFixedSize(30, 30);
    m_ocrBtn->setCursor(Qt::PointingHandCursor);
    m_ocrBtn->setToolTip(
      formatTip(QStringLiteral("提取图像中的文字"), QStringLiteral("TYPE_OCR")));
    m_ocrBtn->setStyleSheet(
      QStringLiteral(
        "QPushButton { border: 1px solid transparent; border-radius: 8px; "
        "background: transparent; }"
        "QPushButton:hover { background-color: %1; }"
        "QPushButton:pressed { background-color: %2; }")
        .arg(pal.hoverBg.name(QColor::HexArgb),
             pal.pressedBg.name(QColor::HexArgb)));
    connect(m_ocrBtn,
            &QPushButton::clicked,
            this,
            &ButtonHandler::ocrButtonClicked);

    const QString actionBtnStyle = m_ocrBtn->styleSheet();

    // 滚动长截图图标 (L)
    QPixmap longPm(20, 20);
    longPm.fill(Qt::transparent);
    {
        QPainter lp(&longPm);
        lp.setRenderHint(QPainter::Antialiasing, true);
        const QColor ink = pal.textPrimary;
        lp.setPen(QPen(ink, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        lp.drawRoundedRect(QRectF(4.0, 2.5, 12.0, 12.0), 2.5, 2.5);
        lp.drawLine(QPointF(6.5, 6.0), QPointF(13.5, 6.0));
        lp.drawLine(QPointF(6.5, 9.5), QPointF(11.5, 9.5));
        lp.setPen(QPen(pal.accent, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        lp.drawLine(QPointF(10.0, 13.0), QPointF(10.0, 18.0));
        lp.drawPolyline(QPolygonF({ QPointF(7.2, 15.6),
                                    QPointF(10.0, 18.2),
                                    QPointF(12.8, 15.6) }));
    }
    m_longCaptureBtn = new QPushButton(m_toolbar);
    m_longCaptureBtn->setIcon(QIcon(longPm));
    m_longCaptureBtn->setIconSize(QSize(18, 18));
    m_longCaptureBtn->setFixedSize(30, 30);
    m_longCaptureBtn->setCursor(Qt::PointingHandCursor);
    m_longCaptureBtn->setToolTip(
      formatTip(QStringLiteral("滚动长截图"),
                QStringLiteral("TYPE_LONG_CAPTURE")));
    m_longCaptureBtn->setStyleSheet(actionBtnStyle);
    connect(m_longCaptureBtn,
            &QPushButton::clicked,
            this,
            &ButtonHandler::longCaptureButtonClicked);

    // 区域录屏 / GIF 图标 (G)
    QPixmap recPm(20, 20);
    recPm.fill(Qt::transparent);
    {
        QPainter rp(&recPm);
        rp.setRenderHint(QPainter::Antialiasing, true);
        const QColor ink = pal.textPrimary;
        rp.setPen(QPen(ink, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        rp.drawRoundedRect(QRectF(2.5, 4.0, 15.0, 12.0), 2.5, 2.5);
        rp.setPen(Qt::NoPen);
        rp.setBrush(QColor(QStringLiteral("#FF2A6D")));
        rp.drawEllipse(QPointF(10.0, 10.0), 3.4, 3.4);
    }
    m_recordBtn = new QPushButton(m_toolbar);
    m_recordBtn->setIcon(QIcon(recPm));
    m_recordBtn->setIconSize(QSize(18, 18));
    m_recordBtn->setFixedSize(30, 30);
    m_recordBtn->setCursor(Qt::PointingHandCursor);
    m_recordBtn->setToolTip(
      formatTip(QStringLiteral("区域录屏 / GIF"),
                QStringLiteral("TYPE_RECORD_SCREEN")));
    m_recordBtn->setStyleSheet(actionBtnStyle);
    connect(m_recordBtn,
            &QPushButton::clicked,
            this,
            &ButtonHandler::recordButtonClicked);

    // 美化导出图标 (B)
    QPixmap beauPm(20, 20);
    beauPm.fill(Qt::transparent);
    {
        QPainter bp(&beauPm);
        bp.setRenderHint(QPainter::Antialiasing, true);
        bp.setPen(QPen(pal.accent, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        bp.drawRoundedRect(QRectF(3.0, 4.0, 14.0, 12.0), 3.0, 3.0);
        // 中心四角星辉
        bp.setPen(Qt::NoPen);
        bp.setBrush(pal.accentHover);
        QPolygonF star;
        star << QPointF(10.0, 6.2) << QPointF(11.1, 8.9) << QPointF(13.8, 10.0)
             << QPointF(11.1, 11.1) << QPointF(10.0, 13.8) << QPointF(8.9, 11.1)
             << QPointF(6.2, 10.0) << QPointF(8.9, 8.9);
        bp.drawPolygon(star);
    }
    m_beautifyBtn = new QPushButton(m_toolbar);
    m_beautifyBtn->setIcon(QIcon(beauPm));
    m_beautifyBtn->setIconSize(QSize(18, 18));
    m_beautifyBtn->setFixedSize(30, 30);
    m_beautifyBtn->setCursor(Qt::PointingHandCursor);
    m_beautifyBtn->setToolTip(
      formatTip(QStringLiteral("美化导出（圆角/阴影/渐变背景）"),
                QStringLiteral("TYPE_BEAUTIFY")));
    m_beautifyBtn->setStyleSheet(actionBtnStyle);
    connect(m_beautifyBtn,
            &QPushButton::clicked,
            this,
            &ButtonHandler::beautifyButtonClicked);

    // 局域网发送（纸飞机矢量图标）
    QPixmap lanPm(20, 20);
    lanPm.fill(Qt::transparent);
    {
        QPainter lnp(&lanPm);
        lnp.setRenderHint(QPainter::Antialiasing, true);
        lnp.setPen(QPen(pal.accent, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        lnp.setBrush(QColor(pal.accent.red(), pal.accent.green(), pal.accent.blue(), 42));
        QPolygonF plane;
        plane << QPointF(17.5, 3.0) << QPointF(2.5, 9.2) << QPointF(8.6, 11.4)
              << QPointF(10.8, 17.5);
        lnp.drawPolygon(plane);
        lnp.drawLine(QPointF(8.6, 11.4), QPointF(17.5, 3.0));
    }
    m_lanSendBtn = new QPushButton(m_toolbar);
    m_lanSendBtn->setIcon(QIcon(lanPm));
    m_lanSendBtn->setIconSize(QSize(18, 18));
    m_lanSendBtn->setFixedSize(30, 30);
    m_lanSendBtn->setCursor(Qt::PointingHandCursor);
    m_lanSendBtn->setToolTip(
      formatTip(QStringLiteral("局域网发送到其他电脑"),
                QStringLiteral("TYPE_LAN_SEND")));
    m_lanSendBtn->setStyleSheet(actionBtnStyle);
    connect(m_lanSendBtn,
            &QPushButton::clicked,
            this,
            &ButtonHandler::lanSendButtonClicked);

    m_toolbar->hide();
}

QWidget* ButtonHandler::toolbarWidget() const
{
    return m_toolbar;
}

void ButtonHandler::setGlassBackdrop(const QPixmap& blurred,
                                     const QSize& canvasSize)
{
    m_blurredBackdrop = blurred;
    m_canvasSize = canvasSize;
    if (auto* f = static_cast<FrostedToolbarFrame*>(m_toolbar)) {
        f->setBackdrop(blurred, canvasSize);
    }
}

void ButtonHandler::hide()
{
    if (m_toolbar) {
        m_toolbar->hide();
    }
}

void ButtonHandler::show()
{
    if (!m_toolbar || m_vectorButtons.isEmpty()) {
        return;
    }
    m_toolbar->adjustSize();
    m_toolbar->raise();
    m_toolbar->show();
    for (CaptureToolButton* b : m_vectorButtons) {
        b->show();
    }
}

bool ButtonHandler::isVisible() const
{
    return m_toolbar && m_toolbar->isVisible();
}

bool ButtonHandler::buttonsAreInside() const
{
    return m_buttonsAreInside;
}

size_t ButtonHandler::size() const
{
    return static_cast<size_t>(m_vectorButtons.size());
}

void ButtonHandler::rebuildToolbarLayout()
{
    if (!m_toolbar) {
        return;
    }
    auto* layout = qobject_cast<QHBoxLayout*>(m_toolbar->layout());
    if (!layout) {
        return;
    }

    while (QLayoutItem* item = layout->takeAt(0)) {
        delete item;
    }
    for (QFrame* sep : m_separators) {
        sep->deleteLater();
    }
    m_separators.clear();

    bool separatorInserted = false;
    bool sawDrawingTool = false;

    for (CaptureToolButton* b : m_vectorButtons) {
        const bool isAct = isActionTool(b->buttonType());
        if (!isAct) {
            sawDrawingTool = true;
        }
        if (isAct && sawDrawingTool && !separatorInserted) {
            auto* sep = new QFrame(m_toolbar);
            sep->setFrameShape(QFrame::NoFrame);
            sep->setFixedSize(1, 20);
            sep->setStyleSheet(
              QStringLiteral("background-color: %1;")
                .arg(LiquidGlass::currentPalette().divider.name(
                  QColor::HexArgb)));
            layout->addWidget(sep);
            m_separators.append(sep);
            if (m_ocrBtn) {
                m_ocrBtn->show();
                layout->addWidget(m_ocrBtn);
            }
            if (m_longCaptureBtn) {
                m_longCaptureBtn->show();
                layout->addWidget(m_longCaptureBtn);
            }
            if (m_recordBtn) {
                m_recordBtn->show();
                layout->addWidget(m_recordBtn);
            }
            if (m_beautifyBtn) {
                m_beautifyBtn->show();
                layout->addWidget(m_beautifyBtn);
            }
            if (m_lanSendBtn) {
                m_lanSendBtn->show();
                layout->addWidget(m_lanSendBtn);
            }
            separatorInserted = true;
        }
        b->setParent(m_toolbar);
        b->show();
        layout->addWidget(b);
    }
    if (!separatorInserted) {
        if (m_ocrBtn) {
            m_ocrBtn->show();
            layout->addWidget(m_ocrBtn);
        }
        if (m_longCaptureBtn) {
            m_longCaptureBtn->show();
            layout->addWidget(m_longCaptureBtn);
        }
        if (m_recordBtn) {
            m_recordBtn->show();
            layout->addWidget(m_recordBtn);
        }
        if (m_beautifyBtn) {
            m_beautifyBtn->show();
            layout->addWidget(m_beautifyBtn);
        }
    }

    m_toolbar->adjustSize();
}

void ButtonHandler::setButtons(const QVector<CaptureToolButton*>& v)
{
    if (v.isEmpty()) {
        return;
    }
    for (CaptureToolButton* b : m_vectorButtons) {
        if (!v.contains(b)) {
            b->deleteLater();
        }
    }
    m_vectorButtons = v;
    rebuildToolbarLayout();
}

QRect ButtonHandler::toolbarGeometry() const
{
    return m_toolbar ? m_toolbar->geometry() : QRect();
}

void ButtonHandler::updatePosition(const QRect& selection)
{
    if (!m_toolbar || m_vectorButtons.isEmpty()) {
        return;
    }

    m_toolbar->adjustSize();
    const QSize barSize = m_toolbar->sizeHint();
    const QRect bounds = intersectWithAreas(selection).isValid()
                           ? [this, &selection]() {
                                 QRect best;
                                 for (const QRect& r : m_screenRegions) {
                                     if (r.intersects(selection)) {
                                         best = best.isNull() ? r : best.united(r);
                                     }
                                 }
                                 return best.isNull() && m_parentWidget
                                          ? m_parentWidget->rect()
                                          : best;
                             }()
                           : (m_parentWidget ? m_parentWidget->rect() : QRect());

    const int margin = 8;
    const int subBarReserve = 48; // leave space for ToolPropertyBar when below

    int x = selection.right() - barSize.width() + 1;
    x = qBound(bounds.left() + margin,
               x,
               std::max(bounds.left() + margin,
                        bounds.right() - barSize.width() - margin));

    int y = selection.bottom() + margin;
    m_placedAbove = false;
    m_buttonsAreInside = false;

    if (y + barSize.height() + subBarReserve > bounds.bottom() - margin) {
        const int aboveY = selection.top() - barSize.height() - margin;
        if (aboveY >= bounds.top() + margin + subBarReserve ||
            (y + barSize.height() > bounds.bottom() - margin &&
             aboveY >= bounds.top() + margin)) {
            y = aboveY;
            m_placedAbove = true;
        } else if (y + barSize.height() > bounds.bottom() - margin) {
            // Selection spans nearly full screen height: place inside bottom-right
            y = bounds.bottom() - barSize.height() - 12;
            x = std::max(bounds.left() + 12,
                         selection.right() - barSize.width() - 12);
            m_buttonsAreInside = true;
        }
    }

    m_toolbar->move(x, y);
    m_toolbar->update();
    emit toolbarPositionUpdated(m_toolbar->geometry(), m_placedAbove);
}

QRect ButtonHandler::intersectWithAreas(const QRect& rect)
{
    QRect res;
    for (const QRect& r : m_screenRegions) {
        QRect temp = rect.intersected(r);
        if (temp.height() * temp.width() > res.height() * res.width()) {
            res = temp;
        }
    }
    return res;
}

bool ButtonHandler::contains(const QPoint& p) const
{
    return m_toolbar && m_toolbar->isVisible() &&
           m_toolbar->geometry().contains(p);
}

void ButtonHandler::updateScreenRegions(const QVector<QRect>& rects)
{
    m_screenRegions = rects;
}

void ButtonHandler::updateScreenRegions(const QRect& rect)
{
    m_screenRegions = { rect };
}
