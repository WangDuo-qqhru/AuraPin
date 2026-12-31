// SPDX-License-Identifier: GPL-3.0-or-later

#include "configwindow.h"

#include "core/flameshotdaemon.h"
#ifdef Q_OS_WIN
#include "core/globalshortcutfilter.h"
#include "utils/winintegration.h"
#endif
#include "ocr/rapidocrengine.h"
#include "lanshare/lanshareconfig.h"
#include "lanshare/lanshareservice.h"
#include "recording/screenrecorder.h"
#include "tools/pin/pinwidget.h"
#include "utils/confighandler.h"
#include "utils/filenamehandler.h"
#include "utils/globalvalues.h"
#include "utils/memorytrimmer.h"
#include "utils/shortcutmatcher.h"
#include "widgets/glasstoast.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QColorDialog>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLinearGradient>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QShowEvent>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStyle>
#include <QSysInfo>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

#ifndef FLAMESHOT_GIT_HASH
#define FLAMESHOT_GIT_HASH "-"
#endif

namespace {

QString ocrSettingsPath()
{
    const QFileInfo fi(ConfigHandler().configFilePath());
    return fi.dir().filePath(QStringLiteral("ocr-config.ini"));
}

class CyberShellFrame : public QFrame
{
public:
    explicit CyberShellFrame(QWidget* parent = nullptr)
      : QFrame(parent)
    {}

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        if (!p.isActive()) {
            return;
        }
        LiquidGlass::paintGlassWindowShell(
          p, QRectF(rect()), 8.0, LiquidGlass::currentPalette());
    }
};

class CyberHudCard : public QFrame
{
public:
    explicit CyberHudCard(QWidget* parent = nullptr)
      : QFrame(parent)
    {}

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        if (!p.isActive()) {
            return;
        }
        LiquidGlass::paintCyberCard(
          p, QRectF(rect()), LiquidGlass::currentPalette(), 11.0);
    }
};

class CyberNavButton : public QPushButton
{
public:
    CyberNavButton(int idx, const QString& label, QWidget* parent = nullptr)
      : QPushButton(parent)
      , m_index(idx)
      , m_label(label)
    {
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setFixedHeight(38);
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
        const bool checked = isChecked();
        const bool hovered = underMouse();
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

        if (checked || hovered) {
            QPainterPath path;
            if (pal.isLiquid) {
                path.addRoundedRect(r, 10.0, 10.0);
            } else {
                path = LiquidGlass::chamferedRectPath(r, 7.0);
            }
            if (checked) {
                QLinearGradient g(r.topLeft(), r.bottomRight());
                g.setColorAt(0.0, pal.accentSoft);
                g.setColorAt(1.0,
                             QColor(pal.accentSecondary.red(),
                                    pal.accentSecondary.green(),
                                    pal.accentSecondary.blue(),
                                    pal.dark ? 34 : 20));
                p.fillPath(path, g);
                p.setPen(QPen(pal.isLiquid ? pal.rimTop : pal.accent, 1.0));
                p.drawPath(path);

                // Left luminous indicator pill
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(pal.accent.red(),
                                  pal.accent.green(),
                                  pal.accent.blue(),
                                  70));
                p.drawRoundedRect(QRectF(2.0, 6.0, 5.0, r.height() - 12.0), 2.5, 2.5);
                p.setBrush(pal.accent);
                p.drawRoundedRect(QRectF(3.0, 8.0, 3.0, r.height() - 16.0), 1.5, 1.5);
            } else {
                p.fillPath(path, pal.hoverBg);
            }
        }

        // Vector sci-fi icon
        const QColor ink = checked ? pal.accent : pal.textSecondary;
        p.setPen(QPen(ink, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        const QPointF ic(22.0, r.center().y());
        switch (m_index) {
            case 0: // Concentric prism
                p.drawEllipse(ic, 6.0, 6.0);
                p.drawEllipse(ic, 2.2, 2.2);
                break;
            case 1: // Reticle crosshair
                p.drawEllipse(ic, 5.5, 5.5);
                p.drawLine(QPointF(ic.x() - 7.5, ic.y()), QPointF(ic.x() - 3.0, ic.y()));
                p.drawLine(QPointF(ic.x() + 3.0, ic.y()), QPointF(ic.x() + 7.5, ic.y()));
                p.drawLine(QPointF(ic.x(), ic.y() - 7.5), QPointF(ic.x(), ic.y() - 3.0));
                p.drawLine(QPointF(ic.x(), ic.y() + 3.0), QPointF(ic.x(), ic.y() + 7.5));
                break;
            case 2: // Vector nib
                p.drawPolygon(QPolygonF({ QPointF(ic.x() + 5.0, ic.y() - 5.0),
                                          QPointF(ic.x() - 1.0, ic.y() + 5.0),
                                          QPointF(ic.x() - 5.5, ic.y() + 5.5),
                                          QPointF(ic.x() - 5.0, ic.y() + 1.0) }));
                break;
            case 3: // Pin diamond
                p.drawPolygon(QPolygonF({ QPointF(ic.x(), ic.y() - 6.0),
                                          QPointF(ic.x() + 5.5, ic.y()),
                                          QPointF(ic.x(), ic.y() + 6.0),
                                          QPointF(ic.x() - 5.5, ic.y()) }));
                p.drawPoint(ic);
                break;
            case 4: // OCR brackets
                p.drawPolyline(QPolygonF({ QPointF(ic.x() - 2.5, ic.y() - 5.5),
                                           QPointF(ic.x() - 5.5, ic.y() - 5.5),
                                           QPointF(ic.x() - 5.5, ic.y() + 5.5),
                                           QPointF(ic.x() - 2.5, ic.y() + 5.5) }));
                p.drawPolyline(QPolygonF({ QPointF(ic.x() + 2.5, ic.y() - 5.5),
                                           QPointF(ic.x() + 5.5, ic.y() - 5.5),
                                           QPointF(ic.x() + 5.5, ic.y() + 5.5),
                                           QPointF(ic.x() + 2.5, ic.y() + 5.5) }));
                p.drawLine(QPointF(ic.x() - 2.5, ic.y()),
                           QPointF(ic.x() + 2.5, ic.y()));
                break;
            case 5: // LAN bidirectional arrows
                p.drawLine(QPointF(ic.x() - 5.5, ic.y() - 2.5),
                           QPointF(ic.x() + 5.5, ic.y() - 2.5));
                p.drawPolyline(QPolygonF({ QPointF(ic.x() + 2.5, ic.y() - 5.0),
                                           QPointF(ic.x() + 5.5, ic.y() - 2.5),
                                           QPointF(ic.x() + 2.5, ic.y()) }));
                p.drawLine(QPointF(ic.x() + 5.5, ic.y() + 2.5),
                           QPointF(ic.x() - 5.5, ic.y() + 2.5));
                p.drawPolyline(QPolygonF({ QPointF(ic.x() - 2.5, ic.y()),
                                           QPointF(ic.x() - 5.5, ic.y() + 2.5),
                                           QPointF(ic.x() - 2.5, ic.y() + 5.0) }));
                break;
            default: // Terminal key
                p.drawRoundedRect(QRectF(ic.x() - 6.0, ic.y() - 5.0, 12.0, 10.0), 2.0, 2.0);
                p.drawPolyline(QPolygonF({ QPointF(ic.x() - 3.0, ic.y() - 2.0),
                                           QPointF(ic.x() - 0.5, ic.y()),
                                           QPointF(ic.x() - 3.0, ic.y() + 2.0) }));
                break;
        }

        // Label text
        QFont tf(QStringLiteral("Microsoft YaHei UI"), 9);
        tf.setWeight(checked ? QFont::DemiBold : QFont::Normal);
        p.setFont(tf);
        p.setPen(checked ? pal.textPrimary : pal.textSecondary);
        p.drawText(QRectF(36.0, 0.0, r.width() - 68.0, r.height()),
                   Qt::AlignVCenter | Qt::AlignLeft,
                   m_label);

        // Right monospace index
        QFont mf(QStringLiteral("Consolas"), 8);
        p.setFont(mf);
        p.setPen(checked ? pal.accent : QColor(pal.textSecondary.red(),
                                               pal.textSecondary.green(),
                                               pal.textSecondary.blue(),
                                               145));
        p.drawText(QRectF(r.width() - 30.0, 0.0, 20.0, r.height()),
                   Qt::AlignVCenter | Qt::AlignRight,
                   QStringLiteral("0%1").arg(m_index + 1));
    }

private:
    int m_index{ 0 };
    QString m_label;
};

class CyberToggleSwitch : public QCheckBox
{
public:
    explicit CyberToggleSwitch(QWidget* parent = nullptr)
      : QCheckBox(parent)
    {
        setFixedSize(46, 24);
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
        const QRectF track = QRectF(rect()).adjusted(2.0, 2.0, -2.0, -2.0);

        if (on) {
            // Outer neon halo
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(pal.accent.red(),
                              pal.accent.green(),
                              pal.accent.blue(),
                              underMouse() ? 78 : 48));
            p.drawRoundedRect(track.adjusted(-2.0, -2.0, 2.0, 2.0), 12.0, 12.0);

            QLinearGradient tg(track.topLeft(), track.topRight());
            tg.setColorAt(0.0, pal.accent);
            tg.setColorAt(1.0, pal.accentSecondary);
            p.setPen(QPen(pal.accentHover, 1.0));
            p.setBrush(tg);
        } else {
            p.setPen(QPen(pal.cardBorder, 1.0));
            p.setBrush(pal.dark ? QColor(8, 12, 24, underMouse() ? 220 : 185)
                                : QColor(200, 215, 238, underMouse() ? 190 : 150));
        }
        p.drawRoundedRect(track, 10.0, 10.0);

        const qreal knobSize = 14.0;
        const qreal knobX = on ? (width() - knobSize - 5.0) : 5.0;
        const qreal knobY = (height() - knobSize) * 0.5;
        const QRectF knobRect(knobX, knobY, knobSize, knobSize);

        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 80));
        p.drawEllipse(knobRect.translated(0.0, 1.0));

        p.setPen(QPen(QColor(255, 255, 255, 230), 0.8));
        p.setBrush(QColor(246, 251, 255));
        p.drawEllipse(knobRect);

        // Micro cyber core inside knob when ON
        if (on) {
            p.setPen(Qt::NoPen);
            p.setBrush(pal.accent);
            p.drawEllipse(knobRect.adjusted(4.5, 4.5, -4.5, -4.5));
        }
    }
};

} // namespace

ConfigWindow::ConfigWindow(QWidget* parent)
  : QWidget(parent)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_TranslucentBackground);
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setWindowIcon(QIcon(GlobalValues::iconPath()));
    setWindowTitle(QStringLiteral("偏好设置 - AuraPin 极光贴图"));
    resize(840, 600);
    setMinimumSize(720, 500);

    setupUi();
    loadAllValues();
    applyTheme();
    selectNavIndex(0);

    connect(ConfigHandler::getInstance(),
            &ConfigHandler::fileChanged,
            this,
            &ConfigWindow::loadAllValues);
}

ConfigWindow::~ConfigWindow()
{
    FlameshotDaemon::scheduleIdleTrim(3000);
}

