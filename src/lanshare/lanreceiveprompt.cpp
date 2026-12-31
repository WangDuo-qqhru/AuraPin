// SPDX-License-Identifier: GPL-3.0-or-later

#include "lanreceiveprompt.h"
#include "utils/liquidglasstheme.h"

#include <QCloseEvent>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QList>
#include <QPainter>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QTimer>
#include <QVBoxLayout>

namespace {
QList<QPointer<LanReceivePrompt>>& activeLanPrompts()
{
    static QList<QPointer<LanReceivePrompt>> s_prompts;
    return s_prompts;
}
} // namespace

LanReceivePrompt::LanReceivePrompt(quint64 transferId,
                                   const LanProtocol::Payload& payload,
                                   QWidget* parent)
  : QWidget(parent)
  , m_transferId(transferId)
{
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint |
                   Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_DeleteOnClose);
    setFixedWidth(360);

    const auto pal = LiquidGlass::currentPalette();
    const QString text = pal.textPrimary.name();
    const QString muted = pal.textSecondary.name();
    const QString accent = pal.accent.name();
    const QString border = pal.cardBorder.name(QColor::HexArgb);
    const QString soft = pal.accentSoft.name(QColor::HexArgb);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(14, 12, 14, 12);
    root->setSpacing(8);

    auto* head = new QHBoxLayout();
    auto* titleLbl = new QLabel(
      QStringLiteral("收到来自「%1」的%2")
        .arg(payload.senderName,
             payload.type == LanProtocol::PayloadType::Image
               ? QStringLiteral("图片")
               : QStringLiteral("文字")),
      this);
    titleLbl->setStyleSheet(
      QStringLiteral("font-family: 'Microsoft YaHei UI'; font-size: 13px; "
                     "font-weight: 700; color: %1;")
        .arg(text));

    auto* codeLbl =
      new QLabel(QStringLiteral("校验码 %1").arg(payload.safetyCode), this);
    codeLbl->setStyleSheet(
      QStringLiteral("font-family: 'Consolas'; font-size: 10.5px; font-weight: 600; "
                     "color: %1; background: %2; border: 1px solid %3; "
                     "border-radius: 4px; padding: 1px 6px;")
        .arg(accent, soft, border));
    head->addWidget(titleLbl, 1);
    head->addWidget(codeLbl);
    root->addLayout(head);

    QString summary;
    if (payload.type == LanProtocol::PayloadType::Image) {
        summary = QStringLiteral("IP：%1 · 尺寸 %2 × %3 px（接收后直接写入剪贴板）")
                    .arg(payload.senderAddress)
                    .arg(payload.width)
                    .arg(payload.height);
    } else {
        summary = QStringLiteral("IP：%1 · %2 字\n「%3」")
                    .arg(payload.senderAddress)
                    .arg(payload.charCount)
                    .arg(payload.preview);
    }
    auto* summaryLbl = new QLabel(summary, this);
    summaryLbl->setWordWrap(true);
    summaryLbl->setStyleSheet(
      QStringLiteral("font-family: 'Microsoft YaHei UI'; font-size: 12px; color: %1;")
        .arg(muted));
    root->addWidget(summaryLbl);

    m_countdownBar = new QProgressBar(this);
    m_countdownBar->setFixedHeight(3);
    m_countdownBar->setTextVisible(false);
    m_countdownBar->setRange(0, 15000);
    m_countdownBar->setValue(15000);
    m_countdownBar->setStyleSheet(
      QStringLiteral("QProgressBar { border: none; background: rgba(15,45,95,28); "
                     "border-radius: 1.5px; }"
                     "QProgressBar::chunk { background: %1; border-radius: 1.5px; }")
        .arg(accent));
    root->addWidget(m_countdownBar);

    auto* btnRow = new QHBoxLayout();
    btnRow->setSpacing(6);

    auto* rejectBtn = new QPushButton(QStringLiteral("拒绝"), this);
    rejectBtn->setCursor(Qt::PointingHandCursor);
    rejectBtn->setStyleSheet(
      QStringLiteral("QPushButton { background: rgba(255,255,255,180); color: %1; "
                     "border: 1px solid %2; border-radius: 6px; padding: 5px 10px; "
                     "font-size: 12px; }"
                     "QPushButton:hover { background: rgba(255,42,133,28); color: #FF2A85; }")
        .arg(text, border));
    connect(rejectBtn, &QPushButton::clicked, this, [this]() {
        finish(false, false);
    });

    auto* acceptOnceBtn = new QPushButton(QStringLiteral("接收"), this);
    acceptOnceBtn->setCursor(Qt::PointingHandCursor);
    acceptOnceBtn->setStyleSheet(
      QStringLiteral("QPushButton { background: rgba(255,255,255,205); color: %1; "
                     "border: 1px solid %2; border-radius: 6px; padding: 5px 12px; "
                     "font-size: 12px; }"
                     "QPushButton:hover { background: %3; color: %4; border-color: %4; }")
        .arg(text, border, soft, accent));
    connect(acceptOnceBtn, &QPushButton::clicked, this, [this]() {
        finish(true, false);
    });

    auto* trustBtn = new QPushButton(QStringLiteral("始终信任并接收"), this);
    trustBtn->setCursor(Qt::PointingHandCursor);
    trustBtn->setStyleSheet(
      QStringLiteral("QPushButton { background: %1; color: #FFFFFF; "
                     "border: none; border-radius: 6px; padding: 5px 12px; "
                     "font-size: 12px; font-weight: 600; }"
                     "QPushButton:hover { background: #0066E0; }")
        .arg(accent));
    connect(trustBtn, &QPushButton::clicked, this, [this]() {
        finish(true, true);
    });

    btnRow->addWidget(rejectBtn);
    btnRow->addStretch();
    btnRow->addWidget(acceptOnceBtn);
    btnRow->addWidget(trustBtn);
    root->addLayout(btnRow);

    adjustSize();

    m_tickTimer = new QTimer(this);
    m_tickTimer->setInterval(100);
    connect(m_tickTimer, &QTimer::timeout, this, [this]() {
        m_remainingMs -= 100;
        if (m_remainingMs <= 0) {
            finish(false, false);
            return;
        }
        m_countdownBar->setValue(m_remainingMs);
    });
    m_tickTimer->start();
    activeLanPrompts().append(this);
}

