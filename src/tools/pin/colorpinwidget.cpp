// SPDX-License-Identifier: GPL-3.0-or-later

#include "colorpinwidget.h"
#include "clipboardpinmanager.h"
#include "utils/liquidglasstheme.h"
#ifndef AURAPIN_PIN_TEST_ONLY
#include "utils/confighandler.h"
#endif

#include <QApplication>
#include <QClipboard>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QShortcut>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QWindow>
#include <algorithm>

ColorPinWidget::ColorPinWidget(const QColor& color, QWidget* parent)
  : QWidget(parent)
  , m_color(color)
{
    setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                   Qt::Tool);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose);
    setFocusPolicy(Qt::StrongFocus);
    setWindowTitle(QStringLiteral("AuraPin 色卡贴图"));

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(10, 10, 10, 10);

    m_card = new QFrame(this);
    m_card->setObjectName(QStringLiteral("ColorPinCard"));
    auto* shadow = new QGraphicsDropShadowEffect(m_card);
    shadow->setBlurRadius(18);
    shadow->setOffset(0, 3);
    shadow->setColor(QColor(0, 0, 0, 58));
    m_card->setGraphicsEffect(shadow);

    auto* cardLayout = new QVBoxLayout(m_card);
    cardLayout->setContentsMargins(1, 1, 1, 8);
    cardLayout->setSpacing(4);

    // Top color banner
    auto* colorBanner = new QFrame(m_card);
    colorBanner->setFixedHeight(48);
    colorBanner->setStyleSheet(
      QStringLiteral(
        "background-color: %1;"
        "border-top-left-radius: 9px;"
        "border-top-right-radius: 9px;"
        "border-bottom: 1px solid rgba(0,0,0,18);")
        .arg(m_color.name(QColor::HexRgb)));
    cardLayout->addWidget(colorBanner);

    const QString hexUpper = m_color.name(QColor::HexRgb).toUpper();
    const QString hexBody = hexUpper.mid(1);
    const QString rgbTuple = QStringLiteral("%1, %2, %3")
                               .arg(m_color.red())
                               .arg(m_color.green())
                               .arg(m_color.blue());
    const int hsvH = std::max(0, m_color.hsvHue());
    const int hsvS = qRound(m_color.hsvSaturation() * 100.0 / 255.0);
    const int hsvV = qRound(m_color.value() * 100.0 / 255.0);
    const QString hsvTuple =
      QStringLiteral("%1, %2, %3").arg(hsvH).arg(hsvS).arg(hsvV);
    const int hslH = std::max(0, m_color.hslHue());
    const int hslS = qRound(m_color.hslSaturation() * 100.0 / 255.0);
    const int hslL = qRound(m_color.lightness() * 100.0 / 255.0);
    const QString hslTuple =
      QStringLiteral("%1, %2, %3").arg(hslH).arg(hslS).arg(hslL);

    const auto pal = LiquidGlass::currentPalette();
    auto* titleBtn = new QPushButton(hexUpper, m_card);
    titleBtn->setFocusPolicy(Qt::NoFocus);
    titleBtn->setCursor(Qt::PointingHandCursor);
    titleBtn->setToolTip(QStringLiteral("点击复制 %1").arg(hexUpper));
    titleBtn->setStyleSheet(
      QStringLiteral(
        "QPushButton {"
        "  border: none; border-radius: 6px; background: transparent;"
        "  color: %1; font-family: 'Microsoft YaHei UI';"
        "  font-size: 16px; font-weight: 700; padding: 6px 12px 2px 12px;"
        "}"
        "QPushButton:hover { background: %2; }")
        .arg(pal.textPrimary.name(), pal.hoverBg.name(QColor::HexArgb)));
    connect(titleBtn, &QPushButton::clicked, this, [this, hexUpper]() {
        copyValueWithFeedback(hexUpper);
    });
    cardLayout->addWidget(titleBtn);

    auto addRowButton = [&](const QString& labelText, const QString& copyVal) {
        auto* btn = new QPushButton(labelText, m_card);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setToolTip(QStringLiteral("点击复制 %1").arg(copyVal));
        btn->setStyleSheet(
          QStringLiteral(
            "QPushButton {"
            "  border: none; border-radius: 6px; background: transparent;"
            "  color: %1; font-family: 'Consolas', 'Microsoft YaHei UI';"
            "  font-size: 12px; text-align: left; padding: 4px 14px;"
            "}"
            "QPushButton:hover { background: %2; color: %3; }")
            .arg(pal.textPrimary.name(),
                 pal.accentSoft.name(QColor::HexArgb),
                 pal.accent.name()));
        connect(btn, &QPushButton::clicked, this, [this, copyVal]() {
            copyValueWithFeedback(copyVal);
        });
        cardLayout->addWidget(btn);
    };

    addRowButton(QStringLiteral("RGB: %1").arg(rgbTuple),
                 QStringLiteral("rgb(%1)").arg(rgbTuple));
    addRowButton(QStringLiteral("HSV: %1").arg(hsvTuple),
                 QStringLiteral("hsv(%1, %2%, %3%)").arg(hsvH).arg(hsvS).arg(hsvV));
    addRowButton(QStringLiteral("HSL: %1").arg(hslTuple),
                 QStringLiteral("hsl(%1, %2%, %3%)").arg(hslH).arg(hslS).arg(hslL));
    addRowButton(QStringLiteral("HEX: %1").arg(hexBody), hexUpper);

    m_feedbackLabel = new QLabel(m_card);
    m_feedbackLabel->setAlignment(Qt::AlignCenter);
    m_feedbackLabel->setStyleSheet(QStringLiteral(
      "color: #2B7DE9; font-family: 'Microsoft YaHei UI'; font-size: 11px;"));
    m_feedbackLabel->hide();
    cardLayout->addWidget(m_feedbackLabel);

    outerLayout->addWidget(m_card);
    m_card->setMinimumWidth(210);
    updateCardBorder(false);
    adjustSize();

    m_feedbackTimer = new QTimer(this);
    m_feedbackTimer->setSingleShot(true);
    connect(m_feedbackTimer, &QTimer::timeout, m_feedbackLabel, &QLabel::hide);

    new QShortcut(Qt::Key_Escape, this, SLOT(close()));
