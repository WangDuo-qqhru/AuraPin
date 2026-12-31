// SPDX-License-Identifier: GPL-3.0-or-later

#include "welcomeguidedialog.h"

#include "core/flameshot.h"
#include "core/flameshotdaemon.h"
#include "lanshare/lanshareconfig.h"
#include "lanshare/lanshareservice.h"
#ifdef Q_OS_WIN
#include "core/globalshortcutfilter.h"
#include "utils/winintegration.h"
#endif
#include "utils/confighandler.h"
#include "utils/globalvalues.h"
#include "utils/shortcutmatcher.h"
#include "widgets/glasstoast.h"

#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QLinearGradient>
#include <QMessageBox>
#include <memory>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QShowEvent>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

#ifndef APP_VERSION
#define APP_VERSION "1.2.0"
#endif

namespace {

class GuideGlassCard : public QFrame
{
public:
    explicit GuideGlassCard(QWidget* parent = nullptr)
      : QFrame(parent)
    {
        setAttribute(Qt::WA_TranslucentBackground);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        if (!p.isActive()) {
            return;
        }
        LiquidGlass::paintCyberCard(
          p, QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5),
          LiquidGlass::currentPalette(), 12.0);
    }
};

class GuideToggleSwitch : public QCheckBox
{
public:
    explicit GuideToggleSwitch(QWidget* parent = nullptr)
      : QCheckBox(parent)
    {
        setFixedSize(44, 24);
        setCursor(Qt::PointingHandCursor);
    }

protected:
    bool hitButton(const QPoint& pos) const override
    {
        return rect().contains(pos);
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        if (!p.isActive()) {
            return;
        }
        p.setRenderHint(QPainter::Antialiasing, true);
        const auto pal = LiquidGlass::currentPalette();
        const bool on = isChecked();
        const QRectF track(1.0, 2.0, width() - 2.0, height() - 4.0);
        const qreal r = track.height() / 2.0;

        if (on) {
            QLinearGradient g(track.topLeft(), track.bottomRight());
            g.setColorAt(0.0, pal.accent);
            g.setColorAt(1.0, pal.accentSecondary);
            p.setPen(Qt::NoPen);
            p.setBrush(g);
        } else {
            p.setPen(QPen(pal.cardBorder, 1.0));
            p.setBrush(pal.dark ? QColor(255, 255, 255, 28)
                                : QColor(15, 23, 42, 24));
        }
        p.drawRoundedRect(track, r, r);

        const qreal knobSize = track.height() - 4.0;
        const qreal knobX =
          on ? (track.right() - knobSize - 2.0) : (track.left() + 2.0);
        const QRectF knob(knobX, track.top() + 2.0, knobSize, knobSize);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, on ? 248 : 220));
        p.drawEllipse(knob);
    }
};

/**
 * @brief 矢量自绘引导演示画布（Step 1 智能吸附示意 / Step 4 托盘位置示意）
 */
class GuideIllustrationWidget : public QWidget
{
public:
    enum Kind
    {
        SnapAndMagnifier,
        TrayLocation
    };

    explicit GuideIllustrationWidget(Kind kind, QWidget* parent = nullptr)
      : QWidget(parent)
      , m_kind(kind)
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setMinimumSize(320, 280);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        if (!p.isActive()) {
            return;
        }
        p.setRenderHint(QPainter::Antialiasing, true);
        const auto pal = LiquidGlass::currentPalette();
        const QRectF box = QRectF(rect()).adjusted(2.0, 2.0, -2.0, -2.0);

        LiquidGlass::paintCyberCard(p, box, pal, 14.0);

        if (m_kind == SnapAndMagnifier) {
            paintSnapDemo(p, box, pal);
        } else {
            paintTrayDemo(p, box, pal);
        }
    }

