// SPDX-License-Identifier: GPL-3.0-or-later

#include "toolpropertybar.h"
#include "utils/liquidglasstheme.h"

#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QPainter>
#include <QPixmap>
#include <algorithm>

namespace {

QIcon makeShapeIcon(bool isCircle, const QColor& ink)
{
    QPixmap pm(18, 18);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(ink, 1.8));
    p.setBrush(Qt::NoBrush);
    if (isCircle) {
        p.drawEllipse(QRectF(3, 3, 12, 12));
    } else {
        p.drawRoundedRect(QRectF(3, 3, 12, 12), 1.5, 1.5);
    }
    return QIcon(pm);
}

QIcon makePaletteIcon()
{
    QPixmap pm(16, 16);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor dotColors[3] = {
        QColor(0xFF, 0x3B, 0x30),
        QColor(0x0A, 0x84, 0xFF),
        QColor(0x34, 0xC7, 0x59)
    };
    for (int i = 0; i < 3; ++i) {
        p.setPen(Qt::NoPen);
        p.setBrush(dotColors[i]);
        p.drawEllipse(QRectF(1.5 + i * 4.5, 6.0, 4.0, 4.0));
    }
    return QIcon(pm);
}

} // namespace

ToolPropertyBar::ToolPropertyBar(QWidget* parent)
  : QFrame(parent)
{
    const auto pal = LiquidGlass::currentPalette();
    setObjectName(QStringLiteral("ToolPropertyBar"));
    setAttribute(Qt::WA_NoMousePropagation);
    setAttribute(Qt::WA_TranslucentBackground);
    setCursor(Qt::ArrowCursor);
    setStyleSheet(
      QStringLiteral(
        "QFrame#ToolPropertyBar {"
        "  background: transparent;"
        "  border: none;"
        "}"
        "QFrame#ToolPropertyBar QPushButton {"
        "  border: 1px solid transparent;"
        "  border-radius: 7px;"
        "  background: transparent;"
        "  color: %1;"
        "  font-family: 'Microsoft YaHei UI';"
        "  font-size: 12px;"
        "}"
        "QFrame#ToolPropertyBar QPushButton:hover {"
        "  background-color: %2;"
        "}"
        "QFrame#ToolPropertyBar QCheckBox {"
        "  color: %1;"
        "  font-family: 'Microsoft YaHei UI';"
        "  font-size: 12px;"
        "  spacing: 5px;"
        "}"
        "QFrame#ToolPropertyBar QCheckBox::indicator {"
        "  width: 15px; height: 15px; border-radius: 4px;"
        "  border: 1.5px solid %3; background: transparent;"
        "}"
        "QFrame#ToolPropertyBar QCheckBox::indicator:checked {"
        "  border-color: %4; background: %4;"
        "}"
        "QFrame#ToolPropertyBar QLabel {"
        "  color: %1;"
        "  font-family: 'Microsoft YaHei UI';"
        "  font-size: 12px;"
        "  font-weight: 600;"
        "}")
        .arg(pal.textPrimary.name(),
             pal.hoverBg.name(QColor::HexArgb),
             pal.divider.name(QColor::HexArgb),
             pal.accent.name()));

    auto* shadow = new QGraphicsDropShadowEffect(this);
    shadow->setBlurRadius(18);
    shadow->setOffset(0, 4);
    shadow->setColor(QColor(0, 0, 0, pal.dark ? 105 : 58));
    setGraphicsEffect(shadow);

    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(10, 5, 10, 5);
    root->setSpacing(6);

    // 1. Shape switcher + fill section
    m_shapeSection = new QWidget(this);
    auto* shapeLayout = new QHBoxLayout(m_shapeSection);
    shapeLayout->setContentsMargins(0, 0, 0, 0);
    shapeLayout->setSpacing(4);

    m_rectBtn = new QPushButton(m_shapeSection);
    m_rectBtn->setFixedSize(28, 28);
    m_rectBtn->setIcon(makeShapeIcon(false, pal.textPrimary));
    m_rectBtn->setIconSize(QSize(18, 18));
    m_rectBtn->setToolTip(QStringLiteral("矩形"));
    connect(m_rectBtn, &QPushButton::clicked, this, [this]() {
        CaptureTool::Type target = m_shapeFilled
                                     ? CaptureTool::TYPE_RECTANGLE
                                     : CaptureTool::TYPE_SELECTION;
        emit shapeSwitchRequested(target, m_shapeFilled);
    });

    m_circleBtn = new QPushButton(m_shapeSection);
    m_circleBtn->setFixedSize(28, 28);
    m_circleBtn->setIcon(makeShapeIcon(true, pal.textPrimary));
    m_circleBtn->setIconSize(QSize(18, 18));
    m_circleBtn->setToolTip(QStringLiteral("椭圆"));
    connect(m_circleBtn, &QPushButton::clicked, this, [this]() {
        emit shapeSwitchRequested(CaptureTool::TYPE_CIRCLE, m_shapeFilled);
    });

    m_fillCheck = new QCheckBox(QStringLiteral("填充"), m_shapeSection);
    m_fillCheck->setFocusPolicy(Qt::NoFocus);
    connect(m_fillCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_shapeFilled == checked) {
            return;
        }
        m_shapeFilled = checked;
        emit fillChanged(checked);
        if (m_activeType == CaptureTool::TYPE_SELECTION ||
            m_activeType == CaptureTool::TYPE_RECTANGLE) {
            emit shapeSwitchRequested(checked ? CaptureTool::TYPE_RECTANGLE
                                              : CaptureTool::TYPE_SELECTION,
                                      checked);
        }
    });

    auto* shapeSep = new QFrame(m_shapeSection);
    shapeSep->setFixedSize(1, 18);
    shapeSep->setStyleSheet(
      QStringLiteral("background-color: %1;")
        .arg(pal.divider.name(QColor::HexArgb)));

    shapeLayout->addWidget(m_rectBtn);
    shapeLayout->addWidget(m_circleBtn);
    shapeLayout->addSpacing(4);
    shapeLayout->addWidget(m_fillCheck);
    shapeLayout->addSpacing(4);
    shapeLayout->addWidget(shapeSep);
    root->addWidget(m_shapeSection);

    // 2. Thickness control (-  size  +)
    m_decBtn = new QPushButton(QStringLiteral("-"), this);
    m_decBtn->setFixedSize(22, 24);
    m_decBtn->setToolTip(QStringLiteral("减小粗细"));
    connect(m_decBtn, &QPushButton::clicked, this, [this]() {
        emit toolSizeRequested(std::max(1, m_toolSize - 1));
    });

    m_sizeLabel = new QLabel(QStringLiteral("3"), this);
    m_sizeLabel->setAlignment(Qt::AlignCenter);
    m_sizeLabel->setMinimumWidth(22);

    m_incBtn = new QPushButton(QStringLiteral("+"), this);
    m_incBtn->setFixedSize(22, 24);
    m_incBtn->setToolTip(QStringLiteral("增大粗细"));
    connect(m_incBtn, &QPushButton::clicked, this, [this]() {
        emit toolSizeRequested(std::min(50, m_toolSize + 1));
    });

    auto* sizeSep = new QFrame(this);
    sizeSep->setFixedSize(1, 18);
    sizeSep->setStyleSheet(
      QStringLiteral("background-color: %1;")
        .arg(pal.divider.name(QColor::HexArgb)));

    root->addWidget(m_decBtn);
    root->addWidget(m_sizeLabel);
    root->addWidget(m_incBtn);
    root->addWidget(sizeSep);

    // 3. Preset color swatches + more colors
    const QList<QColor> presets = {
        QColor(0xF5, 0x3F, 0x3F), // Red
        QColor(0x2B, 0x7D, 0xE9), // Blue
        QColor(0x00, 0xB4, 0x2A), // Green
        QColor(0xFF, 0xC7, 0x00), // Yellow
        QColor(0x1D, 0x21, 0x29), // Black
        QColor(0xFF, 0xFF, 0xFF), // White
    };

    for (const QColor& c : presets) {
        auto* btn = new QPushButton(this);
        btn->setFixedSize(20, 20);
        btn->setToolTip(c.name());
        connect(btn, &QPushButton::clicked, this, [this, c]() {
            m_color = c;
            updateColorButtons();
            emit colorRequested(c);
        });
        root->addWidget(btn);
        m_swatches.append({ c, btn });
    }

    m_moreColorBtn = new QPushButton(this);
    m_moreColorBtn->setFixedSize(26, 24);
    m_moreColorBtn->setIcon(makePaletteIcon());
    m_moreColorBtn->setIconSize(QSize(16, 16));
    m_moreColorBtn->setToolTip(QStringLiteral("更多颜色 (右键可随时取色)"));
    connect(m_moreColorBtn, &QPushButton::clicked, this, [this]() {
        emit moreColorsRequested(
          m_moreColorBtn->mapToGlobal(m_moreColorBtn->rect().center()));
    });
    root->addWidget(m_moreColorBtn);

    updateColorButtons();
    updateShapeButtons();
    hide();
}