void ConfigWindow::setupUi()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);

    m_shell = new CyberShellFrame(this);
    m_shell->setObjectName(QStringLiteral("GlassConfigShell"));
    root->addWidget(m_shell);

    auto* shellLayout = new QHBoxLayout(m_shell);
    shellLayout->setContentsMargins(0, 0, 0, 0);
    shellLayout->setSpacing(0);

    // Left navigation rail
    m_navPane = new QWidget(m_shell);
    m_navPane->setObjectName(QStringLiteral("GlassNavPane"));
    m_navPane->setFixedWidth(208);
    m_navPane->installEventFilter(this);
    auto* navLayout = new QVBoxLayout(m_navPane);
    navLayout->setContentsMargins(14, 18, 12, 16);
    navLayout->setSpacing(6);

    auto* brandBox = new QHBoxLayout();
    brandBox->setSpacing(10);
    auto* iconLbl = new QLabel(m_navPane);
    iconLbl->setPixmap(QIcon(GlobalValues::iconPath()).pixmap(28, 28));
    auto* titleCol = new QVBoxLayout();
    titleCol->setSpacing(2);
    auto* appTitle = new QLabel(QStringLiteral("AuraPin"), m_navPane);
    appTitle->setObjectName(QStringLiteral("NavTitle"));
    m_subTitleLabel = new QLabel(QStringLiteral("极光贴图 · 通透液态玻璃"), m_navPane);
    m_subTitleLabel->setObjectName(QStringLiteral("NavSubtitle"));
    titleCol->addWidget(appTitle);
    titleCol->addWidget(m_subTitleLabel);
    brandBox->addWidget(iconLbl);
    brandBox->addLayout(titleCol);
    brandBox->addStretch();
    navLayout->addLayout(brandBox);
    navLayout->addSpacing(16);

    const QStringList navItems = {
        QStringLiteral("常规与外观"),
        QStringLiteral("截图与吸附"),
        QStringLiteral("标注默认"),
        QStringLiteral("贴图管理"),
        QStringLiteral("文字识别 (OCR)"),
        QStringLiteral("跨电脑互传"),
        QStringLiteral("快捷键与系统")
    };
    for (int i = 0; i < navItems.size(); ++i) {
        auto* btn = new CyberNavButton(i, navItems.at(i), m_navPane);
        connect(btn, &QPushButton::clicked, this, [this, i]() {
            selectNavIndex(i);
        });
        navLayout->addWidget(btn);
        m_navButtons.append(btn);
    }
    navLayout->addStretch();

    // Right content column
    auto* rightPane = new QWidget(m_shell);
    auto* rightLayout = new QVBoxLayout(rightPane);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(0);

    m_dragArea = new QWidget(rightPane);
    m_dragArea->setFixedHeight(44);
    m_dragArea->installEventFilter(this);
    auto* hdrLayout = new QHBoxLayout(m_dragArea);
    hdrLayout->setContentsMargins(20, 8, 14, 4);

    m_telemetryLabel = new QLabel(
      QStringLiteral("SYS.01 // GENERAL & APPEARANCE"), m_dragArea);
    m_telemetryLabel->setObjectName(QStringLiteral("TelemetryTitle"));
    hdrLayout->addWidget(m_telemetryLabel);
    hdrLayout->addStretch();

    auto* minBtn = new QPushButton(QStringLiteral("—"), m_dragArea);
    minBtn->setProperty("winCtrl", true);
    minBtn->setFixedSize(28, 28);
    connect(minBtn, &QPushButton::clicked, this, &QWidget::showMinimized);

    auto* closeBtn = new QPushButton(QStringLiteral("×"), m_dragArea);
    closeBtn->setObjectName(QStringLiteral("CloseBtn"));
    closeBtn->setFixedSize(28, 28);
    connect(closeBtn, &QPushButton::clicked, this, &QWidget::close);

    hdrLayout->addWidget(minBtn);
    hdrLayout->addWidget(closeBtn);
    rightLayout->addWidget(m_dragArea);

    m_stack = new QStackedWidget(rightPane);
    m_pageScrolls.clear();
    m_pageScrolls.append(wrapInScrollArea(buildGeneralPage()));
    m_pageScrolls.append(wrapInScrollArea(buildCapturePage()));
    m_pageScrolls.append(wrapInScrollArea(buildAnnotationPage()));
    m_pageScrolls.append(wrapInScrollArea(buildPinPage()));
    m_pageScrolls.append(wrapInScrollArea(buildOcrPage()));
    m_pageScrolls.append(wrapInScrollArea(buildLanSharePage()));
    m_pageScrolls.append(wrapInScrollArea(buildAboutPage()));
    for (QScrollArea* sa : m_pageScrolls) {
        m_stack->addWidget(sa);
    }

    rightLayout->addWidget(m_stack, 1);

    auto* vSep = new QFrame(m_shell);
    vSep->setObjectName(QStringLiteral("GlassVerticalDivider"));
    vSep->setFixedWidth(1);

    shellLayout->addWidget(m_navPane);
    shellLayout->addWidget(vSep);
    shellLayout->addWidget(rightPane, 1);
}

QScrollArea* ConfigWindow::wrapInScrollArea(QWidget* content)
{
    auto* scroll = new QScrollArea(m_stack);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->viewport()->setAutoFillBackground(false);
    scroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    if (content) {
        content->setAutoFillBackground(false);
        content->setAttribute(Qt::WA_NoSystemBackground, false);
        scroll->setWidget(content);
    }
    return scroll;
}

QFrame* ConfigWindow::makeCard(const QString& tag,
                               const QString& title,
                               const QString& subtitle)
{
    auto* card = new CyberHudCard();
    auto* l = new QVBoxLayout(card);
    l->setContentsMargins(18, 14, 18, 15);
    l->setSpacing(10);

    auto* topRow = new QHBoxLayout();
    topRow->setSpacing(8);
    auto* t = new QLabel(title, card);
    t->setProperty("cardTitle", true);
    auto* tagLbl = new QLabel(tag, card);
    tagLbl->setProperty("cardTag", true);
    topRow->addWidget(t);
    topRow->addStretch();
    topRow->addWidget(tagLbl);
    l->addLayout(topRow);

    if (!subtitle.isEmpty()) {
        auto* s = new QLabel(subtitle, card);
        s->setProperty("cardDesc", true);
        s->setWordWrap(true);
        l->addWidget(s);
    }
    m_cards.append(card);
    return card;
}

QWidget* ConfigWindow::makeSwitchRow(const QString& title,
                                     const QString& desc,
                                     QCheckBox** outCheck)
{
    auto* row = new QWidget();
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(0, 2, 0, 2);
    h->setSpacing(12);

    auto* textCol = new QVBoxLayout();
    textCol->setSpacing(2);
    auto* t = new QLabel(title, row);
    t->setProperty("rowTitle", true);
    textCol->addWidget(t);
    if (!desc.isEmpty()) {
        auto* d = new QLabel(desc, row);
        d->setProperty("rowDesc", true);
        d->setWordWrap(true);
        textCol->addWidget(d);
    }

    auto* chk = new CyberToggleSwitch(row);
    *outCheck = chk;

    h->addLayout(textCol, 1);
    h->addWidget(chk, 0, Qt::AlignVCenter);
    return row;
}

QWidget* ConfigWindow::buildGeneralPage()
{
    auto* page = new QWidget();
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(18, 4, 20, 20);
    layout->setSpacing(14);

    // 1. Startup & behavior card
    auto* baseCard =
      makeCard(QStringLiteral("SYS // 01"),
               QStringLiteral("启动与驻留控制"),
               QStringLiteral("全局采用通透液态玻璃外观，支持 Win11 GPU 亚克力实时混色"));
    auto* baseLay = static_cast<QVBoxLayout*>(baseCard->layout());
    baseLay->addWidget(makeSwitchRow(
      QStringLiteral("开机自动启动"),
      QStringLiteral("登录 Windows 后自动在后台准备全局截图与贴图热键"),
      &m_startupCheck));
    baseLay->addWidget(makeSwitchRow(
      QStringLiteral("空闲时保持托盘常驻"),
      QStringLiteral("关闭后将在没有贴图和剪贴板托管时自动退出后台进程"),
      &m_keepTrayCheck));
    baseLay->addWidget(makeSwitchRow(
      QStringLiteral("显示桌面通知"),
      QStringLiteral("保存截图或静默 OCR 完成时弹出系统通知提示"),
      &m_desktopNotifyCheck));
    baseLay->addWidget(makeSwitchRow(
      QStringLiteral("显示液态玻璃轻反馈提示（Toast）"),
      QStringLiteral("复制截图、保存文件或吸管取色时在屏幕底部弹出轻量玻璃提示"),
      &m_toastCheck));

    connect(m_startupCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_loading) {
            ConfigHandler().setStartupLaunch(on);
        }
    });
    connect(m_keepTrayCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_loading) {
            ConfigHandler().setAutoCloseIdleDaemon(!on);
        }
    });
    connect(m_desktopNotifyCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_loading) {
            ConfigHandler().setShowDesktopNotification(on);
        }
    });
    connect(m_toastCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_loading) {
            GlassToast::setEnabled(on);
        }
    });
    layout->addWidget(baseCard);

    // 3. Save path & localized filename template card
    auto* saveCard = makeCard(
      QStringLiteral("IO // 03"),
      QStringLiteral("保存路径与中文命名模板"),
      QStringLiteral("一键套用中文命名预设或点击占位符标签自由拼接输出格式"));
    auto* saveLay = static_cast<QVBoxLayout*>(saveCard->layout());

    auto* pathRow = new QHBoxLayout();
    m_savePathEdit = new QLineEdit(saveCard);
    auto* browseBtn = new QPushButton(QStringLiteral("更改目录..."), saveCard);
    browseBtn->setProperty("actionPill", true);
    browseBtn->setFixedHeight(32);
    connect(browseBtn, &QPushButton::clicked, this, [this]() {
        const QString dir = QFileDialog::getExistingDirectory(
          this, QStringLiteral("选择截图保存目录"), m_savePathEdit->text());
        if (!dir.isEmpty()) {
            m_savePathEdit->setText(QDir::toNativeSeparators(dir));
            ConfigHandler().setSavePath(dir);
        }
    });
    connect(m_savePathEdit, &QLineEdit::editingFinished, this, [this]() {
        if (!m_loading && !m_savePathEdit->text().trimmed().isEmpty()) {
            ConfigHandler().setSavePath(m_savePathEdit->text().trimmed());
        }
    });
    pathRow->addWidget(m_savePathEdit, 1);
    pathRow->addWidget(browseBtn);
    saveLay->addLayout(pathRow);

    saveLay->addWidget(makeSwitchRow(
      QStringLiteral("使用固定路径静默保存"),
      QStringLiteral("点击保存或按 Ctrl+S 时直接写入上方目录，不再弹出保存对话框"),
      &m_fixedPathCheck));
    connect(m_fixedPathCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_loading) {
            ConfigHandler().setSavePathFixed(on);
        }
    });

    auto* extRow = new QHBoxLayout();
    auto* extLbl = new QLabel(QStringLiteral("默认导出格式"), saveCard);
    extLbl->setProperty("rowTitle", true);
    m_extCombo = new QComboBox(saveCard);
    m_extCombo->addItems(
      { QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("webp"), QStringLiteral("bmp") });
    LiquidGlass::styleComboBox(m_extCombo);
    connect(m_extCombo,
            &QComboBox::currentTextChanged,
            this,
            [this](const QString& fmt) {
                if (!m_loading) {
                    ConfigHandler().setSaveAsFileExtension(fmt);
                }
            });
    extRow->addWidget(extLbl);
    extRow->addStretch();
    extRow->addWidget(m_extCombo);
    saveLay->addLayout(extRow);

    auto* presetRow = new QHBoxLayout();
    presetRow->setSpacing(6);
    auto addPreset = [&](const QString& label, const QString& pat) {
        auto* btn = new QPushButton(label, saveCard);
        btn->setProperty("chipBtn", true);
        btn->setCursor(Qt::PointingHandCursor);
        connect(btn, &QPushButton::clicked, this, [this, pat]() {
            m_patternEdit->setText(pat);
            ConfigHandler().setFilenamePattern(pat);
            m_patternPreviewLabel->setText(
              QStringLiteral("实时预览：%1")
                .arg(FileNameHandler().parseFilename(pat)));
        });
        presetRow->addWidget(btn);
    };
    addPreset(QStringLiteral("标准日期时间"), QStringLiteral("%Y-%m-%d_%H-%M-%S"));
    addPreset(QStringLiteral("紧凑时间戳"), QStringLiteral("%Y%m%d_%H%M%S"));
    addPreset(QStringLiteral("中文前缀"), QStringLiteral("截图_%Y-%m-%d_%H-%M-%S"));
    presetRow->addStretch();
    saveLay->addLayout(presetRow);

    auto* tokenRow = new QHBoxLayout();
    tokenRow->setSpacing(5);
    const QList<QPair<QString, QString>> tokens = {
        { QStringLiteral("年"), QStringLiteral("%Y") },
        { QStringLiteral("月"), QStringLiteral("%m") },
        { QStringLiteral("日"), QStringLiteral("%d") },
        { QStringLiteral("时"), QStringLiteral("%H") },
        { QStringLiteral("分"), QStringLiteral("%M") },
        { QStringLiteral("秒"), QStringLiteral("%S") },
    };
    for (const auto& tk : tokens) {
        auto* btn = new QPushButton(tk.first, saveCard);
        btn->setProperty("chipBtn", true);
        btn->setCursor(Qt::PointingHandCursor);
        connect(btn, &QPushButton::clicked, this, [this, code = tk.second]() {
            m_patternEdit->insert(code);
            const QString pat = m_patternEdit->text();
            ConfigHandler().setFilenamePattern(pat);
            m_patternPreviewLabel->setText(
              QStringLiteral("实时预览：%1")
                .arg(FileNameHandler().parseFilename(pat)));
        });
        tokenRow->addWidget(btn);
    }
    tokenRow->addStretch();
    saveLay->addLayout(tokenRow);

    m_patternEdit = new QLineEdit(saveCard);
    connect(m_patternEdit, &QLineEdit::textChanged, this, [this](const QString& pat) {
        m_patternPreviewLabel->setText(
          QStringLiteral("实时预览：%1")
            .arg(FileNameHandler().parseFilename(pat)));
        if (!m_loading && !pat.trimmed().isEmpty()) {
            ConfigHandler().setFilenamePattern(pat);
        }
    });
    saveLay->addWidget(m_patternEdit);

    m_patternPreviewLabel = new QLabel(saveCard);
    m_patternPreviewLabel->setProperty("rowDesc", true);
    saveLay->addWidget(m_patternPreviewLabel);

    layout->addWidget(saveCard);
    layout->addStretch();
    return page;
}