private:
    void paintSnapDemo(QPainter& p,
                       const QRectF& box,
                       const LiquidGlass::Palette& pal)
    {
        // 模拟桌面窗口卡片
        const QRectF mockWin(
          box.left() + 26.0, box.top() + 28.0, box.width() - 52.0, box.height() - 62.0);
        QPainterPath winPath;
        winPath.addRoundedRect(mockWin, 10.0, 10.0);
        p.setBrush(pal.dark ? QColor(20, 30, 52, 210) : QColor(255, 255, 255, 235));
        p.setPen(QPen(pal.cardBorder, 1.0));
        p.drawPath(winPath);

        // 模拟顶栏与红黄绿三点
        const QRectF topBar(mockWin.left() + 12.0, mockWin.top() + 12.0,
                            mockWin.width() - 24.0, 16.0);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 95, 86, 200));
        p.drawEllipse(QRectF(topBar.left(), topBar.top() + 3.0, 8.0, 8.0));
        p.setBrush(QColor(255, 189, 46, 200));
        p.drawEllipse(QRectF(topBar.left() + 14.0, topBar.top() + 3.0, 8.0, 8.0));
        p.setBrush(QColor(39, 201, 63, 200));
        p.drawEllipse(QRectF(topBar.left() + 28.0, topBar.top() + 3.0, 8.0, 8.0));

        // 左侧占位条
        p.setBrush(pal.dark ? QColor(255, 255, 255, 22) : QColor(15, 23, 42, 18));
        p.drawRoundedRect(QRectF(mockWin.left() + 16.0, mockWin.top() + 42.0,
                                 64.0, mockWin.height() - 60.0),
                          6.0,
                          6.0);

        // 右侧被智能吸附的控件框（高光描边 + 8 手柄）
        const QRectF snapBox(mockWin.left() + 94.0, mockWin.top() + 48.0,
                             mockWin.width() - 114.0, mockWin.height() - 88.0);
        p.setBrush(QColor(pal.accent.red(), pal.accent.green(), pal.accent.blue(), 34));
        p.setPen(QPen(pal.accent, 2.0));
        p.drawRoundedRect(snapBox, 6.0, 6.0);

        // 吸附尺寸气泡
        const QRectF dimPill(snapBox.left(), snapBox.top() - 22.0, 108.0, 18.0);
        p.setBrush(pal.accent);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(dimPill, 5.0, 5.0);
        QFont df(QStringLiteral("Consolas"), 8, QFont::Bold);
        p.setFont(df);
        p.setPen(pal.dark ? QColor(10, 18, 32) : QColor(255, 255, 255));
        p.drawText(dimPill, Qt::AlignCenter, QStringLiteral("320 × 180 px"));

        // 控件内部柱状示意
        p.setPen(Qt::NoPen);
        const qreal bx0 = snapBox.left() + 18.0;
        const qreal byB = snapBox.bottom() - 16.0;
        for (int i = 0; i < 4; ++i) {
            const qreal h = 26.0 + (i % 3) * 18.0;
            p.setBrush(i == 2 ? pal.accentSecondary : pal.accentSoft);
            p.drawRoundedRect(QRectF(bx0 + i * 30.0, byB - h, 18.0, h), 4.0, 4.0);
        }

        // 右上浮层像素放大镜示意
        const QRectF mag(box.right() - 104.0, box.top() + 18.0, 82.0, 82.0);
        p.setBrush(pal.dark ? QColor(12, 18, 34, 240) : QColor(246, 250, 255, 245));
        p.setPen(QPen(pal.accentSecondary, 1.5));
        p.drawRoundedRect(mag, 10.0, 10.0);
        // 放大镜像素网格
        p.setPen(QPen(QColor(150, 175, 210, 45), 0.7));
        for (int gx = 1; gx < 6; ++gx) {
            const qreal x = mag.left() + gx * (mag.width() / 6.0);
            p.drawLine(QPointF(x, mag.top() + 6.0), QPointF(x, mag.bottom() - 24.0));
        }
        for (int gy = 1; gy < 4; ++gy) {
            const qreal y = mag.top() + gy * ((mag.height() - 24.0) / 4.0);
            p.drawLine(QPointF(mag.left() + 6.0, y), QPointF(mag.right() - 6.0, y));
        }
        // 准星
        const QPointF mc(mag.center().x(), mag.top() + (mag.height() - 24.0) / 2.0);
        p.setPen(QPen(pal.accent, 1.6));
        p.drawRect(QRectF(mc.x() - 5.0, mc.y() - 5.0, 10.0, 10.0));
        QFont cf(QStringLiteral("Consolas"), 7, QFont::Bold);
        p.setFont(cf);
        p.setPen(pal.textPrimary);
        p.drawText(QRectF(mag.left(), mag.bottom() - 22.0, mag.width(), 18.0),
                   Qt::AlignCenter,
                   QStringLiteral("#38BDF8"));

        // 底部操作胶囊
        const QRectF bar(box.center().x() - 96.0, box.bottom() - 42.0, 192.0, 26.0);
        p.setBrush(pal.dark ? QColor(24, 34, 58, 235) : QColor(255, 255, 255, 240));
        p.setPen(QPen(pal.cardBorder, 1.0));
        p.drawRoundedRect(bar, 8.0, 8.0);
        QFont bf(QStringLiteral("Microsoft YaHei UI"), 8);
        p.setFont(bf);
        p.setPen(pal.textSecondary);
        p.drawText(bar, Qt::AlignCenter, QStringLiteral("悬停识别 · Tab 切层 · 双击复制"));
    }

    void paintTrayDemo(QPainter& p,
                       const QRectF& box,
                       const LiquidGlass::Palette& pal)
    {
        // 模拟屏幕与右下角任务栏
        const QRectF screen(box.left() + 24.0, box.top() + 26.0,
                            box.width() - 48.0, box.height() - 62.0);
        p.setBrush(pal.dark ? QColor(14, 22, 42, 180) : QColor(232, 242, 255, 220));
        p.setPen(QPen(pal.cardBorder, 1.0));
        p.drawRoundedRect(screen, 10.0, 10.0);

        // 任务栏
        const QRectF taskbar(screen.left() + 1.0, screen.bottom() - 40.0,
                             screen.width() - 2.0, 39.0);
        p.setBrush(pal.dark ? QColor(8, 14, 26, 235) : QColor(248, 251, 255, 245));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(taskbar, 8.0, 8.0);

        // 托盘弹窗示意菜单
        const QRectF menuRect(taskbar.right() - 166.0, taskbar.top() - 134.0, 152.0, 122.0);
        p.setBrush(pal.dark ? QColor(18, 26, 46, 240) : QColor(255, 255, 255, 248));
        p.setPen(QPen(pal.accent, 1.3));
        p.drawRoundedRect(menuRect, 10.0, 10.0);

        const QStringList items = { QStringLiteral("立即截图"),
                                    QStringLiteral("贴出剪贴板内容"),
                                    QStringLiteral("跨电脑快传 (Ctrl+3)"),
                                    QStringLiteral("新手引导与偏好设置") };
        QFont mf(QStringLiteral("Microsoft YaHei UI"), 8);
        p.setFont(mf);
        for (int i = 0; i < items.size(); ++i) {
            const QRectF ir(menuRect.left() + 8.0, menuRect.top() + 8.0 + i * 26.0,
                            menuRect.width() - 16.0, 22.0);
            if (i == 0) {
                p.setBrush(pal.accentSoft);
                p.setPen(Qt::NoPen);
                p.drawRoundedRect(ir, 5.0, 5.0);
                p.setPen(pal.accent);
            } else {
                p.setPen(pal.textPrimary);
            }
            p.drawText(ir.adjusted(8.0, 0, -4.0, 0),
                       Qt::AlignVCenter | Qt::AlignLeft,
                       items.at(i));
        }

        // 任务栏右下角高亮 AuraPin 图标位置
        const QRectF trayHighlight(taskbar.right() - 88.0, taskbar.top() + 6.0, 28.0, 26.0);
        p.setBrush(pal.accentSoft);
        p.setPen(QPen(pal.accent, 1.5));
        p.drawRoundedRect(trayHighlight, 6.0, 6.0);
        const QIcon appIcon(GlobalValues::iconPath());
        appIcon.paint(&p, trayHighlight.adjusted(5.0, 4.0, -5.0, -4.0).toRect());

        // 时间区占位
        p.setPen(pal.textSecondary);
        QFont tf(QStringLiteral("Consolas"), 8);
        p.setFont(tf);
        p.drawText(QRectF(taskbar.right() - 56.0, taskbar.top(), 48.0, taskbar.height()),
                   Qt::AlignCenter,
                   QStringLiteral("15:30"));

        QFont capF(QStringLiteral("Microsoft YaHei UI"), 8);
        p.setFont(capF);
        p.setPen(pal.textSecondary);
        p.drawText(QRectF(box.left(), box.bottom() - 28.0, box.width(), 20.0),
                   Qt::AlignCenter,
                   QStringLiteral("左键托盘图标立即截图 · 右键打开工具与设置"));
    }

    Kind m_kind;
};

} // namespace