bool ToolPropertyBar::isShapeTool(CaptureTool::Type t) const
{
    return t == CaptureTool::TYPE_SELECTION ||
           t == CaptureTool::TYPE_RECTANGLE ||
           t == CaptureTool::TYPE_CIRCLE;
}

bool ToolPropertyBar::isDrawingTool(CaptureTool::Type t) const
{
    switch (t) {
        case CaptureTool::TYPE_SELECTION:
        case CaptureTool::TYPE_RECTANGLE:
        case CaptureTool::TYPE_CIRCLE:
        case CaptureTool::TYPE_PENCIL:
        case CaptureTool::TYPE_DRAWER:
        case CaptureTool::TYPE_ARROW:
        case CaptureTool::TYPE_MARKER:
        case CaptureTool::TYPE_TEXT:
        case CaptureTool::TYPE_CIRCLECOUNT:
        case CaptureTool::TYPE_PIXELATE:
            return true;
        default:
            return false;
    }
}

void ToolPropertyBar::syncState(CaptureTool::Type activeType,
                                bool shapeFilled,
                                int size,
                                const QColor& color)
{
    m_activeType = activeType;
    m_shapeFilled = shapeFilled;
    m_toolSize = size;
    if (color.isValid()) {
        m_color = color;
    }

    if (!isDrawingTool(activeType)) {
        hide();
        return;
    }

    m_shapeSection->setVisible(isShapeTool(activeType));
    if (m_fillCheck->isChecked() != m_shapeFilled) {
        m_fillCheck->blockSignals(true);
        m_fillCheck->setChecked(m_shapeFilled);
        m_fillCheck->blockSignals(false);
    }
    m_sizeLabel->setText(QString::number(m_toolSize));
    updateShapeButtons();
    updateColorButtons();
    adjustSize();
}