#ifndef AURAPIN_PIN_TEST_ONLY
    const QString closeHk =
      ConfigHandler().shortcut(QStringLiteral("TYPE_CLOSE_ACTIVE_PIN_WINDOW"));
    if (!closeHk.isEmpty()) {
        new QShortcut(QKeySequence(closeHk), this, SLOT(close()));
    }
#else
    new QShortcut(QKeySequence(QStringLiteral("Ctrl+Q")), this, SLOT(close()));
#endif

    setContextMenuPolicy(Qt::CustomContextMenu);
    connect(this,
            &QWidget::customContextMenuRequested,
            this,
            &ColorPinWidget::showContextMenu);
}

void ColorPinWidget::updateCardBorder(bool hovered)
{
    if (!m_card) {
        return;
    }
    const auto pal = LiquidGlass::currentPalette();
    const QString border =
      hovered ? QStringLiteral("2px solid %1").arg(pal.accent.name())
              : QStringLiteral("1px solid %1")
                  .arg(pal.outerBorder.name(QColor::HexArgb));
    m_card->setStyleSheet(
      QStringLiteral(
        "QFrame#ColorPinCard {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 %1, stop:1 %2);"
        "  border: %3;"
        "  border-radius: 12px;"
        "}")
        .arg(pal.windowFillTop.name(QColor::HexArgb),
             pal.windowFillBottom.name(QColor::HexArgb),
             border));
}

void ColorPinWidget::copyValueWithFeedback(const QString& text)
{
    QApplication::clipboard()->setText(text);
    m_feedbackLabel->setText(QStringLiteral("已复制 %1").arg(text));
    m_feedbackLabel->show();
    adjustSize();
    m_feedbackTimer->start(1300);
}

void ColorPinWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        if (QWindow* win = windowHandle()) {
            win->startSystemMove();
            return;
        }
    }
    QWidget::mousePressEvent(event);
}

void ColorPinWidget::wheelEvent(QWheelEvent* event)
{
    const int dy = event->angleDelta().y();
    if (dy != 0) {
        m_opacity = qBound(0.2, m_opacity + (dy > 0 ? 0.08 : -0.08), 1.0);
        setWindowOpacity(m_opacity);
    }
    event->accept();
}

void ColorPinWidget::enterEvent(QEnterEvent*)
{
    updateCardBorder(true);
}

void ColorPinWidget::leaveEvent(QEvent*)
{
    updateCardBorder(false);
}

void ColorPinWidget::showContextMenu(const QPoint& pos)
{
    QMenu menu(this);
    menu.setStyleSheet(LiquidGlass::menuStyleSheet(LiquidGlass::currentPalette()));
    const QString hexUpper = m_color.name(QColor::HexRgb).toUpper();
    QAction* copyHex = menu.addAction(QStringLiteral("复制 HEX (%1)").arg(hexUpper));
    QAction* copyRgb = menu.addAction(
      QStringLiteral("复制 RGB (%1, %2, %3)")
        .arg(m_color.red())
        .arg(m_color.green())
        .arg(m_color.blue()));
    menu.addSeparator();

    QAction* topAct = menu.addAction(QStringLiteral("窗口置顶"));
    topAct->setCheckable(true);
    topAct->setChecked(ClipboardPinManager::isAlwaysOnTop(this));

    QAction* ctAct = menu.addAction(QStringLiteral("鼠标穿透（从托盘恢复）"));
    ctAct->setCheckable(true);
    ctAct->setChecked(ClipboardPinManager::isWindowClickThrough(this));

    menu.addSeparator();
    QAction* closeAct = menu.addAction(QStringLiteral("关闭"));

    QAction* chosen = menu.exec(mapToGlobal(pos));
    if (chosen == copyHex) {
        copyValueWithFeedback(hexUpper);
    } else if (chosen == copyRgb) {
        copyValueWithFeedback(QStringLiteral("rgb(%1, %2, %3)")
                                .arg(m_color.red())
                                .arg(m_color.green())
                                .arg(m_color.blue()));
    } else if (chosen == topAct) {
        ClipboardPinManager::toggleAlwaysOnTop(this);
    } else if (chosen == ctAct) {
        ClipboardPinManager::setWindowClickThrough(
          this, !ClipboardPinManager::isWindowClickThrough(this));
    } else if (chosen == closeAct) {
        close();
    }
}