namespace {
bool& welcomeCompletedLoaded()
{
    static bool s_loaded = false;
    return s_loaded;
}

bool& welcomeCompletedValue()
{
    static bool s_done = false;
    return s_done;
}
} // namespace

bool WelcomeGuideDialog::isCompleted()
{
    if (!welcomeCompletedLoaded()) {
        QSettings s(LiquidGlass::uiConfigFilePath(), QSettings::IniFormat);
        s.beginGroup(QStringLiteral("Onboarding"));
        welcomeCompletedValue() =
          s.value(QStringLiteral("completed"), false).toBool();
        s.endGroup();
        welcomeCompletedLoaded() = true;
    }
    return welcomeCompletedValue();
}

void WelcomeGuideDialog::setCompleted(bool done)
{
    if (welcomeCompletedLoaded() && welcomeCompletedValue() == done) {
        return;
    }
    welcomeCompletedValue() = done;
    welcomeCompletedLoaded() = true;
    QSettings s(LiquidGlass::uiConfigFilePath(), QSettings::IniFormat);
    s.beginGroup(QStringLiteral("Onboarding"));
    s.setValue(QStringLiteral("completed"), done);
    s.endGroup();
    s.sync();
}

WelcomeGuideDialog::WelcomeGuideDialog(QWidget* parent)
  : QDialog(parent)
{
    setWindowFlags(Qt::FramelessWindowHint | Qt::Window);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(QStringLiteral("欢迎使用 AuraPin 极光贴图"));
    setWindowIcon(QIcon(GlobalValues::iconPath()));
    setFixedSize(840, 560);

    setupUi();
    applyTheme();
    refreshDynamicLabels();
    goToStep(0);

    if (QScreen* scr = QApplication::primaryScreen()) {
        const QRect avail = scr->availableGeometry();
        move(avail.center() - rect().center());
    }
}

void WelcomeGuideDialog::setupUi()
{
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(10, 10, 10, 10);

    m_shell = new QFrame(this);
    m_shell->setObjectName(QStringLiteral("WelcomeGlassShell"));
    outer->addWidget(m_shell);

    auto* shellLay = new QVBoxLayout(m_shell);
    shellLay->setContentsMargins(22, 16, 22, 18);
    shellLay->setSpacing(12);

    // 1. 顶部栏（可拖拽）
    m_headerBar = new QWidget(m_shell);
    m_headerBar->setFixedHeight(42);
    m_headerBar->installEventFilter(this);
    auto* headLay = new QHBoxLayout(m_headerBar);
    headLay->setContentsMargins(2, 0, 2, 0);
    headLay->setSpacing(10);

    auto* iconLbl = new QLabel(m_headerBar);
    iconLbl->setPixmap(QIcon(GlobalValues::iconPath()).pixmap(28, 28));
    iconLbl->setFixedSize(28, 28);

    m_titleLabel = new QLabel(QStringLiteral("AuraPin 极光贴图"), m_headerBar);
    m_titleLabel->setObjectName(QStringLiteral("GuideTitle"));

    m_badgeLabel = new QLabel(
      QStringLiteral("v%1 · 新手引导").arg(QStringLiteral(APP_VERSION)),
      m_headerBar);
    m_badgeLabel->setObjectName(QStringLiteral("GuideBadge"));

    m_skipBtn = new QPushButton(QStringLiteral("跳过引导"), m_headerBar);
    m_skipBtn->setProperty("ghostBtn", true);
    m_skipBtn->setFixedHeight(28);
    m_skipBtn->setCursor(Qt::PointingHandCursor);
    connect(m_skipBtn, &QPushButton::clicked, this, [this]() {
        finishGuide(true);
    });

    m_closeBtn = new QPushButton(QStringLiteral("×"), m_headerBar);
    m_closeBtn->setProperty("closeBtn", true);
    m_closeBtn->setFixedSize(28, 28);
    m_closeBtn->setCursor(Qt::PointingHandCursor);
    connect(m_closeBtn, &QPushButton::clicked, this, [this]() {
        finishGuide(true);
    });

    headLay->addWidget(iconLbl);
    headLay->addWidget(m_titleLabel);
    headLay->addWidget(m_badgeLabel);
    headLay->addStretch();
    headLay->addWidget(m_skipBtn);
    headLay->addWidget(m_closeBtn);
    shellLay->addWidget(m_headerBar);

    auto* topDiv = new QFrame(m_shell);
    topDiv->setObjectName(QStringLiteral("GuideDivider"));
    topDiv->setFixedHeight(1);
    shellLay->addWidget(topDiv);

    // 2. 中部 4 步内容区
    m_stack = new QStackedWidget(m_shell);
    m_stack->addWidget(buildStep1CapturePage());
    m_stack->addWidget(buildStep2ToolboxPage());
    m_stack->addWidget(buildStep3CustomizePage());
    m_stack->addWidget(buildStep4TrayReadyPage());
    shellLay->addWidget(m_stack, 1);

    auto* botDiv = new QFrame(m_shell);
    botDiv->setObjectName(QStringLiteral("GuideDivider"));
    botDiv->setFixedHeight(1);
    shellLay->addWidget(botDiv);

    // 3. 底部引导控制栏
    auto* footLay = new QHBoxLayout();
    footLay->setContentsMargins(2, 2, 2, 0);
    footLay->setSpacing(10);

    for (int i = 0; i < 4; ++i) {
        auto* dot = new QPushButton(m_shell);
        dot->setProperty("stepDot", true);
        dot->setCheckable(true);
        dot->setFixedSize(24, 8);
        dot->setCursor(Qt::PointingHandCursor);
        dot->setToolTip(QStringLiteral("第 %1 步").arg(i + 1));
        connect(dot, &QPushButton::clicked, this, [this, i]() { goToStep(i); });
        m_stepDots.append(dot);
        footLay->addWidget(dot);
    }

    m_stepIndicatorLabel = new QLabel(QStringLiteral("1 / 4"), m_shell);
    m_stepIndicatorLabel->setProperty("mutedText", true);
    footLay->addWidget(m_stepIndicatorLabel);

    footLay->addSpacing(12);

    m_footerAutostartCheck =
      new QCheckBox(QStringLiteral("开机自动启动 AuraPin"), m_shell);
    m_footerAutostartCheck->setCursor(Qt::PointingHandCursor);
    connect(m_footerAutostartCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_loading) {
            ConfigHandler().setStartupLaunch(on);
            syncAutostartChecks(on);
        }
    });
    footLay->addWidget(m_footerAutostartCheck);

    footLay->addStretch();

    m_prevBtn = new QPushButton(QStringLiteral("上一步"), m_shell);
    m_prevBtn->setProperty("ghostBtn", true);
    m_prevBtn->setFixedSize(92, 34);
    m_prevBtn->setCursor(Qt::PointingHandCursor);
    connect(m_prevBtn, &QPushButton::clicked, this, [this]() {
        if (m_currentStep > 0) {
            goToStep(m_currentStep - 1);
        }
    });

    m_nextBtn = new QPushButton(QStringLiteral("下一步"), m_shell);
    m_nextBtn->setProperty("primaryPill", true);
    m_nextBtn->setFixedHeight(34);
    m_nextBtn->setMinimumWidth(128);
    m_nextBtn->setCursor(Qt::PointingHandCursor);
    connect(m_nextBtn, &QPushButton::clicked, this, [this]() {
        if (m_currentStep < m_stack->count() - 1) {
            goToStep(m_currentStep + 1);
        } else {
            finishGuide(true);
        }
    });

    footLay->addWidget(m_prevBtn);
    footLay->addWidget(m_nextBtn);
    shellLay->addLayout(footLay);
}