QWidget* ConfigWindow::buildCapturePage()
{
    auto* page = new QWidget();
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(18, 4, 20, 20);
    layout->setSpacing(14);

    auto* maskCard = makeCard(
      QStringLiteral("CAP // 04"),
      QStringLiteral("选区遮罩与视觉辅助"),
      QStringLiteral("调节截图时选区外暗化浓度与高清取色放大镜"));
    auto* mLay = static_cast<QVBoxLayout*>(maskCard->layout());

    auto* opRow = new QHBoxLayout();
    auto* opLbl = new QLabel(QStringLiteral("遮罩暗化不透明度"), maskCard);
    opLbl->setProperty("rowTitle", true);
    m_opacitySlider = new QSlider(Qt::Horizontal, maskCard);
    m_opacitySlider->setRange(60, 185);
    m_opacityValueLabel = new QLabel(maskCard);
    m_opacityValueLabel->setProperty("monoBadge", true);
    m_opacityValueLabel->setFixedWidth(48);
    m_opacityValueLabel->setAlignment(Qt::AlignCenter);
    connect(m_opacitySlider, &QSlider::valueChanged, this, [this](int val) {
        m_opacityValueLabel->setText(
          QStringLiteral("%1%").arg(qRound(val * 100.0 / 255.0)));
        if (!m_loading) {
            ConfigHandler().setContrastOpacity(val);
        }
    });
    opRow->addWidget(opLbl);
    opRow->addSpacing(12);
    opRow->addWidget(m_opacitySlider, 1);
    opRow->addWidget(m_opacityValueLabel);
    mLay->addLayout(opRow);

    mLay->addWidget(makeSwitchRow(
      QStringLiteral("显示像素级高清放大镜"),
      QStringLiteral("悬停与拖拉选区时实时放大中心像素并支持 Shift/C/P 取色"),
      &m_magnifierCheck));
    mLay->addWidget(makeSwitchRow(
      QStringLiteral("双击选区直接复制并完成"),
      QStringLiteral("在选区内部双击左键立即写入剪贴板并结束截图"),
      &m_doubleClickCopyCheck));
    mLay->addWidget(makeSwitchRow(
      QStringLiteral("默认显示左下角 F1 快捷键提示卡"),
      QStringLiteral("熟悉快捷键后可关闭默认展示，随时按 F1 呼出"),
      &m_showHelpCheck));

    auto* undoRow = new QHBoxLayout();
    auto* undoLbl = new QLabel(QStringLiteral("最大撤销步数限制"), maskCard);
    undoLbl->setProperty("rowTitle", true);
    m_undoLimitSpin = new QSpinBox(maskCard);
    m_undoLimitSpin->setRange(20, 200);
    connect(m_undoLimitSpin,
            qOverload<int>(&QSpinBox::valueChanged),
            this,
            [this](int v) {
                if (!m_loading) {
                    ConfigHandler().setUndoLimit(v);
                }
            });
    undoRow->addWidget(undoLbl);
    undoRow->addStretch();
    undoRow->addWidget(m_undoLimitSpin);
    mLay->addLayout(undoRow);

    connect(m_magnifierCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_loading) {
            ConfigHandler().setShowMagnifier(on);
        }
    });
    connect(m_doubleClickCopyCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_loading) {
            ConfigHandler().setCopyOnDoubleClick(on);
        }
    });
    connect(m_showHelpCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_loading) {
            ConfigHandler().setShowHelp(on);
        }
    });

    layout->addWidget(maskCard);
    layout->addStretch();
    return page;
}

QWidget* ConfigWindow::buildAnnotationPage()
{
    auto* page = new QWidget();
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(18, 4, 20, 20);
    layout->setSpacing(14);

    auto* defCard = makeCard(
      QStringLiteral("DRAW // 05"),
      QStringLiteral("标注工具默认样式"),
      QStringLiteral("设置启动截图时默认采用的描边颜色、高亮边框色与画笔粗细"));
    auto* dLay = static_cast<QVBoxLayout*>(defCard->layout());

    auto* thickRow = new QHBoxLayout();
    auto* thLbl = new QLabel(QStringLiteral("默认线条粗细"), defCard);
    thLbl->setProperty("rowTitle", true);
    m_thicknessSlider = new QSlider(Qt::Horizontal, defCard);
    m_thicknessSlider->setRange(1, 24);
    m_thicknessValueLabel = new QLabel(defCard);
    m_thicknessValueLabel->setProperty("monoBadge", true);
    m_thicknessValueLabel->setFixedWidth(52);
    m_thicknessValueLabel->setAlignment(Qt::AlignCenter);
    connect(m_thicknessSlider, &QSlider::valueChanged, this, [this](int val) {
        m_thicknessValueLabel->setText(QStringLiteral("%1 px").arg(val));
        if (!m_loading) {
            ConfigHandler().setDrawThickness(val);
        }
    });
    thickRow->addWidget(thLbl);
    thickRow->addSpacing(12);
    thickRow->addWidget(m_thicknessSlider, 1);
    thickRow->addWidget(m_thicknessValueLabel);
    dLay->addLayout(thickRow);

    const QList<QColor> drawPresets = {
        QColor(0x00, 0xF0, 0xFF),
        QColor(0xF5, 0x3F, 0x3F),
        QColor(0xFF, 0x7D, 0x00),
        QColor(0xFF, 0xC7, 0x00),
        QColor(0x00, 0xE6, 0x76),
        QColor(0xB0, 0x26, 0xFF),
        QColor(0x18, 0x1A, 0x1E),
        QColor(0xFF, 0xFF, 0xFF),
    };

    auto* drawRow = new QHBoxLayout();
    auto* drLbl = new QLabel(QStringLiteral("默认标注主色"), defCard);
    drLbl->setProperty("rowTitle", true);
    drawRow->addWidget(drLbl);
    drawRow->addStretch();
    for (const QColor& c : drawPresets) {
        auto* sw = new QPushButton(defCard);
        sw->setFixedSize(22, 22);
        sw->setCursor(Qt::PointingHandCursor);
        connect(sw, &QPushButton::clicked, this, [this, c]() {
            m_currentDrawColor = c;
            ConfigHandler().setDrawColor(c);
            updateColorSwatchStyles();
        });
        drawRow->addWidget(sw);
        m_drawSwatches.append({ c, sw });
    }
    m_customDrawColorBtn =
      new QPushButton(QStringLiteral("自选..."), defCard);
    m_customDrawColorBtn->setProperty("chipBtn", true);
    connect(m_customDrawColorBtn, &QPushButton::clicked, this, [this]() {
        const QColor chosen = QColorDialog::getColor(
          m_currentDrawColor, this, QStringLiteral("选择默认标注颜色"));
        if (chosen.isValid()) {
            m_currentDrawColor = chosen;
            ConfigHandler().setDrawColor(chosen);
            updateColorSwatchStyles();
        }
    });
    drawRow->addWidget(m_customDrawColorBtn);
    dLay->addLayout(drawRow);

    const QList<QColor> uiPresets = {
        QColor(0x00, 0xF0, 0xFF),
        QColor(0x0A, 0x84, 0xFF),
        QColor(0xB0, 0x26, 0xFF),
        QColor(0x00, 0xE6, 0x76),
        QColor(0xFF, 0x2A, 0x85),
    };
    auto* uiRow = new QHBoxLayout();
    auto* uiLbl = new QLabel(QStringLiteral("选区高亮边框色"), defCard);
    uiLbl->setProperty("rowTitle", true);
    uiRow->addWidget(uiLbl);
    uiRow->addStretch();
    for (const QColor& c : uiPresets) {
        auto* sw = new QPushButton(defCard);
        sw->setFixedSize(22, 22);
        sw->setCursor(Qt::PointingHandCursor);
        connect(sw, &QPushButton::clicked, this, [this, c]() {
            m_currentUiColor = c;
            ConfigHandler().setUiColor(c);
            updateColorSwatchStyles();
        });
        uiRow->addWidget(sw);
        m_uiSwatches.append({ c, sw });
    }
    dLay->addLayout(uiRow);

    layout->addWidget(defCard);
    layout->addStretch();
    return page;
}

QWidget* ConfigWindow::buildPinPage()
{
    auto* page = new QWidget();
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(18, 4, 20, 20);
    layout->setSpacing(14);

    auto* pinCard = makeCard(
      QStringLiteral("PIN // 06"),
      QStringLiteral("屏幕贴图行为"),
      QStringLiteral("Ctrl+T 可原地钉住当前截图；Ctrl+2 可将剪贴板图像/文本/色值/文件贴出"));
    auto* pLay = static_cast<QVBoxLayout*>(pinCard->layout());
    pLay->addWidget(makeSwitchRow(
      QStringLiteral("贴图滚轮缩放启用平滑抗锯齿"),
      QStringLiteral("关闭后可查看锐利 1:1 像素锯齿，适合像素级对齐查错"),
      &m_pinAntialiasCheck));
    connect(m_pinAntialiasCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_loading) {
            ConfigHandler().setAntialiasingPinZoom(on);
        }
    });
    pLay->addWidget(makeSwitchRow(
      QStringLiteral("双击图片贴图快速关闭"),
      QStringLiteral("开启后在贴图窗口上双击左键立即关闭贴图"),
      &m_pinDoubleClickCheck));
    connect(m_pinDoubleClickCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_loading) {
            PinWidget::setDoubleClickCloseEnabled(on);
        }
    });

    auto* actRow = new QHBoxLayout();
    auto* restoreBtn =
      new QPushButton(QStringLiteral("取消所有贴图鼠标穿透"), pinCard);
    restoreBtn->setProperty("actionPill", true);
    restoreBtn->setFixedHeight(32);
    connect(restoreBtn, &QPushButton::clicked, this, []() {
        if (FlameshotDaemon::instance()) {
            FlameshotDaemon::instance()->disableAllPinClickThrough();
        }
    });

    auto* closeAllBtn = new QPushButton(QStringLiteral("关闭所有贴图"), pinCard);
    closeAllBtn->setProperty("actionPill", true);
    closeAllBtn->setFixedHeight(32);
    connect(closeAllBtn, &QPushButton::clicked, this, []() {
        if (FlameshotDaemon::instance()) {
            FlameshotDaemon::instance()->closeAllPins();
        }
    });
    actRow->addWidget(restoreBtn);
    actRow->addWidget(closeAllBtn);
    actRow->addStretch();
    pLay->addLayout(actRow);

    layout->addWidget(pinCard);
    layout->addStretch();
    return page;
}

QWidget* ConfigWindow::buildOcrPage()
{
    auto* page = new QWidget();
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(18, 4, 20, 20);
    layout->setSpacing(14);

    auto* ocrCard = makeCard(
      QStringLiteral("OCR // 07"),
      QStringLiteral("离线文字识别引擎 (RapidOCR)"),
      QStringLiteral("本地 PP-OCRv4 ONNX 模型推理，断网可用，数据绝不离开本机"));
    auto* oLay = static_cast<QVBoxLayout*>(ocrCard->layout());

    RapidOcrEngine probe;
    const bool ready = probe.isEngineAvailable();

    auto* stRow = new QHBoxLayout();
    auto* stLbl = new QLabel(QStringLiteral("引擎状态"), ocrCard);
    stLbl->setProperty("rowTitle", true);
    m_ocrStatusBadge = new QLabel(
      ready ? QStringLiteral("● ONLINE · READY") : QStringLiteral("✕ OFFLINE · MISSING"),
      ocrCard);
    m_ocrStatusBadge->setStyleSheet(
      QStringLiteral("font-family: 'Consolas'; font-weight: 700; color: %1;")
        .arg(ready ? QStringLiteral("#00E676") : QStringLiteral("#FF3B5C")));
    stRow->addWidget(stLbl);
    stRow->addStretch();
    stRow->addWidget(m_ocrStatusBadge);
    oLay->addLayout(stRow);

    m_ocrPathEdit = new QLineEdit(probe.engineExecutablePath(), ocrCard);
    m_ocrPathEdit->setReadOnly(true);
    oLay->addWidget(m_ocrPathEdit);

    auto* langRow = new QHBoxLayout();
    auto* langLbl = new QLabel(QStringLiteral("默认识别语言"), ocrCard);
    langLbl->setProperty("rowTitle", true);
    m_ocrLangCombo = new QComboBox(ocrCard);
    for (const auto& prof : probe.availableProfiles()) {
        m_ocrLangCombo->addItem(prof.name);
    }
    LiquidGlass::styleComboBox(m_ocrLangCombo);
    connect(m_ocrLangCombo,
            &QComboBox::currentTextChanged,
            this,
            [this](const QString& lang) {
                if (!m_loading && !lang.isEmpty()) {
                    QSettings s(ocrSettingsPath(), QSettings::IniFormat);
                    s.beginGroup(QStringLiteral("OCR"));
                    s.setValue(QStringLiteral("language"), lang);
                    s.endGroup();
                }
            });
    langRow->addWidget(langLbl);
    langRow->addStretch();
    langRow->addWidget(m_ocrLangCombo);
    oLay->addLayout(langRow);

    auto* layRow = new QHBoxLayout();
    auto* layLbl = new QLabel(QStringLiteral("默认排版策略"), ocrCard);
    layLbl->setProperty("rowTitle", true);
    m_ocrLayoutCombo = new QComboBox(ocrCard);
    m_ocrLayoutCombo->addItems({ QStringLiteral("保留原有换行"),
                                 QStringLiteral("智能合并段落"),
                                 QStringLiteral("去除多余空格") });
    LiquidGlass::styleComboBox(m_ocrLayoutCombo);
    connect(m_ocrLayoutCombo,
            qOverload<int>(&QComboBox::currentIndexChanged),
            this,
            [this](int idx) {
                if (!m_loading && idx >= 0) {
                    QSettings s(ocrSettingsPath(), QSettings::IniFormat);
                    s.beginGroup(QStringLiteral("OCR"));
                    s.setValue(QStringLiteral("layoutMode"), idx);
                    s.endGroup();
                }
            });
    layRow->addWidget(layLbl);
    layRow->addStretch();
    layRow->addWidget(m_ocrLayoutCombo);
    oLay->addLayout(layRow);

    oLay->addWidget(makeSwitchRow(
      QStringLiteral("静默识别并直接复制（不弹窗）"),
      QStringLiteral("开启后按 Shift+C 提取文本将直接写入剪贴板并发送桌面通知"),
      &m_ocrDirectCopyCheck));
    connect(m_ocrDirectCopyCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_loading) {
            FlameshotDaemon::setOcrDirectCopy(on);
        }
    });

    layout->addWidget(ocrCard);
    layout->addStretch();
    return page;
}