void ToolPropertyBar::setGlassBackdrop(const QPixmap& blurred,
                                       const QSize& canvasSize)
{
    m_blurredBackdrop = blurred;
    m_canvasSize = canvasSize;
    update();
}

void ToolPropertyBar::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    if (!p.isActive()) {
        return;
    }
    LiquidGlass::paintFrostedPanel(p,
                                   QRectF(rect()),
                                   11.0,
                                   m_blurredBackdrop,
                                   m_canvasSize,
                                   pos(),
                                   LiquidGlass::currentPalette());
}

void ToolPropertyBar::updateShapeButtons()
{
    const auto pal = LiquidGlass::currentPalette();
    const bool isRect = (m_activeType == CaptureTool::TYPE_SELECTION ||
                         m_activeType == CaptureTool::TYPE_RECTANGLE);
    const bool isCirc = (m_activeType == CaptureTool::TYPE_CIRCLE);

    auto styleFor = [&pal](bool active) {
        if (active) {
            return QStringLiteral(
                     "QPushButton { border: 1px solid %1; border-radius: 7px; "
                     "background: %2; }")
              .arg(pal.accent.name(), pal.accentSoft.name(QColor::HexArgb));
        }
        return QStringLiteral(
                 "QPushButton { border: 1px solid transparent; border-radius: "
                 "7px; background: transparent; }"
                 "QPushButton:hover { background: %1; }")
          .arg(pal.hoverBg.name(QColor::HexArgb));
    };

    m_rectBtn->setStyleSheet(styleFor(isRect));
    m_circleBtn->setStyleSheet(styleFor(isCirc));
}

void ToolPropertyBar::updateColorButtons()
{
    const auto pal = LiquidGlass::currentPalette();
    for (const Swatch& sw : m_swatches) {
        const bool selected = (sw.color == m_color);
        const QString border =
          selected ? QStringLiteral("2px solid %1").arg(pal.accent.name())
                   : (sw.color == Qt::white
                        ? QStringLiteral("1px solid %1")
                            .arg(pal.outerBorder.name(QColor::HexArgb))
                        : QStringLiteral("1px solid rgba(255,255,255,70)"));
        sw.btn->setStyleSheet(
          QStringLiteral(
            "QPushButton { background-color: %1; border: %2; border-radius: 10px; }"
            "QPushButton:hover { border: 2px solid %3; }")
            .arg(sw.color.name(), border, pal.accentHover.name()));
    }
}

void ToolPropertyBar::reposition(const QRect& toolbarRect,
                                 bool mainToolbarAbove,
                                 const QRect& bounds)
{
    if (!isDrawingTool(m_activeType) || toolbarRect.isEmpty()) {
        hide();
        return;
    }

    adjustSize();
    const QSize sz = sizeHint();
    const int gap = 6;
    const int margin = 6;

    int x = toolbarRect.left();
    x = qBound(bounds.left() + margin,
               x,
               std::max(bounds.left() + margin,
                        bounds.right() - sz.width() - margin));

    int y = mainToolbarAbove ? (toolbarRect.top() - sz.height() - gap)
                             : (toolbarRect.bottom() + gap);

    if (y + sz.height() > bounds.bottom() - margin) {
        y = toolbarRect.top() - sz.height() - gap;
    }
    if (y < bounds.top() + margin) {
        y = toolbarRect.bottom() + gap;
    }
    y = qBound(bounds.top() + margin,
               y,
               std::max(bounds.top() + margin,
                        bounds.bottom() - sz.height() - margin));

    move(x, y);
    raise();
    update();
    show();
}