QWidget* WelcomeGuideDialog::buildStep1CapturePage()
{
    auto* page = new QWidget();
    auto* lay = new QHBoxLayout(page);
    lay->setContentsMargins(4, 8, 4, 8);
    lay->setSpacing(20);

    auto* leftCol = new QVBoxLayout();
    leftCol->setSpacing(12);

    auto* tag = new QLabel(QStringLiteral("STEP 01 // 智能吸附截图"), page);
    tag->setProperty("accentBadge", true);
    tag->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    auto* h1 = new QLabel(QStringLiteral("指哪锁哪，一步到位"), page);
    h1->setProperty("heroTitle", true);

    auto* desc = new QLabel(
      QStringLiteral("无需反复手动拉框，悬停即可自动识别窗口、弹窗与界面控件；"
                     "支持微调、放大镜像素取色及完整矢量标注。"),
      page);
    desc->setProperty("bodyText", true);
    desc->setWordWrap(true);

    auto* hotkeyRow = new QHBoxLayout();
    hotkeyRow->setSpacing(8);
    auto* hkTitle = new QLabel(QStringLiteral("当前截图热键："), page);
    hkTitle->setProperty("mutedText", true);
    m_captureHotkeyPill = new QLabel(QStringLiteral("Ctrl+1 / PrtSc"), page);
    m_captureHotkeyPill->setProperty("keyPill", true);
    hotkeyRow->addWidget(hkTitle);
    hotkeyRow->addWidget(m_captureHotkeyPill);
    hotkeyRow->addStretch();

    auto* card = new GuideGlassCard(page);
    m_cards.append(card);
    auto* cLay = new QVBoxLayout(card);
    cLay->setContentsMargins(14, 12, 14, 12);
    cLay->setSpacing(6);
    const QStringList tips = {
        QStringLiteral("• 鼠标悬停自动吸附控件，Tab / 滚轮切换父子层级"),
        QStringLiteral("• 按 Alt 启用纯视觉射线，按 F 在任意位置自适应贴边"),
        QStringLiteral("• 悬停态可双击直接复制，或按 Enter / Ctrl+C 截取高亮框"),
        QStringLiteral("• 放大镜支持 Shift 切色值格式、C 键复制颜色；按 Esc 取消本次截图")
    };
    for (const QString& t : tips) {
        auto* l = new QLabel(t, card);
        l->setProperty("tipText", true);
        l->setWordWrap(true);
        cLay->addWidget(l);
    }

    m_trialCaptureBtn =
      new QPushButton(QStringLiteral("立即试截一次"), page);
    m_trialCaptureBtn->setProperty("primaryPill", true);
    m_trialCaptureBtn->setFixedSize(148, 36);
    m_trialCaptureBtn->setCursor(Qt::PointingHandCursor);
    connect(m_trialCaptureBtn,
            &QPushButton::clicked,
            this,
            &WelcomeGuideDialog::triggerTrialCapture);

    leftCol->addWidget(tag);
    leftCol->addWidget(h1);
    leftCol->addWidget(desc);
    leftCol->addLayout(hotkeyRow);
    leftCol->addWidget(card);
    leftCol->addStretch();
    leftCol->addWidget(m_trialCaptureBtn);

    auto* demo = new GuideIllustrationWidget(
      GuideIllustrationWidget::SnapAndMagnifier, page);
    m_illustrations.append(demo);

    lay->addLayout(leftCol, 5);
    lay->addWidget(demo, 5);
    return page;
}