QWidget* ConfigWindow::buildLanSharePage()
{
    auto* page = new QWidget();
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(18, 4, 20, 20);
    layout->setSpacing(14);

    auto* mainCard = makeCard(
      QStringLiteral("LAN // 06"),
      QStringLiteral("局域网跨电脑互传（图片 / 文字）"),
      QStringLiteral("仅同一局域网直连、零外网服务器、绝不监听日常剪贴板；支持 AES-256-GCM 端到端加密"));
    auto* mLay = static_cast<QVBoxLayout*>(mainCard->layout());

    auto* stRow = new QHBoxLayout();
    auto* stLbl = new QLabel(QStringLiteral("本机接收服务状态"), mainCard);
    stLbl->setProperty("rowTitle", true);
    m_lanStatusBadge = new QLabel(mainCard);
    m_lanStatusBadge->setProperty("monoBadge", true);
    stRow->addWidget(stLbl);
    stRow->addStretch();
    stRow->addWidget(m_lanStatusBadge);
    mLay->addLayout(stRow);

    mLay->addWidget(makeSwitchRow(
      QStringLiteral("启用局域网接收服务"),
      QStringLiteral("开启后同局域网设备可发现本机并发送图片或文字（被动监听，无后台轮询）"),
      &m_lanEnableCheck));
    connect(m_lanEnableCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (m_loading) {
            return;
        }
        LanShareConfig::setEnabled(on);
        if (FlameshotDaemon::instance()) {
            FlameshotDaemon::instance()->ensureLanShareService()->reloadConfig();
        }
        refreshLanShareStatusAndPeers();
    });

    auto* nameRow = new QHBoxLayout();
    auto* nameLbl = new QLabel(QStringLiteral("本机设备昵称"), mainCard);
    nameLbl->setProperty("rowTitle", true);
    m_lanDeviceNameEdit = new QLineEdit(mainCard);
    m_lanDeviceNameEdit->setPlaceholderText(QStringLiteral("输入便于同伴识别的名称"));
    m_lanDeviceNameEdit->setFixedWidth(210);
    auto* saveNameBtn = new QPushButton(QStringLiteral("保存"), mainCard);
    saveNameBtn->setProperty("chipBtn", true);
    saveNameBtn->setFixedHeight(30);
    saveNameBtn->setCursor(Qt::PointingHandCursor);
    connect(saveNameBtn, &QPushButton::clicked, this, [this]() {
        LanShareConfig::setDeviceName(m_lanDeviceNameEdit->text());
        m_lanDeviceNameEdit->setText(LanShareConfig::deviceName());
        GlassToast::showMessage(QStringLiteral("设备昵称已更新"));
    });
    nameRow->addWidget(nameLbl);
    nameRow->addStretch();
    nameRow->addWidget(m_lanDeviceNameEdit);
    nameRow->addWidget(saveNameBtn);
    mLay->addLayout(nameRow);

    auto* polRow = new QHBoxLayout();
    auto* polLbl = new QLabel(QStringLiteral("安全接收策略"), mainCard);
    polLbl->setProperty("rowTitle", true);
    m_lanPolicyCombo = new QComboBox(mainCard);
    m_lanPolicyCombo->addItems({
      QStringLiteral("陌生设备首次弹窗确认（推荐）"),
      QStringLiteral("仅允许已信任或同口令设备"),
      QStringLiteral("自动接收所有局域网设备"),
    });
    LiquidGlass::styleComboBox(m_lanPolicyCombo);
    connect(m_lanPolicyCombo,
            qOverload<int>(&QComboBox::currentIndexChanged),
            this,
            [this](int idx) {
                if (!m_loading && idx >= 0) {
                    LanShareConfig::setReceivePolicy(
                      static_cast<LanShareConfig::ReceivePolicy>(idx));
                }
            });
    polRow->addWidget(polLbl);
    polRow->addStretch();
    polRow->addWidget(m_lanPolicyCombo);
    mLay->addLayout(polRow);

    auto* passRow = new QHBoxLayout();
    auto* passLbl = new QLabel(QStringLiteral("团队共享加密口令（可选）"), mainCard);
    passLbl->setProperty("rowTitle", true);
    m_lanPassphraseEdit = new QLineEdit(mainCard);
    m_lanPassphraseEdit->setEchoMode(QLineEdit::Password);
    m_lanPassphraseEdit->setPlaceholderText(QStringLiteral("留空则按单设备信任加密"));
    m_lanPassphraseEdit->setFixedWidth(180);
    auto* eyeBtn = new QPushButton(QStringLiteral("显隐"), mainCard);
    eyeBtn->setProperty("chipBtn", true);
    eyeBtn->setFixedHeight(30);
    eyeBtn->setCursor(Qt::PointingHandCursor);
    connect(eyeBtn, &QPushButton::clicked, this, [this]() {
        const bool hidden =
          m_lanPassphraseEdit->echoMode() == QLineEdit::Password;
        m_lanPassphraseEdit->setEchoMode(
          hidden ? QLineEdit::Normal : QLineEdit::Password);
    });
    auto* savePassBtn = new QPushButton(QStringLiteral("应用"), mainCard);
    savePassBtn->setProperty("chipBtn", true);
    savePassBtn->setFixedHeight(30);
    savePassBtn->setCursor(Qt::PointingHandCursor);
    connect(savePassBtn, &QPushButton::clicked, this, [this]() {
        LanShareConfig::setRoomPassphrase(m_lanPassphraseEdit->text());
        GlassToast::showMessage(
          m_lanPassphraseEdit->text().isEmpty()
            ? QStringLiteral("已关闭共享口令加密")
            : QStringLiteral("已启用共享口令 AES-256-GCM 加密"));
        refreshLanShareStatusAndPeers();
    });
    passRow->addWidget(passLbl);
    passRow->addStretch();
    passRow->addWidget(m_lanPassphraseEdit);
    passRow->addWidget(eyeBtn);
    passRow->addWidget(savePassBtn);
    mLay->addLayout(passRow);

    auto* fwTip = new QLabel(
      QStringLiteral("提示：首次在局域网接收时若弹出 Windows 防火墙，请允许「专用网络」访问。"),
      mainCard);
    fwTip->setProperty("rowDesc", true);
    fwTip->setWordWrap(true);
    mLay->addWidget(fwTip);
    layout->addWidget(mainCard);

    auto* trustCard = makeCard(
      QStringLiteral("TRUST // 07"),
      QStringLiteral("已信任设备管理"),
      QStringLiteral("已信任设备之间自动使用独立 256-bit 密钥加密传输，收到内容直接写入剪贴板"));
    auto* tLay = static_cast<QVBoxLayout*>(trustCard->layout());

    m_lanTrustedList = new QListWidget(trustCard);
    m_lanTrustedList->setFixedHeight(136);
    m_lanTrustedList->setStyleSheet(
      QStringLiteral("QListWidget { background: rgba(255,255,255,180); "
                     "border: 1px solid rgba(15,45,95,30); border-radius: 8px; padding: 4px; }"
                     "QListWidget::item { padding: 6px 8px; border-radius: 6px; }"));
    tLay->addWidget(m_lanTrustedList);

    m_lanTrustedEmptyLabel = new QLabel(
      QStringLiteral("暂无已信任设备（收到陌生设备传输时点击「始终信任并接收」即可自动添加）"),
      trustCard);
    m_lanTrustedEmptyLabel->setProperty("rowDesc", true);
    m_lanTrustedEmptyLabel->setWordWrap(true);
    tLay->addWidget(m_lanTrustedEmptyLabel);

    auto* tBtnRow = new QHBoxLayout();
    auto* removeTrustedBtn = new QPushButton(QStringLiteral("移除选中设备"), trustCard);
    removeTrustedBtn->setProperty("chipBtn", true);
    removeTrustedBtn->setFixedHeight(30);
    connect(removeTrustedBtn, &QPushButton::clicked, this, [this]() {
        auto* item = m_lanTrustedList ? m_lanTrustedList->currentItem() : nullptr;
        if (!item) {
            return;
        }
        const QString devId = item->data(Qt::UserRole).toString();
        LanShareConfig::removeTrustedPeer(devId);
        refreshLanShareStatusAndPeers();
    });

    auto* clearTrustedBtn = new QPushButton(QStringLiteral("清空全部信任"), trustCard);
    clearTrustedBtn->setProperty("dangerPill", true);
    clearTrustedBtn->setFixedHeight(30);
    connect(clearTrustedBtn, &QPushButton::clicked, this, [this]() {
        LanShareConfig::clearTrustedPeers();
        refreshLanShareStatusAndPeers();
    });
    tBtnRow->addWidget(removeTrustedBtn);
    tBtnRow->addWidget(clearTrustedBtn);
    tBtnRow->addStretch();
    tLay->addLayout(tBtnRow);

    layout->addWidget(trustCard);
    layout->addStretch();
    return page;
}

