// SPDX-License-Identifier: GPL-3.0-or-later

#include "glasstoast.h"

#include "utils/liquidglasstheme.h"

#include <QCoreApplication>
#include <QCursor>
#include <QFont>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QPainter>
#include <QPointer>
#include <QPropertyAnimation>
#include <QScreen>
#include <QSettings>
#include <QShowEvent>
#include <algorithm>

namespace {
QPointer<GlassToast>& toastSingleton()
{
    static QPointer<GlassToast> s_toast;
    return s_toast;
}

bool& glassToastEnabledCache()
{
    static bool s_enabled = true;
    return s_enabled;
}

bool& glassToastCacheLoaded()
{
    static bool s_loaded = false;
    return s_loaded;
}
} // namespace

GlassToast::GlassToast(QWidget* parent)
  : QWidget(parent)
{
    setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                   Qt::Tool | Qt::WindowTransparentForInput |
                   Qt::WindowDoesNotAcceptFocus);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_ShowWithoutActivating);

    m_holdTimer.setSingleShot(true);
    connect(&m_holdTimer, &QTimer::timeout, this, [this]() {
        if (!m_fadeAnim) {
            hide();
            m_destroyTimer.start(8000);
            return;
        }
        m_fadingOut = true;
        m_fadeAnim->stop();
        m_fadeAnim->setDuration(260);
        m_fadeAnim->setStartValue(windowOpacity());
        m_fadeAnim->setEndValue(0.0);
        m_fadeAnim->start();
    });

    m_destroyTimer.setSingleShot(true);
    connect(&m_destroyTimer, &QTimer::timeout, this, [this]() {
        if (!isVisible()) {
            deleteLater();
        }
    });

    m_fadeAnim = new QPropertyAnimation(this, "windowOpacity", this);
    m_fadeAnim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_fadeAnim, &QPropertyAnimation::finished, this, [this]() {
        if (m_fadingOut) {
            m_fadingOut = false;
            hide();
            // 淡出后 8 秒无新提示则释放原生 DWM 窗口句柄
            m_destroyTimer.start(8000);
        }
    });
}

bool GlassToast::isEnabled()
{
    if (!glassToastCacheLoaded()) {
        QSettings s(LiquidGlass::uiConfigFilePath(), QSettings::IniFormat);
        s.beginGroup(QStringLiteral("UI"));
        glassToastEnabledCache() =
          s.value(QStringLiteral("glassToast"), true).toBool();
        s.endGroup();
        glassToastCacheLoaded() = true;
    }
    return glassToastEnabledCache();
}

void GlassToast::setEnabled(bool enabled)
{
    glassToastEnabledCache() = enabled;
    glassToastCacheLoaded() = true;
    QSettings s(LiquidGlass::uiConfigFilePath(), QSettings::IniFormat);
    s.beginGroup(QStringLiteral("UI"));
    s.setValue(QStringLiteral("glassToast"), enabled);
    s.endGroup();
}

void GlassToast::showMessage(const QString& text, Level level, int durationMs)
{
    if (text.trimmed().isEmpty() || !isEnabled() || !QGuiApplication::instance()) {
        return;
    }

    auto& inst = toastSingleton();
    if (!inst) {
        inst = new GlassToast();
        QObject::connect(
          QCoreApplication::instance(),
          &QCoreApplication::aboutToQuit,
          inst,
          &QObject::deleteLater);
    }
    inst->present(text, level, std::clamp(durationMs, 600, 6000));
}

void GlassToast::present(const QString& text, Level level, int durationMs)
{
    m_text = text;
    m_level = level;
    m_fadingOut = false;

    QFont font(QStringLiteral("Microsoft YaHei UI"), 10);
    font.setWeight(QFont::DemiBold);
    QFontMetrics fm(font);
    const int textW = fm.horizontalAdvance(m_text);
    const int w = std::clamp(textW + 52, 160, 520);
    const int h = 38;
    resize(w, h);
    positionOnActiveScreen();

    m_destroyTimer.stop();
    m_holdTimer.stop();
    m_fadeAnim->stop();

    if (!isVisible()) {
        setWindowOpacity(0.0);
        show();
    } else {
        raise();
    }
    update();

    m_fadeAnim->setDuration(140);
    m_fadeAnim->setStartValue(windowOpacity());
    m_fadeAnim->setEndValue(1.0);
    m_fadeAnim->start();
    m_holdTimer.start(durationMs);
}

void GlassToast::positionOnActiveScreen()
{
    QScreen* scr = QGuiApplication::screenAt(QCursor::pos());
    if (!scr) {
        scr = QGuiApplication::primaryScreen();
    }
    if (!scr) {
        return;
    }
    const QRect avail = scr->availableGeometry();
    const int x = avail.left() + (avail.width() - width()) / 2;
    const int y = std::max(avail.top() + 12, avail.bottom() - height() - 56);
    move(x, y);
}

void GlassToast::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    LiquidGlass::applyWin11Backdrop(this, LiquidGlass::isDarkTheme(), true);
}

void GlassToast::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    if (!p.isActive()) {
        return;
    }
    p.setRenderHint(QPainter::Antialiasing, true);

    const auto pal = LiquidGlass::currentPalette();
    LiquidGlass::paintGlassWindowShell(p, QRectF(rect()), 16.0, pal);

    QColor dotColor = pal.accent;
    if (m_level == Level::Success) {
        dotColor = QColor(0x00, 0xE6, 0x76);
    } else if (m_level == Level::Warning) {
        dotColor = QColor(0xFF, 0xB0, 0x20);
    }

    const qreal cy = height() * 0.5;
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(dotColor.red(), dotColor.green(), dotColor.blue(), 80));
    p.drawEllipse(QPointF(19.0, cy), 6.5, 6.5);
    p.setBrush(dotColor);
    p.drawEllipse(QPointF(19.0, cy), 3.6, 3.6);

    QFont font(QStringLiteral("Microsoft YaHei UI"), 10);
    font.setWeight(QFont::DemiBold);
    p.setFont(font);
    p.setPen(pal.textPrimary);
    p.drawText(QRectF(32.0, 0.0, width() - 44.0, height()),
               Qt::AlignVCenter | Qt::AlignLeft,
               m_text);
}