QWidget* WelcomeGuideDialog::buildStep2ToolboxPage()
{
    auto* page = new QWidget();
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(4, 6, 4, 6);
    lay->setSpacing(12);

    auto* topRow = new QHBoxLayout();
    auto* tag = new QLabel(QStringLiteral("STEP 02 // 全能效率工具箱"), page);
    tag->setProperty("accentBadge", true);
    auto* h1 =
      new QLabel(QStringLiteral("贴图、跨电脑快传、OCR、长截图、录屏与美化一应俱全"), page);
    h1->setProperty("heroSubTitle", true);
    topRow->addWidget(tag);
    topRow->addSpacing(8);
    topRow->addWidget(h1, 1);
    lay->addLayout(topRow);

    struct FeatureItem
    {
        QString key;
        QString title;
        QString desc;
    };
    const QVector<FeatureItem> items = {
        { QStringLiteral("Ctrl+2 / Ctrl+T"),
          QStringLiteral("多类型桌面贴图"),
          QStringLiteral("将截图或剪贴板图像、颜色值、可拖出文件与文本便签置顶钉在屏幕上，支持滚轮缩放胶囊与双击关闭。") },
        { QStringLiteral("Ctrl+3 / Shift+S"),
          QStringLiteral("局域网跨电脑加密快传"),
          QStringLiteral("同一 Wi-Fi/内网自动发现设备，手动互传高清图片与文字（不监听日常剪贴板），AES-256-GCM 加密直达对方剪贴板。") },
        { QStringLiteral("Shift+C"),
          QStringLiteral("本地 RapidOCR 文字识别"),
          QStringLiteral("内置 PP-OCRv4 ONNX 模型，提供双栏原图比对框或静默识别直接复制，识别结果支持一键发送到局域网设备。") },
        { QStringLiteral("L"),
          QStringLiteral("滚动长截图自动拼接"),
          QStringLiteral("支持自动向下发送滚轮或手动滚动，内置粘性顶栏/底栏剔除与去重拼接。") },
        { QStringLiteral("G"),
          QStringLiteral("原生录屏 MP4 / GIF"),
          QStringLiteral("采用 Windows 原生 Media Foundation H.264 与内置 GIF89a 编码，15-60 FPS 流畅录制，自绘框体免疫拍入。") },
        { QStringLiteral("B / 托盘"),
          QStringLiteral("截图美化与延迟截图"),
          QStringLiteral("一键套用极光渐变背景、圆角裁剪与立体阴影；托盘右键支持 3s / 5s / 10s 环形倒计时延迟截图。") }
    };

    auto* grid = new QGridLayout();
    grid->setSpacing(12);
    for (int i = 0; i < items.size(); ++i) {
        auto* card = new GuideGlassCard(page);
        m_cards.append(card);
        auto* cl = new QVBoxLayout(card);
        cl->setContentsMargins(14, 12, 14, 12);
        cl->setSpacing(6);

        auto* head = new QHBoxLayout();
        auto* titleLbl = new QLabel(items.at(i).title, card);
        titleLbl->setProperty("cardTitle", true);
        auto* keyLbl = new QLabel(items.at(i).key, card);
        keyLbl->setProperty("keyPill", true);
        if (i == 0) {
            m_pinHotkeyPill = keyLbl;
        } else if (i == 1) {
            m_lanHotkeyPill = keyLbl;
        }
        head->addWidget(titleLbl, 1);
        head->addWidget(keyLbl);

        auto* descLbl = new QLabel(items.at(i).desc, card);
        descLbl->setProperty("tipText", true);
        descLbl->setWordWrap(true);

        cl->addLayout(head);
        cl->addWidget(descLbl, 1);
        grid->addWidget(card, i / 2, i % 2);
    }

    lay->addLayout(grid, 1);
    return page;
}

QWidget* WelcomeGuideDialog::buildStep3CustomizePage()
{
    auto* page = new QWidget();
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(4, 6, 4, 6);
    lay->setSpacing(12);

    auto* topRow = new QHBoxLayout();
    auto* tag = new QLabel(QStringLiteral("STEP 03 // 系统集成与快捷选项"), page);
    tag->setProperty("accentBadge", true);
    auto* h1 = new QLabel(QStringLiteral("通透液态玻璃已默认启用，按需配置常用系统选项"), page);
    h1->setProperty("heroSubTitle", true);
    topRow->addWidget(tag);
    topRow->addSpacing(8);
    topRow->addWidget(h1, 1);
    lay->addLayout(topRow);

    // 快捷系统开关卡片
    auto* sysCard = new GuideGlassCard(page);
    m_cards.append(sysCard);
    auto* sLay = new QVBoxLayout(sysCard);
    sLay->setContentsMargins(14, 12, 14, 12);
    sLay->setSpacing(8);

    auto addSwitchRow = [&](const QString& title,
                            const QString& sub,
                            QCheckBox** outChk) {
        auto* row = new QHBoxLayout();
        auto* txtCol = new QVBoxLayout();
        txtCol->setSpacing(2);
        auto* tl = new QLabel(title, sysCard);
        tl->setProperty("cardTitle", true);
        auto* sl = new QLabel(sub, sysCard);
        sl->setProperty("tipText", true);
        txtCol->addWidget(tl);
        txtCol->addWidget(sl);

        auto* sw = new GuideToggleSwitch(sysCard);
        *outChk = sw;
        row->addLayout(txtCol, 1);
        row->addWidget(sw);
        sLay->addLayout(row);
    };

    addSwitchRow(QStringLiteral("开机自动启动 AuraPin"),
                 QStringLiteral("登录 Windows 后静默常驻托盘，热键随时待命（不会重复弹出本引导）"),
                 &m_pageAutostartCheck);
    connect(m_pageAutostartCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_loading) {
            ConfigHandler().setStartupLaunch(on);
            syncAutostartChecks(on);
        }
    });