QWidget* ConfigWindow::buildAboutPage()
{
    auto* page = new QWidget();
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(18, 4, 20, 20);
    layout->setSpacing(14);

    // 1. Custom Global Hotkey card
    auto* hotkeyCard = makeCard(
      QStringLiteral("HOTKEY // 07"),
      QStringLiteral("自定义全局系统热键"),
      QStringLiteral("点击下方按键框按下新组合键后点击「应用热键」即可实时生效（清空即禁用该热键）"));
    auto* hLay = static_cast<QVBoxLayout*>(hotkeyCard->layout());

    auto makeGlobalKeyRow = [&](const QString& labelText, QKeySequenceEdit** outEdit) {
        auto* row = new QHBoxLayout();
        auto* lbl = new QLabel(labelText, hotkeyCard);
        lbl->setProperty("rowTitle", true);
        lbl->setFixedWidth(150);
        auto* edit = new QKeySequenceEdit(hotkeyCard);
        edit->setMaximumSequenceLength(1);
        edit->setClearButtonEnabled(true);
        edit->setFixedHeight(32);
        *outEdit = edit;
        row->addWidget(lbl);
        row->addWidget(edit, 1);
        hLay->addLayout(row);
    };
    makeGlobalKeyRow(QStringLiteral("全局截图快捷键"), &m_captureHotkeyEdit);
    makeGlobalKeyRow(QStringLiteral("剪贴板贴图快捷键"), &m_pinHotkeyEdit);
    makeGlobalKeyRow(QStringLiteral("跨电脑快传快捷键"), &m_lanSendHotkeyEdit);

    connect(m_captureHotkeyEdit,
            &QKeySequenceEdit::keySequenceChanged,
            this,
            [this]() {
                if (!m_loading) {
                    updateGlobalHotkeyDirtyState(true);
                }
            });
    connect(m_pinHotkeyEdit,
            &QKeySequenceEdit::keySequenceChanged,
            this,
            [this]() {
                if (!m_loading) {
                    updateGlobalHotkeyDirtyState(true);
                }
            });
    connect(m_lanSendHotkeyEdit,
            &QKeySequenceEdit::keySequenceChanged,
            this,
            [this]() {
                if (!m_loading) {
                    updateGlobalHotkeyDirtyState(true);
                }
            });

    hLay->addWidget(makeSwitchRow(
      QStringLiteral("启用 PrintScreen 键快速截图"),
      QStringLiteral("开启后按下键盘 PrtSc / PrintScreen 键可直接唤醒区域截图"),
      &m_printScreenCheck));
    connect(m_printScreenCheck, &QCheckBox::toggled, this, [this](bool) {
        if (!m_loading) {
            applyCustomHotkeys();
        }
    });

    auto* hkBtnRow = new QHBoxLayout();
    m_applyHotkeyBtn = new QPushButton(QStringLiteral("应用热键"), hotkeyCard);
    m_applyHotkeyBtn->setProperty("actionPill", true);
    m_applyHotkeyBtn->setProperty("dirty", false);
    m_applyHotkeyBtn->setFixedHeight(32);
    m_applyHotkeyBtn->setCursor(Qt::PointingHandCursor);
    connect(m_applyHotkeyBtn, &QPushButton::clicked, this, &ConfigWindow::applyCustomHotkeys);

    auto* resetHkBtn = new QPushButton(QStringLiteral("恢复默认 (Ctrl+1/2/3)"), hotkeyCard);
    resetHkBtn->setProperty("chipBtn", true);
    resetHkBtn->setFixedHeight(32);
    resetHkBtn->setCursor(Qt::PointingHandCursor);
    connect(resetHkBtn, &QPushButton::clicked, this, [this]() {
        m_captureHotkeyEdit->setKeySequence(QKeySequence(QStringLiteral("Ctrl+1")));
        m_pinHotkeyEdit->setKeySequence(QKeySequence(QStringLiteral("Ctrl+2")));
        m_lanSendHotkeyEdit->setKeySequence(QKeySequence(QStringLiteral("Ctrl+3")));
        m_printScreenCheck->setChecked(true);
        applyCustomHotkeys();
    });

    m_hotkeyStatusLabel = new QLabel(QStringLiteral("● 全局热键就绪"), hotkeyCard);
    m_hotkeyStatusLabel->setProperty("rowDesc", true);

    hkBtnRow->addWidget(m_applyHotkeyBtn);
    hkBtnRow->addWidget(resetHkBtn);
    hkBtnRow->addSpacing(8);
    hkBtnRow->addWidget(m_hotkeyStatusLabel, 1);
    hLay->addLayout(hkBtnRow);

#ifdef Q_OS_WIN
    auto* sysIntDiv = new QFrame(hotkeyCard);
    sysIntDiv->setFrameShape(QFrame::HLine);
    sysIntDiv->setFixedHeight(1);
    sysIntDiv->setStyleSheet(QStringLiteral("background: rgba(140, 160, 200, 50);"));
    hLay->addSpacing(4);
    hLay->addWidget(sysIntDiv);

    hLay->addWidget(makeSwitchRow(
      QStringLiteral("解除 Windows 系统强占 PrintScreen 键"),
      QStringLiteral("关闭系统「使用 PrtSc 键打开屏幕截图」，避免按下 PrtSc 弹出系统截图工具（重登或重启后稳定生效）"),
      &m_disableWinSnippingCheck));
    connect(m_disableWinSnippingCheck,
            &QCheckBox::toggled,
            this,
            [this](bool checked) {
                if (m_loading) {
                    return;
                }
                if (WinIntegration::setPrintScreenSnippingDisabled(checked)) {
                    GlassToast::showMessage(
                      checked ? QStringLiteral("已写入注册表解除系统 PrtSc 占用")
                              : QStringLiteral("已恢复 Windows 默认 PrtSc 行为"));
                    if (m_winIntegrationStatusLabel) {
                        m_winIntegrationStatusLabel->setStyleSheet(
                          QStringLiteral("color: #00E59B; font-weight: 600;"));
                        m_winIntegrationStatusLabel->setText(
                          checked ? QStringLiteral("● 已解除系统 PrtSc 强占（若未生效请重新登录 Windows）")
                                  : QStringLiteral("● 已恢复 Windows 默认 PrtSc 设置"));
                    }
                } else {
                    m_loading = true;
                    m_disableWinSnippingCheck->setChecked(!checked);
                    m_loading = false;
                    QMessageBox::warning(
                      this,
                      QStringLiteral("AuraPin 系统集成"),
                      QStringLiteral("修改当前用户注册表失败，请检查系统权限或安全软件拦截。"));
                }
            });

    hLay->addWidget(makeSwitchRow(
      QStringLiteral("注册 AuraPin 为 Windows 默认截图应用 (ms-screenclip)"),
      QStringLiteral("将系统 ms-screenclip 协议指向 AuraPin（修改 HKLM 需要以管理员身份运行一次）"),
      &m_msScreenclipCheck));
    connect(m_msScreenclipCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_loading) {
            return;
        }
        QString errMsg;
        const bool ok = checked ? WinIntegration::registerMsScreenclip(&errMsg)
                                : WinIntegration::unregisterMsScreenclip(&errMsg);
        if (!ok) {
            m_loading = true;
            m_msScreenclipCheck->setChecked(!checked);
            m_loading = false;
            if (m_winIntegrationStatusLabel) {
                m_winIntegrationStatusLabel->setStyleSheet(
                  QStringLiteral("color: #FF5C8F; font-weight: 600;"));
                m_winIntegrationStatusLabel->setText(
                  QStringLiteral("⚠ 系统协议注册需要管理员权限"));
            }
            QMessageBox::information(
              this,
              QStringLiteral("AuraPin · 需要管理员权限"),
              errMsg.isEmpty()
                ? QStringLiteral("该操作需修改系统注册表 HKLM，请右键 AuraPin 选择「以管理员身份运行」一次后再勾选。")
                : errMsg);
        } else {
            GlassToast::showMessage(
              checked ? QStringLiteral("已注册 ms-screenclip 默认截图协议")
                      : QStringLiteral("已取消 ms-screenclip 系统协议关联"));
            if (m_winIntegrationStatusLabel) {
                m_winIntegrationStatusLabel->setStyleSheet(
                  QStringLiteral("color: #00E59B; font-weight: 600;"));
                m_winIntegrationStatusLabel->setText(
                  checked ? QStringLiteral("● 已注册为 Windows ms-screenclip 应用")
                          : QStringLiteral("● 已取消 ms-screenclip 关联"));
            }
        }
    });

    m_winIntegrationStatusLabel = new QLabel(
      WinIntegration::isRunningAsAdmin()
        ? QStringLiteral("● 当前以管理员身份运行，可直接注册/解除系统默认截图协议")
        : QStringLiteral("● PrtSc 占用解除即时可用；注册 ms-screenclip 协议需管理员身份运行一次"),
      hotkeyCard);
    m_winIntegrationStatusLabel->setProperty("rowDesc", true);
    m_winIntegrationStatusLabel->setWordWrap(true);
    hLay->addWidget(m_winIntegrationStatusLabel);
