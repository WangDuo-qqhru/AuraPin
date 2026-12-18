// SPDX-License-Identifier: GPL-3.0-or-later

#include "delaycountdownwidget.h"

#include "utils/liquidglasstheme.h"

#include <QCursor>
#include <QFont>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QShowEvent>
#include <algorithm>
#include <cmath>

DelayCountdownWidget::DelayCountdownWidget(int seconds, QWidget* parent)
  : QWidget(parent)
  , m_totalMs(std::clamp(seconds, 1, 60) * 1000)
{
    setAttribute(Qt::WA_DeleteOnClose, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                   Qt::Tool);
    setFixedSize(218, 76);

    const auto pal = LiquidGlass::currentPalette();
    m_cancelBtn = new QPushButton(QStringLiteral("取消"), this);
    m_cancelBtn->setCursor(Qt::PointingHandCursor);
    m_cancelBtn->setGeometry(width() - 62, 24, 48, 28);
    m_cancelBtn->setStyleSheet(
      QStringLiteral(
        "QPushButton {"
        "  background: %1;"
        "  color: %2;"
        "  border: 1px solid %3;"
        "  border-radius: 7px;"
        "  font-family: 'Microsoft YaHei UI';"
        "  font-size: 12px;"
        "  font-weight: 600;"
        "}"
        "QPushButton:hover { background: rgba(255, 42, 109, 50); color: #FF447E; border-color: #FF447E; }")
        .arg(pal.cardBg.name(QColor::HexArgb),
             pal.textPrimary.name(),
             pal.cardBorder.name(QColor::HexArgb)));
    connect(m_cancelBtn, &QPushButton::clicked, this, &DelayCountdownWidget::cancel);

    m_tickTimer.setInterval(45);
    connect(&m_tickTimer, &QTimer::timeout, this, &DelayCountdownWidget::onTick);

    positionBottomRight();
    m_elapsed.start();
    m_tickTimer.start();
}

void DelayCountdownWidget::positionBottomRight()
{
    QScreen* scr = QGuiApplication::screenAt(QCursor::pos());
    if (!scr) {
        scr = QGuiApplication::primaryScreen();
    }
    if (!scr) {
        return;
    }
    const QRect avail = scr->availableGeometry();
    move(std::max(avail.left() + 12, avail.right() - width() - 28),
         std::max(avail.top() + 12, avail.bottom() - height() - 28));
}

void DelayCountdownWidget::cancel()
{
    if (m_done) {
        return;
    }
    m_done = true;
    m_tickTimer.stop();
    emit cancelled();
    close();
}

void DelayCountdownWidget::onTick()
{
    if (m_done) {
        return;
    }
    const qint64 passed = m_elapsed.elapsed();
    if (passed >= m_totalMs) {
        m_done = true;
        m_tickTimer.stop();
        hide();
        QPointer<DelayCountdownWidget> guard(this);
        QTimer::singleShot(120, this, [guard]() {
            if (!guard) {
                return;
            }
            emit guard->countdownFinished();
            guard->close();
        });
        return;
    }
    update();
}

void DelayCountdownWidget::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        cancel();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void DelayCountdownWidget::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    LiquidGlass::applyWin11Backdrop(this, LiquidGlass::isDarkTheme(), true);
}

void DelayCountdownWidget::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    if (!p.isActive()) {
        return;
    }
    p.setRenderHint(QPainter::Antialiasing, true);

    const auto pal = LiquidGlass::currentPalette();
    LiquidGlass::paintGlassWindowShell(p, QRectF(rect()), 16.0, pal);

    const qint64 passed = std::clamp<qint64>(m_elapsed.elapsed(), 0, m_totalMs);
    const qreal remainRatio =
      1.0 - static_cast<qreal>(passed) / std::max(1, m_totalMs);
    const int remainSec =
      std::max(1, static_cast<int>(std::ceil((m_totalMs - passed) / 1000.0)));

    // 左侧 44x44 环形倒计时进度弧
    const QRectF ringRect(16.0, 16.0, 44.0, 44.0);
    p.setPen(QPen(pal.cardBorder, 3.2, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(ringRect);

    p.setPen(QPen(pal.accent, 3.4, Qt::SolidLine, Qt::RoundCap));
    p.drawArc(ringRect, 90 * 16, -qRound(remainRatio * 360.0 * 16.0));

    QFont numFont(QStringLiteral("Consolas"), 15);
    numFont.setBold(true);
    p.setFont(numFont);
    p.setPen(pal.textPrimary);
    p.drawText(ringRect, Qt::AlignCenter, QString::number(remainSec));

    QFont titleFont(QStringLiteral("Microsoft YaHei UI"), 10);
    titleFont.setBold(true);
    p.setFont(titleFont);
    p.setPen(pal.textPrimary);
    p.drawText(QRectF(70.0, 16.0, 84.0, 22.0),
               Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("延迟截图"));

    QFont subFont(QStringLiteral("Microsoft YaHei UI"), 8);
    p.setFont(subFont);
    p.setPen(pal.textSecondary);
    p.drawText(QRectF(70.0, 38.0, 84.0, 18.0),
               Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("ESC 取消"));
}