#ifdef Q_OS_WIN
    addSwitchRow(QStringLiteral("启用 PrintScreen 键直接截图"),
                 QStringLiteral("除 Ctrl+1 外，直接按键盘 PrtSc 也能迅速呼出智能吸附框"),
                 &m_prtscEnableCheck);
    connect(m_prtscEnableCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (m_loading) {
            return;
        }
        GlobalShortcutFilter::saveHotkeys(
          GlobalShortcutFilter::loadCaptureHotkey(),
          GlobalShortcutFilter::loadPinHotkey(),
          on);
        if (FlameshotDaemon::instance()) {
            FlameshotDaemon::instance()->reloadGlobalHotkeys();
        }
        refreshDynamicLabels();
    });

    addSwitchRow(QStringLiteral("解除 Windows 系统强占 PrintScreen 键"),
                 QStringLiteral("关闭系统「使用 PrtSc 键打开屏幕截图」避免键位冲突（无需管理员权限）"),
                 &m_disableWinSnipCheck);
    connect(m_disableWinSnipCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (m_loading) {
            return;
        }
        if (!WinIntegration::setPrintScreenSnippingDisabled(on)) {
            m_loading = true;
            m_disableWinSnipCheck->setChecked(!on);
            m_loading = false;
            QMessageBox::warning(
              this,
              QStringLiteral("AuraPin 系统集成"),
              QStringLiteral("修改系统 PrtSc 注册表失败，请检查权限设置。"));
        }
    });
#endif

    addSwitchRow(QStringLiteral("启用局域网跨电脑接收"),
                 QStringLiteral("同局域网设备可发现本机并发送图片或文字（陌生设备首次会弹窗确认防骚扰）"),
                 &m_lanEnableCheck);
    connect(m_lanEnableCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (m_loading) {
            return;
        }
        LanShareConfig::setEnabled(on);
        if (FlameshotDaemon::instance()) {
            FlameshotDaemon::instance()->ensureLanShareService()->reloadConfig();
        }
    });

    lay->addWidget(sysCard);
    return page;
}

QWidget* WelcomeGuideDialog::buildStep4TrayReadyPage()
{
    auto* page = new QWidget();
    auto* lay = new QHBoxLayout(page);
    lay->setContentsMargins(4, 8, 4, 8);
    lay->setSpacing(20);

    auto* leftCol = new QVBoxLayout();
    leftCol->setSpacing(12);

    auto* tag = new QLabel(QStringLiteral("STEP 04 // 一切就绪"), page);
    tag->setProperty("accentBadge", true);
    tag->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    auto* h1 = new QLabel(QStringLiteral("随时呼出，安静常驻系统托盘"), page);
    h1->setProperty("heroTitle", true);

    m_readySummaryLabel = new QLabel(
      QStringLiteral("点击右下角「开始使用」后，AuraPin 将退隐至 Windows 系统托盘。"
                     "下次只需按下快捷键或点击托盘图标，即可随时截图、贴图、跨电脑快传与文字识别。"),
      page);
    m_readySummaryLabel->setProperty("bodyText", true);
    m_readySummaryLabel->setWordWrap(true);

    auto* cheatCard = new GuideGlassCard(page);
    m_cards.append(cheatCard);
    auto* grid = new QGridLayout(cheatCard);
    grid->setContentsMargins(14, 12, 14, 12);
    grid->setSpacing(8);

    const QVector<QPair<QString, QString>> cheats = {
        { QStringLiteral("智能截图"), QStringLiteral("Ctrl+1 / PrtSc") },
        { QStringLiteral("剪贴板贴图"), QStringLiteral("Ctrl+2") },
        { QStringLiteral("局域网跨电脑快传"), QStringLiteral("Ctrl+3 / Shift+S") },
        { QStringLiteral("文字识别 / 长图 / 录屏"), QStringLiteral("Shift+C / L / G") },
        { QStringLiteral("美化导出 / 帮助速查卡"), QStringLiteral("B / F1") },
        { QStringLiteral("取消本次截图"), QStringLiteral("Esc") },
    };
    for (int i = 0; i < cheats.size(); ++i) {
        auto* nameLbl = new QLabel(cheats.at(i).first, cheatCard);
        nameLbl->setProperty("tipText", true);
        auto* keyLbl = new QLabel(cheats.at(i).second, cheatCard);
        keyLbl->setProperty("keyPill", true);
        grid->addWidget(nameLbl, i, 0);
        grid->addWidget(keyLbl, i, 1, Qt::AlignRight);
    }

    m_openSettingsBtn =
      new QPushButton(QStringLiteral("打开完整偏好设置（50+ 快捷键可改）"), page);
    m_openSettingsBtn->setProperty("ghostBtn", true);
    m_openSettingsBtn->setFixedHeight(34);
    m_openSettingsBtn->setCursor(Qt::PointingHandCursor);
    connect(m_openSettingsBtn, &QPushButton::clicked, this, [this]() {
        finishGuide(false);
        Flameshot::instance()->config();
    });

    leftCol->addWidget(tag);
    leftCol->addWidget(h1);
    leftCol->addWidget(m_readySummaryLabel);
    leftCol->addWidget(cheatCard);
    leftCol->addStretch();
    leftCol->addWidget(m_openSettingsBtn);

    auto* trayDemo =
      new GuideIllustrationWidget(GuideIllustrationWidget::TrayLocation, page);
    m_illustrations.append(trayDemo);

    lay->addLayout(leftCol, 5);
    lay->addWidget(trayDemo, 5);
    return page;
}