#endif

    layout->addWidget(hotkeyCard);

    // 2. Search bar + Reset All App Shortcuts bar
    auto* filterCard = makeCard(
      QStringLiteral("KEYMAP // 08"),
      QStringLiteral("软件内全量快捷键自定义"),
      QStringLiteral("点击任意按键框录入新快捷键（即录即存），支持清空禁用或单项/一键恢复默认"));
    auto* fLay = static_cast<QVBoxLayout*>(filterCard->layout());

    auto* filterRow = new QHBoxLayout();
    m_shortcutSearchEdit = new QLineEdit(filterCard);
    m_shortcutSearchEdit->setPlaceholderText(
      QStringLiteral("搜索功能名称、键位或内部 ID（如：OCR、长截图、箭头、Ctrl）..."));
    m_shortcutSearchEdit->setClearButtonEnabled(true);
    m_shortcutSearchEdit->setFixedHeight(32);
    connect(m_shortcutSearchEdit,
            &QLineEdit::textChanged,
            this,
            &ConfigWindow::filterShortcutRows);

    auto* resetAllBtn = new QPushButton(QStringLiteral("恢复全部默认快捷键"), filterCard);
    resetAllBtn->setProperty("dangerPill", true);
    resetAllBtn->setFixedHeight(32);
    resetAllBtn->setCursor(Qt::PointingHandCursor);
    connect(resetAllBtn, &QPushButton::clicked, this, &ConfigWindow::resetAllShortcuts);

    filterRow->addWidget(m_shortcutSearchEdit, 1);
    filterRow->addWidget(resetAllBtn);
    fLay->addLayout(filterRow);

    m_appShortcutStatusLabel = new QLabel(
      QStringLiteral("● 共支持全量自定义快捷键（同作用域内自动拦截重复冲突，Esc / Backspace 为保留键）"),
      filterCard);
    m_appShortcutStatusLabel->setProperty("rowDesc", true);
    m_appShortcutStatusLabel->setWordWrap(true);
    fLay->addWidget(m_appShortcutStatusLabel);
    layout->addWidget(filterCard);

    // 3. Categorized interactive shortcut editors
    m_shortcutGroups.clear();

    struct ScDef
    {
        QString key;
        QString label;
    };
    struct GroupDef
    {
        QString tag;
        QString title;
        QString desc;
        QVector<ScDef> items;
    };

    const QVector<GroupDef> groups = {
        {
          QStringLiteral("ACT // 核心"),
          QStringLiteral("截图核心与增强动作"),
          QStringLiteral("覆盖复制、保存、贴图、本地 OCR、长截图、录屏及标注历史控制"),
          {
            { QStringLiteral("TYPE_COPY"), QStringLiteral("复制截图到剪贴板") },
            { QStringLiteral("TYPE_SAVE"), QStringLiteral("保存截图到本地文件") },
            { QStringLiteral("TYPE_ACCEPT"), QStringLiteral("完成截图并退出") },
            { QStringLiteral("TYPE_PIN"), QStringLiteral("将当前选区贴图到屏幕") },
            { QStringLiteral("TYPE_OCR"), QStringLiteral("本地 OCR 文字识别") },
            { QStringLiteral("TYPE_LONG_CAPTURE"), QStringLiteral("启动滚动长截图") },
            { QStringLiteral("TYPE_RECORD_SCREEN"), QStringLiteral("启动区域录屏 / GIF") },
            { QStringLiteral("TYPE_BEAUTIFY"), QStringLiteral("打开截图美化导出面板") },
            { QStringLiteral("TYPE_LAN_SEND"), QStringLiteral("局域网发送到其他电脑") },
            { QStringLiteral("TYPE_AUTO_FIT"), QStringLiteral("选区任意位置自适应贴合内容") },
            { QStringLiteral("TYPE_CLEAR_ANNOTATIONS"), QStringLiteral("一键清除全部标注") },
            { QStringLiteral("TYPE_UNDO"), QStringLiteral("撤销上一步标注") },
            { QStringLiteral("TYPE_REDO"), QStringLiteral("重做下一步标注") },
            { QStringLiteral("TYPE_SELECT_ALL"), QStringLiteral("选区扩大至全屏") },
            { QStringLiteral("TYPE_OPEN_APP"), QStringLiteral("用外部应用打开截图") },
            { QStringLiteral("TYPE_CANCEL"), QStringLiteral("取消当前操作 / 重选") },
            { QStringLiteral("TYPE_EXIT"), QStringLiteral("退出截图界面") },
          },
        },
        {
          QStringLiteral("TOOL // 标注"),
          QStringLiteral("标注绘制与编辑工具"),
          QStringLiteral("用于选区锁定后的各类矢量绘制、模糊马赛克与文字标注"),
          {
            { QStringLiteral("TYPE_SELECTION"), QStringLiteral("矩形 / 形状工具") },
            { QStringLiteral("TYPE_RECTANGLE"), QStringLiteral("实心矩形填充工具") },
            { QStringLiteral("TYPE_CIRCLE"), QStringLiteral("椭圆 / 圆形工具") },
            { QStringLiteral("TYPE_PENCIL"), QStringLiteral("自由画笔工具") },
            { QStringLiteral("TYPE_ARROW"), QStringLiteral("箭头标注工具") },
            { QStringLiteral("TYPE_DRAWER"), QStringLiteral("直线绘制工具") },
            { QStringLiteral("TYPE_TEXT"), QStringLiteral("文字标注工具") },
            { QStringLiteral("TYPE_CIRCLECOUNT"), QStringLiteral("步骤序号标记工具") },
            { QStringLiteral("TYPE_PIXELATE"), QStringLiteral("马赛克 / 隐私模糊工具") },
            { QStringLiteral("TYPE_MARKER"), QStringLiteral("荧光高亮笔工具") },
            { QStringLiteral("TYPE_INVERT"), QStringLiteral("反色区域工具") },
            { QStringLiteral("TYPE_MOVESELECTION"), QStringLiteral("拖动整体选区工具") },
            { QStringLiteral("TYPE_DELETE_CURRENT_TOOL"), QStringLiteral("删除选中的单个标注") },
            { QStringLiteral("TYPE_COMMIT_CURRENT_TOOL"), QStringLiteral("提交并完成文字编辑") },
            { QStringLiteral("TYPE_SIZEINCREASE"), QStringLiteral("增大画笔/字体尺寸") },
            { QStringLiteral("TYPE_SIZEDECREASE"), QStringLiteral("减小画笔/字体尺寸") },
          },
        },
        {
          QStringLiteral("ASSIST // 辅助"),
          QStringLiteral("辅助视觉、微调与独立浮窗"),
          QStringLiteral("放大镜取色、光标采集、长截图/贴图独立浮窗与 1px 选区微调"),
          {
            { QStringLiteral("TYPE_TOGGLE_SHORTCUT_HELP"), QStringLiteral("显示 / 隐藏左下角快捷键卡") },
            { QStringLiteral("TYPE_TOGGLE_CURSOR"), QStringLiteral("显示 / 隐藏鼠标指针图像") },
            { QStringLiteral("TYPE_COPY_COLOR"), QStringLiteral("放大镜复制当前像素颜色") },
            { QStringLiteral("TYPE_TOGGLE_COORD_MODE"), QStringLiteral("放大镜切换全局 / 相对坐标") },
            { QStringLiteral("TYPE_GRAB_COLOR"), QStringLiteral("弹出独立取色吸管面板") },
            { QStringLiteral("TYPE_TOGGLE_PANEL"), QStringLiteral("显示 / 隐藏左侧属性工具面板") },
            { QStringLiteral("TYPE_LONG_AUTO_SCROLL"), QStringLiteral("长截图：切换自动滚轮滚动") },
            { QStringLiteral("TYPE_CLOSE_ACTIVE_PIN_WINDOW"), QStringLiteral("贴图浮窗：关闭当前激活贴图") },
            { QStringLiteral("TYPE_MOVE_UP"), QStringLiteral("选区向上移动 1px") },
            { QStringLiteral("TYPE_MOVE_DOWN"), QStringLiteral("选区向下移动 1px") },
            { QStringLiteral("TYPE_MOVE_LEFT"), QStringLiteral("选区向左移动 1px") },
            { QStringLiteral("TYPE_MOVE_RIGHT"), QStringLiteral("选区向右移动 1px") },
            { QStringLiteral("TYPE_RESIZE_UP"), QStringLiteral("选区底边向上缩放 1px") },
            { QStringLiteral("TYPE_RESIZE_DOWN"), QStringLiteral("选区底边向下缩放 1px") },
            { QStringLiteral("TYPE_RESIZE_LEFT"), QStringLiteral("选区右边向左缩放 1px") },
            { QStringLiteral("TYPE_RESIZE_RIGHT"), QStringLiteral("选区右边向右缩放 1px") },
            { QStringLiteral("TYPE_SYM_RESIZE_UP"), QStringLiteral("选区垂直对称增加高度 2px") },
            { QStringLiteral("TYPE_SYM_RESIZE_DOWN"), QStringLiteral("选区垂直对称减少高度 2px") },
            { QStringLiteral("TYPE_SYM_RESIZE_LEFT"), QStringLiteral("选区水平对称减少宽度 2px") },
            { QStringLiteral("TYPE_SYM_RESIZE_RIGHT"), QStringLiteral("选区水平对称增加宽度 2px") },
          },
        },
    };

    for (const auto& grp : groups) {
        auto* card = makeCard(grp.tag, grp.title, grp.desc);
        auto* gLay = static_cast<QVBoxLayout*>(card->layout());
        gLay->setSpacing(6);

        AppShortcutGroup scGroup;
        scGroup.card = card;

        for (const auto& item : grp.items) {
            auto* rowWidget = new QWidget(card);
            auto* rLay = new QHBoxLayout(rowWidget);
            rLay->setContentsMargins(0, 2, 0, 2);
            rLay->setSpacing(8);

            auto* lbl = new QLabel(item.label, rowWidget);
            lbl->setProperty("rowTitle", true);
            lbl->setMinimumWidth(190);

            auto* edit = new QKeySequenceEdit(rowWidget);
            edit->setMaximumSequenceLength(1);
            edit->setClearButtonEnabled(true);
            edit->setFixedHeight(30);
            edit->setMinimumWidth(170);

            auto* resetItemBtn = new QPushButton(QStringLiteral("重置"), rowWidget);
            resetItemBtn->setProperty("chipBtn", true);
            resetItemBtn->setFixedSize(48, 28);
            resetItemBtn->setCursor(Qt::PointingHandCursor);
            resetItemBtn->setToolTip(QStringLiteral("恢复此项默认快捷键"));

            connect(edit,
                    &QKeySequenceEdit::keySequenceChanged,
                    this,
                    [this, key = item.key, label = item.label, edit]() {
                        if (!m_loading && !m_applyingShortcut) {
                            onAppShortcutEdited(key, label, edit);
                        }
                    });
            connect(resetItemBtn,
                    &QPushButton::clicked,
                    this,
                    [this, key = item.key, label = item.label, edit]() {
                        ConfigHandler cfg;
                        const QString defSeq = cfg.defaultShortcut(key);
                        m_applyingShortcut = true;
                        edit->blockSignals(true);
                        edit->setKeySequence(
                          QKeySequence::fromString(defSeq, QKeySequence::PortableText));
                        edit->blockSignals(false);
                        m_applyingShortcut = false;
                        onAppShortcutEdited(key, label, edit);
                    });

            rLay->addWidget(lbl, 1);
            rLay->addWidget(edit);
            rLay->addWidget(resetItemBtn);
            gLay->addWidget(rowWidget);

            scGroup.rows.append({ item.key, item.label, rowWidget, edit });
        }

        m_shortcutGroups.append(scGroup);
        layout->addWidget(card);
    }

    auto* aboutCard = makeCard(
      QStringLiteral("CORE // 09"),
      QStringLiteral("配置管理与隐私声明"),
      QStringLiteral("纯净轻量、无广告、无后台遥测；截图、OCR 与局域网快传均在本地或内网完成。"));
    auto* aLay = static_cast<QVBoxLayout*>(aboutCard->layout());

    m_configPathLabel = new QLabel(aboutCard);
    m_configPathLabel->setProperty("rowDesc", true);
    m_configPathLabel->setWordWrap(true);
    aLay->addWidget(m_configPathLabel);

    auto* memRow = new QHBoxLayout();
    m_memoryStatusLabel = new QLabel(aboutCard);
    m_memoryStatusLabel->setProperty("rowDesc", true);
    auto* trimMemBtn =
      new QPushButton(QStringLiteral("立即清理空闲内存"), aboutCard);
    trimMemBtn->setProperty("chipBtn", true);
    trimMemBtn->setFixedHeight(28);
    trimMemBtn->setCursor(Qt::PointingHandCursor);
    connect(trimMemBtn, &QPushButton::clicked, this, [this]() {
        const double beforeMB = MemoryTrimmer::currentWorkingSetMB();
        if (FlameshotDaemon::instance()) {
            FlameshotDaemon::instance()->trimMemoryNow();
        } else {
            MemoryTrimmer::trimProcessMemory(true);
        }
        const double afterMB = MemoryTrimmer::currentWorkingSetMB();
        refreshMemoryStatusLabel();
        GlassToast::showMessage(
          QStringLiteral("已释放空闲内存：%1 MB → %2 MB")
            .arg(beforeMB, 0, 'f', 1)
            .arg(afterMB, 0, 'f', 1));
    });
    memRow->addWidget(m_memoryStatusLabel, 1);
    memRow->addWidget(trimMemBtn);
    aLay->addLayout(memRow);

    auto* btnRow = new QHBoxLayout();
    auto* openDirBtn = new QPushButton(QStringLiteral("打开配置目录"), aboutCard);
    openDirBtn->setProperty("actionPill", true);
    openDirBtn->setFixedHeight(32);
    connect(openDirBtn, &QPushButton::clicked, this, []() {
        const QFileInfo fi(ConfigHandler().configFilePath());
        QDesktopServices::openUrl(QUrl::fromLocalFile(fi.absolutePath()));
    });

    auto* resetBtn = new QPushButton(QStringLiteral("恢复默认配置"), aboutCard);
    resetBtn->setProperty("dangerPill", true);
    resetBtn->setFixedHeight(32);
    connect(resetBtn, &QPushButton::clicked, this, [this]() {
        if (QMessageBox::question(
              this,
              QStringLiteral("确认恢复默认"),
              QStringLiteral("确定将所有常规配置与全部快捷键重置为默认值吗？")) ==
            QMessageBox::Yes) {
            ConfigHandler().setDefaultSettings();
            resetAllShortcuts();
        }
    });

    auto* copyDiagBtn = new QPushButton(QStringLiteral("复制版本信息"), aboutCard);
    copyDiagBtn->setProperty("chipBtn", true);
    copyDiagBtn->setFixedHeight(32);
    connect(copyDiagBtn, &QPushButton::clicked, this, []() {
        const QString diag =
          QStringLiteral("AuraPin %1 (%2) | Qt %3 | %4")
            .arg(QStringLiteral(APP_VERSION),
                 QStringLiteral(FLAMESHOT_GIT_HASH),
                 QString::fromLatin1(qVersion()),
                 QSysInfo::prettyProductName());
        QApplication::clipboard()->setText(diag);
        GlassToast::showMessage(QStringLiteral("已复制版本与环境信息"));
    });

    auto* verLbl = new QLabel(
      QStringLiteral("AuraPin %1 (%2) · QT %3")
        .arg(QStringLiteral(APP_VERSION),
             QStringLiteral(FLAMESHOT_GIT_HASH),
             QString::fromLatin1(qVersion())),
      aboutCard);
    verLbl->setProperty("rowDesc", true);

    btnRow->addWidget(openDirBtn);
    btnRow->addWidget(resetBtn);
    btnRow->addWidget(copyDiagBtn);
    btnRow->addStretch();
    btnRow->addWidget(verLbl);
    aLay->addLayout(btnRow);

    layout->addWidget(aboutCard);
    layout->addStretch();
    return page;
}

void ConfigWindow::selectNavIndex(int index)
{
    m_activeNav = qBound(0, index, m_stack->count() - 1);
    m_stack->setCurrentIndex(m_activeNav);
    if (m_activeNav < m_pageScrolls.size() && m_pageScrolls.at(m_activeNav)) {
        QScrollArea* sa = m_pageScrolls.at(m_activeNav);
        if (sa->verticalScrollBar()) {
            sa->verticalScrollBar()->setValue(0);
        }
        if (sa->widget()) {
            sa->widget()->update();
        }
    }
    for (int i = 0; i < m_navButtons.size(); ++i) {
        m_navButtons.at(i)->setChecked(i == m_activeNav);
        m_navButtons.at(i)->update();
    }
    if (m_activeNav == 5) {
        refreshLanShareStatusAndPeers();
    }
    if (m_activeNav == 6) {
        refreshMemoryStatusLabel();
    }
    if (m_telemetryLabel) {
        static const char* kTelemetry[7] = {
            "SYS.01 // APPEARANCE & STORAGE",
            "SYS.02 // CAPTURE & SMART SNAP",
            "SYS.03 // ANNOTATION DEFAULTS",
            "SYS.04 // PIN & DESKTOP DECK",
            "SYS.05 // LOCAL OFFLINE OCR",
            "SYS.06 // LAN CROSS-DEVICE DROP",
            "SYS.07 // KEYBINDS & SYSTEM CORE"
        };
        m_telemetryLabel->setText(QLatin1String(kTelemetry[m_activeNav]));
    }
}