LanReceivePrompt::~LanReceivePrompt()
{
    activeLanPrompts().removeAll(this);
}

void LanReceivePrompt::cancelExternally()
{
    if (m_finished) {
        return;
    }
    m_finished = true;
    if (m_tickTimer) {
        m_tickTimer->stop();
    }
    close();
}

void LanReceivePrompt::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    LiquidGlass::applyWin11Backdrop(this, LiquidGlass::isDarkTheme(), true);
    QScreen* scr = QGuiApplication::primaryScreen();
    if (scr) {
        const QRect avail = scr->availableGeometry();
        int stackOffset = 0;
        auto& list = activeLanPrompts();
        list.erase(std::remove_if(list.begin(),
                                  list.end(),
                                  [](const QPointer<LanReceivePrompt>& p) {
                                      return p.isNull();
                                  }),
                   list.end());
        for (const QPointer<LanReceivePrompt>& p : list) {
            if (p == this) {
                break;
            }
            if (p && p->isVisible()) {
                stackOffset += p->height() + 10;
            }
        }
        const int y = qMax(avail.top() + 12,
                           avail.bottom() - height() - 18 - stackOffset);
        move(avail.right() - width() - 18, y);
    }
}

void LanReceivePrompt::closeEvent(QCloseEvent* event)
{
    if (!m_finished) {
        m_finished = true;
        if (m_tickTimer) {
            m_tickTimer->stop();
        }
        emit decided(m_transferId, false, false);
    }
    QWidget::closeEvent(event);
}

void LanReceivePrompt::finish(bool accept, bool trustPeer)
{
    if (m_finished) {
        return;
    }
    m_finished = true;
    if (m_tickTimer) {
        m_tickTimer->stop();
    }
    emit decided(m_transferId, accept, trustPeer);
    close();
}

void LanReceivePrompt::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    if (!p.isActive()) {
        return;
    }
    LiquidGlass::paintGlassWindowShell(
      p, QRectF(rect()), 12.0, LiquidGlass::currentPalette());
}