void WelcomeGuideDialog::goToStep(int stepIndex)
{
    m_currentStep = qBound(0, stepIndex, m_stack->count() - 1);
    m_stack->setCurrentIndex(m_currentStep);

    for (int i = 0; i < m_stepDots.size(); ++i) {
        m_stepDots.at(i)->setChecked(i == m_currentStep);
        m_stepDots.at(i)->setFixedWidth(i == m_currentStep ? 30 : 12);
    }
    m_stepIndicatorLabel->setText(
      QStringLiteral("%1 / %2").arg(m_currentStep + 1).arg(m_stack->count()));

    m_prevBtn->setEnabled(m_currentStep > 0);
    m_prevBtn->setVisible(m_currentStep > 0);
    m_nextBtn->setText(m_currentStep == m_stack->count() - 1
                         ? QStringLiteral("开始使用 AuraPin")
                         : QStringLiteral("下一步"));
}

void WelcomeGuideDialog::syncAutostartChecks(bool checked)
{
    m_loading = true;
    if (m_footerAutostartCheck) {
        m_footerAutostartCheck->setChecked(checked);
    }
    if (m_pageAutostartCheck) {
        m_pageAutostartCheck->setChecked(checked);
    }
    m_loading = false;
}

void WelcomeGuideDialog::refreshDynamicLabels()
{
    m_loading = true;

    const bool autoStart = ConfigHandler().startupLaunch();
    if (m_footerAutostartCheck) {
        m_footerAutostartCheck->setChecked(autoStart);
    }
    if (m_pageAutostartCheck) {
        m_pageAutostartCheck->setChecked(autoStart);
    }
    if (m_lanEnableCheck) {
        m_lanEnableCheck->setChecked(LanShareConfig::isEnabled());
    }

#ifdef Q_OS_WIN
    const QString capHk = GlobalShortcutFilter::loadCaptureHotkey();
    const QString pinHk = GlobalShortcutFilter::loadPinHotkey();
    const QString lanHk = GlobalShortcutFilter::loadLanSendHotkey();
    const bool prtScr = GlobalShortcutFilter::loadPrintScreenEnabled();

    if (m_prtscEnableCheck) {
        m_prtscEnableCheck->setChecked(prtScr);
    }
    if (m_disableWinSnipCheck) {
        m_disableWinSnipCheck->setChecked(
          WinIntegration::isPrintScreenSnippingDisabled());
    }
    if (m_captureHotkeyPill) {
        QString label =
          capHk.isEmpty() ? QStringLiteral("未绑定") : capHk;
        if (prtScr) {
            label = capHk.isEmpty() ? QStringLiteral("PrtSc")
                                    : QStringLiteral("%1 / PrtSc").arg(capHk);
        }
        m_captureHotkeyPill->setText(label);
    }
    if (m_pinHotkeyPill) {
        const QString inCapPin =
          ConfigHandler().shortcut(QStringLiteral("TYPE_PIN"));
        QString label =
          pinHk.isEmpty() ? QStringLiteral("Ctrl+2") : pinHk;
        if (!inCapPin.isEmpty()) {
            label += QStringLiteral(" / %1").arg(
              ShortcutMatcher::displayLabel(inCapPin));
        }
        m_pinHotkeyPill->setText(label);
    }
    if (m_lanHotkeyPill) {
        const QString inCapLan =
          ConfigHandler().shortcut(QStringLiteral("TYPE_LAN_SEND"));
        QString label =
          lanHk.isEmpty() ? QStringLiteral("Ctrl+3") : lanHk;
        if (!inCapLan.isEmpty()) {
            label += QStringLiteral(" / %1").arg(
              ShortcutMatcher::displayLabel(inCapLan));
        }
        m_lanHotkeyPill->setText(label);
    }
#endif
    m_loading = false;
}

void WelcomeGuideDialog::triggerTrialCapture()
{
    hide();
    QTimer::singleShot(240, this, [this]() {
        auto* fs = Flameshot::instance();
        auto connTaken = std::make_shared<QMetaObject::Connection>();
        auto connFailed = std::make_shared<QMetaObject::Connection>();
        auto restoreGuide = [this, fs, connTaken, connFailed]() {
            QObject::disconnect(*connTaken);
            QObject::disconnect(*connFailed);
            QTimer::singleShot(180, this, [this]() {
                show();
                raise();
                activateWindow();
            });
        };
        *connTaken = connect(fs, &Flameshot::captureTaken, this,
                             [restoreGuide](const QPixmap&) { restoreGuide(); });
        *connFailed = connect(fs, &Flameshot::captureFailed, this, restoreGuide);
        if (!fs->gui()) {
            restoreGuide();
        }
    });
}

void WelcomeGuideDialog::finishGuide(bool showToastNotice)
{
    setCompleted(true);
    m_suppressFinishToast = !showToastNotice;
    close();
}

void WelcomeGuideDialog::closeEvent(QCloseEvent* event)
{
    setCompleted(true);
    if (!m_suppressFinishToast) {
        QString hkText = QStringLiteral("Ctrl+1");
#ifdef Q_OS_WIN
        const QString cap = GlobalShortcutFilter::loadCaptureHotkey();
        if (!cap.isEmpty()) {
            hkText = cap;
        } else if (GlobalShortcutFilter::loadPrintScreenEnabled()) {
            hkText = QStringLiteral("PrtSc");
        }
#endif
        GlassToast::showMessage(
          QStringLiteral("AuraPin 已常驻系统托盘，按 %1 随时截图").arg(hkText),
          GlassToast::Level::Info,
          2800);
    }
    QDialog::closeEvent(event);
}