void ConfigWindow::loadAllValues()
{
    m_loading = true;
    ConfigHandler cfg;

    const auto theme = LiquidGlass::currentThemeMode();

#ifdef Q_OS_WIN
    const QString capHk = GlobalShortcutFilter::loadCaptureHotkey();
    const QString pinHk = GlobalShortcutFilter::loadPinHotkey();
    const QString lanHk = GlobalShortcutFilter::loadLanSendHotkey();
    const bool prtScr = GlobalShortcutFilter::loadPrintScreenEnabled();
    const QKeySequence capSeq =
      QKeySequence::fromString(capHk, QKeySequence::PortableText);
    const QKeySequence pinSeq =
      QKeySequence::fromString(pinHk, QKeySequence::PortableText);
    const QKeySequence lanSeq =
      QKeySequence::fromString(lanHk, QKeySequence::PortableText);
    m_savedCaptureHotkey = capSeq.toString(QKeySequence::PortableText);
    m_savedPinHotkey = pinSeq.toString(QKeySequence::PortableText);
    m_savedLanSendHotkey = lanSeq.toString(QKeySequence::PortableText);
    if (m_captureHotkeyEdit) {
        m_captureHotkeyEdit->blockSignals(true);
        m_captureHotkeyEdit->setKeySequence(capSeq);
        m_captureHotkeyEdit->blockSignals(false);
    }
    if (m_pinHotkeyEdit) {
        m_pinHotkeyEdit->blockSignals(true);
        m_pinHotkeyEdit->setKeySequence(pinSeq);
        m_pinHotkeyEdit->blockSignals(false);
    }
    if (m_lanSendHotkeyEdit) {
        m_lanSendHotkeyEdit->blockSignals(true);
        m_lanSendHotkeyEdit->setKeySequence(lanSeq);
        m_lanSendHotkeyEdit->blockSignals(false);
    }
    if (m_printScreenCheck) {
        m_printScreenCheck->setChecked(prtScr);
    }
    if (m_disableWinSnippingCheck) {
        m_disableWinSnippingCheck->setChecked(
          WinIntegration::isPrintScreenSnippingDisabled());
    }
    if (m_msScreenclipCheck) {
        m_msScreenclipCheck->setChecked(
          WinIntegration::isMsScreenclipRegistered());
    }
    updateGlobalHotkeyDirtyState(false);
#endif

    for (const auto& grp : m_shortcutGroups) {
        for (const auto& row : grp.rows) {
            if (!row.edit) {
                continue;
            }
            const QString hk = cfg.shortcut(row.key);
            row.edit->blockSignals(true);
            row.edit->setKeySequence(
              hk.isEmpty() ? QKeySequence()
                           : QKeySequence::fromString(hk, QKeySequence::PortableText));
            row.edit->blockSignals(false);
        }
    }

    m_startupCheck->setChecked(cfg.startupLaunch());
    m_keepTrayCheck->setChecked(!cfg.autoCloseIdleDaemon());
    m_desktopNotifyCheck->setChecked(cfg.showDesktopNotification());
    m_toastCheck->setChecked(GlassToast::isEnabled());

    m_savePathEdit->setText(QDir::toNativeSeparators(cfg.savePath()));
    m_fixedPathCheck->setChecked(cfg.savePathFixed());
    const int extIdx = m_extCombo->findText(cfg.saveAsFileExtension().toLower());
    if (extIdx >= 0) {
        m_extCombo->setCurrentIndex(extIdx);
    }
    const QString pat = cfg.filenamePattern();
    m_patternEdit->setText(pat);
    m_patternPreviewLabel->setText(
      QStringLiteral("实时预览：%1").arg(FileNameHandler().parseFilename(pat)));

    m_opacitySlider->setValue(cfg.contrastOpacity());
    m_opacityValueLabel->setText(
      QStringLiteral("%1%").arg(qRound(cfg.contrastOpacity() * 100.0 / 255.0)));
    m_magnifierCheck->setChecked(cfg.showMagnifier());
    m_doubleClickCopyCheck->setChecked(cfg.copyOnDoubleClick());
    m_showHelpCheck->setChecked(cfg.showHelp());
    m_undoLimitSpin->setValue(cfg.undoLimit());

    m_thicknessSlider->setValue(cfg.drawThickness());
    m_thicknessValueLabel->setText(
      QStringLiteral("%1 px").arg(cfg.drawThickness()));
    m_currentDrawColor = cfg.drawColor();
    m_currentUiColor = cfg.uiColor();

    m_pinAntialiasCheck->setChecked(cfg.antialiasingPinZoom());
    m_pinDoubleClickCheck->setChecked(PinWidget::isDoubleClickCloseEnabled());

    QSettings ocrCfg(ocrSettingsPath(), QSettings::IniFormat);
    ocrCfg.beginGroup(QStringLiteral("OCR"));
    const QString savedLang =
      ocrCfg.value(QStringLiteral("language"), QStringLiteral("简体中文(V4)"))
        .toString();
    const int savedLayout = ocrCfg.value(QStringLiteral("layoutMode"), 0).toInt();
    const bool directCopy =
      ocrCfg.value(QStringLiteral("directCopy"), false).toBool();
    ocrCfg.endGroup();

    const int lIdx = m_ocrLangCombo->findText(savedLang);
    if (lIdx >= 0) {
        m_ocrLangCombo->setCurrentIndex(lIdx);
    }
    m_ocrLayoutCombo->setCurrentIndex(
      qBound(0, savedLayout, m_ocrLayoutCombo->count() - 1));
    m_ocrDirectCopyCheck->setChecked(directCopy);

    if (m_lanEnableCheck) {
        m_lanEnableCheck->setChecked(LanShareConfig::isEnabled());
    }
    if (m_lanDeviceNameEdit) {
        m_lanDeviceNameEdit->setText(LanShareConfig::deviceName());
    }
    if (m_lanPolicyCombo) {
        m_lanPolicyCombo->setCurrentIndex(
          static_cast<int>(LanShareConfig::receivePolicy()));
    }
    if (m_lanPassphraseEdit) {
        m_lanPassphraseEdit->setText(LanShareConfig::roomPassphrase());
    }
    refreshLanShareStatusAndPeers();

    m_configPathLabel->setText(
      QStringLiteral("配置文件：%1\n录屏引擎：%2")
        .arg(QDir::toNativeSeparators(cfg.configFilePath()),
             ScreenRecorder::engineDisplayName()));

    m_loading = false;
    if (m_appliedThemeId != static_cast<int>(theme)) {
        applyTheme();
    } else {
        updateColorSwatchStyles();
    }
    refreshMemoryStatusLabel();
}

void ConfigWindow::refreshLanShareStatusAndPeers()
{
    if (m_lanStatusBadge) {
        auto* svc = FlameshotDaemon::instance()
                      ? FlameshotDaemon::instance()->ensureLanShareService()
                      : nullptr;
        if (svc && svc->isRunning() && LanShareConfig::isEnabled()) {
            const QStringList ips = svc->localLanIps();
            const QString ip =
              ips.isEmpty() ? QStringLiteral("127.0.0.1") : ips.first();
            m_lanStatusBadge->setStyleSheet(
              QStringLiteral("color: #00B87A; font-weight: 700;"));
            m_lanStatusBadge->setText(
              QStringLiteral("● ONLINE · %1:%2").arg(ip).arg(svc->tcpListenPort()));
        } else {
            m_lanStatusBadge->setStyleSheet(
              QStringLiteral("color: #8898B0; font-weight: 600;"));
            m_lanStatusBadge->setText(QStringLiteral("● OFFLINE"));
        }
    }
    if (m_lanTrustedList && m_lanTrustedEmptyLabel) {
        m_lanTrustedList->clear();
        const auto peers = LanShareConfig::trustedPeers();
        m_lanTrustedList->setVisible(!peers.isEmpty());
        m_lanTrustedEmptyLabel->setVisible(peers.isEmpty());
        for (const auto& tp : peers) {
            auto* item = new QListWidgetItem(
              QStringLiteral("%1   (%2) · 256-bit 加密已绑定")
                .arg(tp.deviceName, tp.lastIp),
              m_lanTrustedList);
            item->setData(Qt::UserRole, tp.deviceId);
        }
    }
}

void ConfigWindow::refreshMemoryStatusLabel()
{
    if (!m_memoryStatusLabel) {
        return;
    }
    const double wsMB = MemoryTrimmer::currentWorkingSetMB();
    const bool ocrActive = FlameshotDaemon::instance() &&
                           FlameshotDaemon::instance()->isOcrEngineRunning();
    m_memoryStatusLabel->setText(
      QStringLiteral("当前物理内存：%1 MB · OCR 子进程：%2（60s 空闲自动休眠）")
        .arg(wsMB, 0, 'f', 1)
        .arg(ocrActive ? QStringLiteral("运行中") : QStringLiteral("休眠未加载")));
}

QString ConfigWindow::actionDisplayName(const QString& actionKey) const
{
    for (const auto& grp : m_shortcutGroups) {
        for (const auto& row : grp.rows) {
            if (row.key == actionKey) {
                return row.label;
            }
        }
    }
    return actionKey;
}

void ConfigWindow::onAppShortcutEdited(const QString& actionKey,
                                       const QString& actionLabel,
                                       QKeySequenceEdit* edit)
{
    if (!edit) {
        return;
    }
    ConfigHandler cfg;
    const QKeySequence ks = edit->keySequence();
    const QString seqStr = ks.isEmpty()
                             ? QString()
                             : ks.toString(QKeySequence::PortableText);

    const QString conflictKey = cfg.findShortcutConflict(actionKey, seqStr);
    if (!conflictKey.isEmpty()) {
        const QString prev = cfg.shortcut(actionKey);
        m_applyingShortcut = true;
        edit->blockSignals(true);
        edit->setKeySequence(
          prev.isEmpty() ? QKeySequence()
                         : QKeySequence::fromString(prev, QKeySequence::PortableText));
        edit->blockSignals(false);
        m_applyingShortcut = false;

        if (m_appShortcutStatusLabel) {
            m_appShortcutStatusLabel->setStyleSheet(
              QStringLiteral("color: #FF5C8F; font-weight: 600;"));
            m_appShortcutStatusLabel->setText(
              QStringLiteral("⚠ 快捷键 %1 与「%2」冲突，已保留原设置")
                .arg(ShortcutMatcher::displayLabel(seqStr),
                     actionDisplayName(conflictKey)));
        }
        return;
    }

    if (!cfg.setShortcut(actionKey, seqStr)) {
        const QString prev = cfg.shortcut(actionKey);
        m_applyingShortcut = true;
        edit->blockSignals(true);
        edit->setKeySequence(
          prev.isEmpty() ? QKeySequence()
                         : QKeySequence::fromString(prev, QKeySequence::PortableText));
        edit->blockSignals(false);
        m_applyingShortcut = false;

        if (m_appShortcutStatusLabel) {
            m_appShortcutStatusLabel->setStyleSheet(
              QStringLiteral("color: #FF5C8F; font-weight: 600;"));
            m_appShortcutStatusLabel->setText(
              QStringLiteral("⚠ 无法将「%1」设为 %2（Esc / Backspace 为保留键）")
                .arg(actionLabel, ShortcutMatcher::displayLabel(seqStr)));
        }
        return;
    }

    if (m_appShortcutStatusLabel) {
        m_appShortcutStatusLabel->setStyleSheet(
          QStringLiteral("color: #00E59B; font-weight: 600;"));
        m_appShortcutStatusLabel->setText(
          seqStr.isEmpty()
            ? QStringLiteral("✓ 已禁用「%1」的快捷键").arg(actionLabel)
            : QStringLiteral("✓ 已将「%1」快捷键更新为 %2")
                .arg(actionLabel, ShortcutMatcher::displayLabel(seqStr)));
    }
}

void ConfigWindow::filterShortcutRows(const QString& query)
{
    const QString q = query.trimmed().toLower();
    for (const auto& grp : m_shortcutGroups) {
        int visibleCount = 0;
        for (const auto& row : grp.rows) {
            if (!row.rowWidget) {
                continue;
            }
            bool match = q.isEmpty();
            if (!match) {
                const QString curKey =
                  row.edit
                    ? row.edit->keySequence().toString(QKeySequence::PortableText)
                    : QString();
                match = row.label.toLower().contains(q) ||
                        row.key.toLower().contains(q) ||
                        curKey.toLower().contains(q);
            }
            row.rowWidget->setVisible(match);
            if (match) {
                ++visibleCount;
            }
        }
        if (grp.card) {
            grp.card->setVisible(visibleCount > 0);
        }
    }
}

void ConfigWindow::resetAllShortcuts()
{
    ConfigHandler().resetAllShortcutsToDefault();
#ifdef Q_OS_WIN
    if (m_captureHotkeyEdit) {
        m_captureHotkeyEdit->setKeySequence(QKeySequence(QStringLiteral("Ctrl+1")));
    }
    if (m_pinHotkeyEdit) {
        m_pinHotkeyEdit->setKeySequence(QKeySequence(QStringLiteral("Ctrl+2")));
    }
    if (m_lanSendHotkeyEdit) {
        m_lanSendHotkeyEdit->setKeySequence(QKeySequence(QStringLiteral("Ctrl+3")));
    }
    if (m_printScreenCheck) {
        m_printScreenCheck->setChecked(true);
    }
    applyCustomHotkeys();
#endif
    loadAllValues();
    if (m_appShortcutStatusLabel) {
        m_appShortcutStatusLabel->setStyleSheet(
          QStringLiteral("color: #00E59B; font-weight: 600;"));
        m_appShortcutStatusLabel->setText(
          QStringLiteral("✓ 全部系统热键与软件快捷键已恢复为默认值"));
    }
}

void ConfigWindow::updateGlobalHotkeyDirtyState(bool updateStatusLabel)
{
    const QString curCap =
      m_captureHotkeyEdit
        ? m_captureHotkeyEdit->keySequence().toString(QKeySequence::PortableText)
        : m_savedCaptureHotkey;
    const QString curPin =
      m_pinHotkeyEdit
        ? m_pinHotkeyEdit->keySequence().toString(QKeySequence::PortableText)
        : m_savedPinHotkey;
    const QString curLan =
      m_lanSendHotkeyEdit
        ? m_lanSendHotkeyEdit->keySequence().toString(QKeySequence::PortableText)
        : m_savedLanSendHotkey;

    const bool capDirty = (curCap != m_savedCaptureHotkey);
    const bool pinDirty = (curPin != m_savedPinHotkey);
    const bool lanDirty = (curLan != m_savedLanSendHotkey);
    const bool anyDirty = capDirty || pinDirty || lanDirty;

    auto repolish = [](QWidget* w) {
        if (w && w->style()) {
            w->style()->unpolish(w);
            w->style()->polish(w);
            w->update();
        }
    };

    if (m_captureHotkeyEdit) {
        m_captureHotkeyEdit->setProperty("dirty", capDirty);
        repolish(m_captureHotkeyEdit);
    }
    if (m_pinHotkeyEdit) {
        m_pinHotkeyEdit->setProperty("dirty", pinDirty);
        repolish(m_pinHotkeyEdit);
    }
    if (m_lanSendHotkeyEdit) {
        m_lanSendHotkeyEdit->setProperty("dirty", lanDirty);
        repolish(m_lanSendHotkeyEdit);
    }
    if (m_applyHotkeyBtn) {
        m_applyHotkeyBtn->setProperty("dirty", anyDirty);
        m_applyHotkeyBtn->setText(
          anyDirty ? QStringLiteral("● 应用热键（待生效）")
                   : QStringLiteral("应用热键"));
        repolish(m_applyHotkeyBtn);
    }
    if (updateStatusLabel && m_hotkeyStatusLabel) {
        if (anyDirty) {
            m_hotkeyStatusLabel->setStyleSheet(
              QStringLiteral("color: #D96500; font-weight: 700;"));
            m_hotkeyStatusLabel->setText(
              QStringLiteral("● 热键已修改，请点击左侧「应用热键」生效"));
        } else {
            m_hotkeyStatusLabel->setStyleSheet(
              QStringLiteral("color: #00A870; font-weight: 600;"));
            m_hotkeyStatusLabel->setText(
              QStringLiteral("● 热键与当前生效配置一致"));
        }
    }
}