bool WelcomeGuideDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_headerBar) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                m_dragging = true;
                m_dragOffset =
                  me->globalPosition().toPoint() - frameGeometry().topLeft();
                return true;
            }
        } else if (event->type() == QEvent::MouseMove && m_dragging) {
            auto* me = static_cast<QMouseEvent*>(event);
            move(me->globalPosition().toPoint() - m_dragOffset);
            return true;
        } else if (event->type() == QEvent::MouseButtonRelease) {
            m_dragging = false;
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

void WelcomeGuideDialog::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        finishGuide(true);
        return;
    }
    QDialog::keyPressEvent(event);
}

void WelcomeGuideDialog::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    if (!p.isActive()) {
        return;
    }
    LiquidGlass::paintGlassWindowShell(p,
                                       QRectF(rect()).adjusted(10, 10, -10, -10),
                                       18.0,
                                       LiquidGlass::currentPalette());
}

void WelcomeGuideDialog::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
    const auto pal = LiquidGlass::currentPalette();
    LiquidGlass::applyWin11Backdrop(this, pal.dark, true);
}

void WelcomeGuideDialog::applyTheme()
{
    const auto mode = LiquidGlass::currentThemeMode();
    const auto pal = LiquidGlass::paletteForTheme(mode);
    if (isVisible()) {
        LiquidGlass::applyWin11Backdrop(this, pal.dark, true);
    }
    m_appliedThemeId = static_cast<int>(mode);

    const QString text = pal.textPrimary.name();
    const QString muted = pal.textSecondary.name();
    const QString accent = pal.accent.name();
    const QString accentSec = pal.accentSecondary.name();
    const QString accentSoft = pal.accentSoft.name(QColor::HexArgb);
    const QString cardBorder = pal.cardBorder.name(QColor::HexArgb);
    const QString divider = pal.divider.name(QColor::HexArgb);
    const QString hoverBg = pal.hoverBg.name(QColor::HexArgb);
    const QString primaryTxt =
      pal.dark ? QStringLiteral("#071220") : QStringLiteral("#FFFFFF");
    const QString ghostBg =
      pal.dark ? QStringLiteral("rgba(255,255,255,20)")
               : QStringLiteral("rgba(255,255,255,155)");
    const QString dotOff =
      pal.dark ? QStringLiteral("rgba(255,255,255,48)")
               : QStringLiteral("rgba(15,23,42,48)");

    setStyleSheet(
      QStringLiteral(
        "QFrame#WelcomeGlassShell { background: transparent; border: none; }"
        "QFrame#GuideDivider { background: %1; }"
        "QLabel#GuideTitle { color: %2; font-family: 'Microsoft YaHei UI'; "
        "font-size: 16px; font-weight: 700; }"
        "QLabel#GuideBadge { color: %4; background: %5; border: 1px solid %6; "
        "border-radius: 6px; padding: 2px 8px; font-family: 'Consolas', "
        "'Microsoft YaHei UI'; font-size: 11px; font-weight: 700; }"
        "QLabel[heroTitle=\"true\"] { color: %2; font-family: 'Microsoft YaHei UI'; "
        "font-size: 22px; font-weight: 700; }"
        "QLabel[heroSubTitle=\"true\"] { color: %2; font-family: 'Microsoft YaHei UI'; "
        "font-size: 15px; font-weight: 700; }"
        "QLabel[bodyText=\"true\"] { color: %3; font-family: 'Microsoft YaHei UI'; "
        "font-size: 13px; }"
        "QLabel[cardTitle=\"true\"] { color: %2; font-family: 'Microsoft YaHei UI'; "
        "font-size: 13px; font-weight: 700; }"
        "QLabel[tipText=\"true\"] { color: %3; font-family: 'Microsoft YaHei UI'; "
        "font-size: 12px; }"
        "QLabel[mutedText=\"true\"] { color: %3; font-family: 'Microsoft YaHei UI'; "
        "font-size: 12px; }"
        "QLabel[accentBadge=\"true\"] { color: %4; background: %5; "
        "border: 1px solid %6; border-radius: 5px; padding: 2px 8px; "
        "font-family: 'Consolas', 'Microsoft YaHei UI'; font-size: 11px; font-weight: 700; }"
        "QLabel[keyPill=\"true\"] { color: %4; background: %5; "
        "border: 1px solid %6; border-radius: 6px; padding: 2px 9px; "
        "font-family: 'Consolas', 'Microsoft YaHei UI'; font-size: 11.5px; font-weight: 700; }"
        "QCheckBox { color: %2; font-family: 'Microsoft YaHei UI'; font-size: 12.5px; }"
        "QPushButton[primaryPill=\"true\"] { "
        "background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 %4, stop:1 %7); "
        "color: %8; border: none; border-radius: 9px; padding: 0 18px; "
        "font-family: 'Microsoft YaHei UI'; font-size: 13px; font-weight: 700; }"
        "QPushButton[primaryPill=\"true\"]:hover { opacity: 0.92; }"
        "QPushButton[ghostBtn=\"true\"] { background: %9; color: %2; "
        "border: 1px solid %6; border-radius: 8px; padding: 0 12px; "
        "font-family: 'Microsoft YaHei UI'; font-size: 12.5px; }"
        "QPushButton[ghostBtn=\"true\"]:hover { background: %10; border-color: %4; }"
        "QPushButton[closeBtn=\"true\"] { background: transparent; color: %3; "
        "border: 1px solid transparent; border-radius: 7px; font-size: 16px; font-weight: 700; }"
        "QPushButton[closeBtn=\"true\"]:hover { background: rgba(255, 80, 120, 45); "
        "color: #FF6B93; }"
        "QPushButton[stepDot=\"true\"] { background: %11; border: none; border-radius: 4px; }"
        "QPushButton[stepDot=\"true\"]:checked { background: %4; }")
        .arg(divider, text, muted, accent, accentSoft, cardBorder, accentSec,
             primaryTxt, ghostBg, hoverBg, dotOff));

    for (auto* c : m_cards) {
        if (c) {
            c->update();
        }
    }
    for (auto* ill : m_illustrations) {
        if (ill) {
            ill->update();
        }
    }
    update();
}