void ConfigWindow::applyCustomHotkeys()
{
#ifdef Q_OS_WIN
    const QString capStr =
      m_captureHotkeyEdit
        ? m_captureHotkeyEdit->keySequence().toString(QKeySequence::PortableText)
        : QStringLiteral("Ctrl+1");
    const QString pinStr =
      m_pinHotkeyEdit
        ? m_pinHotkeyEdit->keySequence().toString(QKeySequence::PortableText)
        : QStringLiteral("Ctrl+2");
    const QString lanStr =
      m_lanSendHotkeyEdit
        ? m_lanSendHotkeyEdit->keySequence().toString(QKeySequence::PortableText)
        : QStringLiteral("Ctrl+3");
    const bool prtScr =
      m_printScreenCheck ? m_printScreenCheck->isChecked() : true;

    GlobalShortcutFilter::saveHotkeys(capStr, pinStr, prtScr, lanStr);
    m_savedCaptureHotkey = capStr;
    m_savedPinHotkey = pinStr;
    m_savedLanSendHotkey = lanStr;
    updateGlobalHotkeyDirtyState(false);

    if (FlameshotDaemon::instance()) {
        const auto res = FlameshotDaemon::instance()->reloadGlobalHotkeys();
        if (m_hotkeyStatusLabel) {
            if (res.captureOk && res.pinOk && res.lanSendOk &&
                res.printScreenOk) {
                m_hotkeyStatusLabel->setStyleSheet(
                  QStringLiteral("color: #00E59B; font-weight: 600;"));
                m_hotkeyStatusLabel->setText(QStringLiteral("● 热键已保存并实时生效"));
            } else {
                m_hotkeyStatusLabel->setStyleSheet(
                  QStringLiteral("color: #FF5C8F; font-weight: 600;"));
                m_hotkeyStatusLabel->setText(res.errorMessage);
            }
        }
    } else if (m_hotkeyStatusLabel) {
        m_hotkeyStatusLabel->setText(QStringLiteral("● 配置已保存"));
    }
#endif
}

void ConfigWindow::updateColorSwatchStyles()
{
    const auto pal = LiquidGlass::currentPalette();
    const QString accent = pal.accent.name();
    const QString cardBorder = pal.cardBorder.name(QColor::HexArgb);
    for (const auto& pair : m_drawSwatches) {
        const bool sel = (pair.first == m_currentDrawColor);
        pair.second->setStyleSheet(
          QStringLiteral(
            "QPushButton { background: %1; border-radius: 11px; border: %2; }")
            .arg(pair.first.name(),
                 sel ? QStringLiteral("2.5px solid %1").arg(accent)
                     : QStringLiteral("1px solid %1").arg(cardBorder)));
    }
    for (const auto& pair : m_uiSwatches) {
        const bool sel = (pair.first == m_currentUiColor);
        pair.second->setStyleSheet(
          QStringLiteral(
            "QPushButton { background: %1; border-radius: 11px; border: %2; }")
            .arg(pair.first.name(),
                 sel ? QStringLiteral("2.5px solid %1").arg(accent)
                     : QStringLiteral("1px solid %1").arg(cardBorder)));
    }
}

void ConfigWindow::applyTheme()
{
    const auto mode = LiquidGlass::currentThemeMode();
    const auto pal = LiquidGlass::paletteForTheme(mode);
    if (isVisible()) {
        LiquidGlass::applyWin11Backdrop(this, pal.dark, true);
    }
    m_appliedThemeId = static_cast<int>(mode);

    const QString navBg =
      pal.isLiquid
        ? (pal.dark ? QStringLiteral("rgba(255, 255, 255, 14)")
                    : QStringLiteral("rgba(255, 255, 255, 118)"))
        : (pal.dark ? QStringLiteral("rgba(4, 8, 18, 105)")
                    : QStringLiteral("rgba(255, 255, 255, 92)"));
    const QString cardBorder = pal.cardBorder.name(QColor::HexArgb);
    const QString inputBg = QStringLiteral("rgba(255, 255, 255, 205)");
    const QString inputBorder = QStringLiteral("rgba(15, 45, 95, 36)");
    const QString divider = pal.divider.name(QColor::HexArgb);
    const QString text = pal.textPrimary.name();
    const QString muted = pal.textSecondary.name();
    const QString accent = pal.accent.name();
    const QString accentSec = pal.accentSecondary.name();
    const QString accentSoft = pal.accentSoft.name(QColor::HexArgb);
    const QString hoverBg = pal.hoverBg.name(QColor::HexArgb);
    const QString chipBg =
      pal.isLiquid
        ? (pal.dark ? QStringLiteral("rgba(255, 255, 255, 24)")
                    : QStringLiteral("rgba(255, 255, 255, 145)"))
        : (pal.dark ? QStringLiteral("rgba(0, 240, 255, 16)")
                    : QStringLiteral("rgba(0, 119, 255, 16)"));
    const QString trackOff =
      pal.dark ? QStringLiteral("rgba(255, 255, 255, 28)")
               : QStringLiteral("rgba(0, 50, 120, 32)");

    if (m_subTitleLabel) {
        m_subTitleLabel->setText(
          pal.isLiquid ? QStringLiteral("极光贴图 · 整体液态玻璃")
                       : QStringLiteral("极光贴图 · 赛博全息 HUD"));
    }

    setStyleSheet(
      QStringLiteral(
        "QFrame#GlassConfigShell { background: transparent; border: none; }"
        "QWidget#GlassNavPane { background: %1; }"
        "QFrame#GlassVerticalDivider { background: %2; }"
        "QLabel#NavTitle { color: %3; font-family: 'Microsoft YaHei UI'; "
        "font-size: 16px; font-weight: 700; }"
        "QLabel#NavSubtitle { color: %7; font-family: 'Consolas'; "
        "font-size: 10.5px; font-weight: 600; }"
        "QLabel#TelemetryTitle { color: %7; font-family: 'Consolas'; "
        "font-size: 11px; font-weight: 600; letter-spacing: 0.8px; }"
        "QLabel[cardTitle=\"true\"] { color: %3; font-family: 'Microsoft YaHei UI'; "
        "font-size: 14px; font-weight: 700; }"
        "QLabel[cardTag=\"true\"] { color: %7; font-family: 'Consolas'; "
        "font-size: 10.5px; font-weight: 700; background: %6; "
        "border: 1px solid %8; border-radius: 4px; padding: 1px 6px; }"
        "QLabel[cardDesc=\"true\"], QLabel[rowDesc=\"true\"] { color: %4; "
        "font-family: 'Microsoft YaHei UI'; font-size: 12px; }"
        "QLabel[rowTitle=\"true\"] { color: %3; font-family: 'Microsoft YaHei UI'; "
        "font-size: 13px; font-weight: 500; }"
        "QLabel[monoBadge=\"true\"] { color: %7; background: %6; "
        "border: 1px solid %8; border-radius: 5px; padding: 2px 5px; "
        "font-family: 'Consolas'; font-size: 11.5px; font-weight: 700; }"
        "QLabel[keyBadge=\"true\"] { color: %7; background: %6; "
        "border: 1px solid %8; border-radius: 5px; padding: 2px 8px; "
        "font-family: 'Consolas', 'Microsoft YaHei UI'; font-size: 12px; "
        "font-weight: 700; }"
        "QLineEdit, QSpinBox, QComboBox, QKeySequenceEdit { background: %10; color: %3; "
        "border: 1px solid rgba(15, 45, 95, 36); border-radius: 8px; padding: 5px 10px; "
        "font-family: 'Microsoft YaHei UI'; font-size: 12.5px; }"
        "QLineEdit:focus, QSpinBox:focus, QComboBox:focus, QKeySequenceEdit:focus { border-color: %7; }"
        "QKeySequenceEdit[dirty=\"true\"] { border: 1.5px solid #FF8A00; "
        "background: rgba(255, 247, 232, 235); }"
        "QComboBox::drop-down { border: none; width: 22px; }"
        "QComboBox QAbstractItemView { background-color: #F8FBFF; color: %3; "
        "selection-background-color: %6; selection-color: %7; "
        "border: 1px solid rgba(15, 45, 95, 40); padding: 3px; }"
        "QSlider::groove:horizontal { height: 5px; border-radius: 2.5px; "
        "background: %12; }"
        "QSlider::sub-page:horizontal { height: 5px; border-radius: 2.5px; "
        "background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 %7, stop:1 %13); }"
        "QSlider::handle:horizontal { width: 14px; height: 14px; margin: -5px 0; "
        "border-radius: 7px; background: #FFFFFF; border: 2px solid %7; }"
        "QPushButton[actionPill=\"true\"] { background: %9; color: %3; "
        "border: 1px solid %8; border-radius: 6px; padding: 4px 14px; "
        "font-family: 'Microsoft YaHei UI'; font-size: 12.5px; }"
        "QPushButton[actionPill=\"true\"]:hover { background: %6; color: %7; "
        "border-color: %7; }"
        "QPushButton[actionPill=\"true\"][dirty=\"true\"] { "
        "background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #FF6B00, stop:1 #FF9500); "
        "color: #FFFFFF; border: 1.5px solid #E55D00; font-weight: 700; }"
        "QPushButton[actionPill=\"true\"][dirty=\"true\"]:hover { "
        "background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #FF7F1A, stop:1 #FFA629); "
        "color: #FFFFFF; border-color: #FF6B00; }"
        "QPushButton[actionPill=\"true\"][dirty=\"true\"]:pressed { "
        "background: #E55D00; color: #FFFFFF; }"
        "QPushButton[chipBtn=\"true\"] { background: %9; color: %3; "
        "border: 1px solid %8; border-radius: 5px; padding: 3px 9px; "
        "font-family: 'Microsoft YaHei UI'; font-size: 11.5px; }"
        "QPushButton[chipBtn=\"true\"]:hover { background: %6; color: %7; "
        "border-color: %7; }"
        "QPushButton[dangerPill=\"true\"] { background: rgba(255, 42, 133, 28); "
        "color: #FF3B7F; border: 1px solid rgba(255, 42, 133, 120); "
        "border-radius: 6px; padding: 4px 14px; "
        "font-family: 'Microsoft YaHei UI'; font-size: 12.5px; }"
        "QPushButton[dangerPill=\"true\"]:hover { background: #FF2A85; color: #FFFFFF; }"
        "QPushButton[winCtrl=\"true\"], QPushButton#CloseBtn { border: none; "
        "border-radius: 6px; color: %3; background: transparent; font-size: 15px; }"
        "QPushButton[winCtrl=\"true\"]:hover { background: %5; color: %7; }"
        "QPushButton#CloseBtn:hover { background: #FF2A85; color: #FFFFFF; }"
        "QScrollArea { background: transparent; }"
        "QScrollArea > QWidget > QWidget { background: transparent; }"
        "QScrollBar:vertical { width: 5px; background: transparent; margin: 4px 2px; }"
        "QScrollBar::handle:vertical { background: %8; border-radius: 2.5px; min-height: 28px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }")
        .arg(navBg,
             divider,
             text,
             muted,
             hoverBg,
             accentSoft,
             accent,
             cardBorder,
             chipBg,
             inputBg,
             pal.dark ? QStringLiteral("#0B1120") : QStringLiteral("#F4F9FF"),
             trackOff,
             accentSec));

    updateColorSwatchStyles();

    if (m_shell) {
        m_shell->update();
    }
    for (QPushButton* b : m_navButtons) {
        b->update();
    }
    for (QFrame* c : m_cards) {
        c->update();
    }
    for (QCheckBox* chk : { m_startupCheck,
                            m_keepTrayCheck,
                            m_desktopNotifyCheck,
                            m_toastCheck,
                            m_fixedPathCheck,
                            m_magnifierCheck,
                            m_doubleClickCopyCheck,
                            m_showHelpCheck,
                            m_pinAntialiasCheck,
                            m_pinDoubleClickCheck,
                            m_ocrDirectCopyCheck,
                            m_printScreenCheck }) {
        if (chk) {
            chk->update();
        }
    }
    update();
}

bool ConfigWindow::eventFilter(QObject* watched, QEvent* event)
{
    const bool isTopNavArea = (watched == m_navPane);
    if (watched == m_dragArea || isTopNavArea) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton &&
                (!isTopNavArea || me->position().y() <= 68.0)) {
                m_dragging = true;
                m_dragOffset =
                  me->globalPosition().toPoint() - frameGeometry().topLeft();
                return true;
            }
        } else if (event->type() == QEvent::MouseMove) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (m_dragging && (me->buttons() & Qt::LeftButton)) {
                move(me->globalPosition().toPoint() - m_dragOffset);
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            m_dragging = false;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ConfigWindow::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void ConfigWindow::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    LiquidGlass::applyWin11Backdrop(this, LiquidGlass::isDarkTheme(), true);
}

void ConfigWindow::paintEvent(QPaintEvent*)
{
}
