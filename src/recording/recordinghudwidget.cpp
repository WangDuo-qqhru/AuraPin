// SPDX-License-Identifier: GPL-3.0-or-later

#include "recordinghudwidget.h"

#include "core/flameshotdaemon.h"
#include "utils/confighandler.h"
#include "utils/globalvalues.h"
#include "utils/liquidglasstheme.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QShowEvent>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

void applyHudCaptureExclusion(QWidget* w)
{
#ifdef Q_OS_WIN
    if (!w) {
        return;
    }
    if (HWND hwnd = reinterpret_cast<HWND>(w->winId())) {
        SetWindowDisplayAffinity(hwnd, 0x00000011 /* WDA_EXCLUDEFROMCAPTURE */);
    }
#else
    Q_UNUSED(w);
#endif
}

QString recordingSettingsIniPath()
{
    return LiquidGlass::uiConfigFilePath();
}

QScreen* screenForHudRect(const QRect& r)
{
    if (QScreen* s = QGuiApplication::screenAt(r.center())) {
        return s;
    }
    return QGuiApplication::primaryScreen();
}

} // namespace

namespace RecordingInternal {

class RecordingFrameOverlay : public QWidget
{
public:
    enum class VisualMode
    {
        Ready,
        Recording,
        Converting
    };

    explicit RecordingFrameOverlay(const QRect& targetLogicalRect)
      : QWidget(nullptr)
    {
        setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                       Qt::Tool | Qt::WindowTransparentForInput |
                       Qt::WindowDoesNotAcceptFocus);
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setGeometry(targetLogicalRect.adjusted(-4, -4, 4, 4));

        m_pulseTimer.setInterval(450);
        connect(&m_pulseTimer, &QTimer::timeout, this, [this]() {
            m_pulsePhase = !m_pulsePhase;
            update();
        });
    }

    void setVisualMode(VisualMode m)
    {
        m_mode = m;
        if (m == VisualMode::Recording) {
            m_pulseTimer.start();
        } else {
            m_pulseTimer.stop();
        }
        update();
    }

protected:
    void showEvent(QShowEvent* event) override
    {
        QWidget::showEvent(event);
#ifdef Q_OS_WIN
        if (HWND hwnd = reinterpret_cast<HWND>(winId())) {
            LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
            SetWindowLongPtrW(hwnd,
                              GWL_EXSTYLE,
                              ex | WS_EX_TRANSPARENT | WS_EX_LAYERED |
                                WS_EX_NOACTIVATE);
        }
#endif
        applyHudCaptureExclusion(this);
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        if (!p.isActive()) {
            return;
        }
        p.setRenderHint(QPainter::Antialiasing, true);
        const auto pal = LiquidGlass::currentPalette();

        QColor lineColor = pal.accent;
        QColor glowColor = pal.glowPrimary;
        Qt::PenStyle penStyle = Qt::DashLine;

        if (m_mode == VisualMode::Recording) {
            lineColor = QColor(QStringLiteral("#FF2A6D"));
            glowColor =
              m_pulsePhase ? QColor(255, 42, 109, 105) : QColor(255, 42, 109, 45);
            penStyle = Qt::SolidLine;
        } else if (m_mode == VisualMode::Converting) {
            lineColor = pal.accentSecondary;
            glowColor = pal.glowSecondary;
            penStyle = Qt::DotLine;
        }

        const QRectF outer = QRectF(rect()).adjusted(2.5, 2.5, -2.5, -2.5);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(glowColor, 4.0));
        p.drawRect(outer);
        p.setPen(QPen(lineColor, 1.5, penStyle));
        p.drawRect(outer);

        const qreal len = 14.0;
        p.setPen(QPen(lineColor, 2.5, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        const QRectF c = QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5);
        p.drawPolyline(QPolygonF({ QPointF(c.left(), c.top() + len),
                                   c.topLeft(),
                                   QPointF(c.left() + len, c.top()) }));
        p.drawPolyline(QPolygonF({ QPointF(c.right() - len, c.top()),
                                   c.topRight(),
                                   QPointF(c.right(), c.top() + len) }));
        p.drawPolyline(QPolygonF({ QPointF(c.left(), c.bottom() - len),
                                   c.bottomLeft(),
                                   QPointF(c.left() + len, c.bottom()) }));
        p.drawPolyline(QPolygonF({ QPointF(c.right() - len, c.bottom()),
                                   c.bottomRight(),
                                   QPointF(c.right(), c.bottom() - len) }));
    }

private:
    VisualMode m_mode{ VisualMode::Ready };
    QTimer m_pulseTimer;
    bool m_pulsePhase{ false };
};

} // namespace RecordingInternal

RecordingHudWidget::RecordingHudWidget(const QRect& logicalRect,
                                       const QRect& physicalRect,
                                       QWidget* parent)
  : QWidget(parent)
  , m_logicalRect(logicalRect)
  , m_physicalRect(ScreenRecorder::clampEvenRect(physicalRect))
  , m_recorder(new ScreenRecorder(this))
{
    setWindowIcon(QIcon(GlobalValues::iconPath()));
    setWindowTitle(QStringLiteral("AuraPin - 区域录屏"));
    setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                   Qt::Tool);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose);

    m_frameOverlay = new RecordingInternal::RecordingFrameOverlay(m_logicalRect);

    loadPreferences();
    setupUi();
    positionWindows();

    connect(m_recorder,
            &ScreenRecorder::stateChanged,
            this,
            &RecordingHudWidget::onRecorderStateChanged);
    connect(m_recorder,
            &ScreenRecorder::finished,
            this,
            &RecordingHudWidget::onRecorderFinished);
    connect(m_recorder,
            &ScreenRecorder::failed,
            this,
            &RecordingHudWidget::onRecorderFailed);

    m_elapsedUiTimer.setInterval(250);
    connect(&m_elapsedUiTimer,
            &QTimer::timeout,
            this,
            &RecordingHudWidget::updateElapsedTimer);

    m_autoCloseTimer.setSingleShot(true);
    m_autoCloseTimer.setInterval(8000);
    connect(&m_autoCloseTimer, &QTimer::timeout, this, &QWidget::close);
}

RecordingHudWidget::~RecordingHudWidget()
{
    m_elapsedUiTimer.stop();
    m_autoCloseTimer.stop();
    if (m_recorder && m_recorder->state() != ScreenRecorder::State::Idle) {
        m_recorder->cancel();
    }
    delete m_frameOverlay;
    m_frameOverlay = nullptr;
}

void RecordingHudWidget::loadPreferences()
{
    m_loadingPrefs = true;
    QSettings s(recordingSettingsIniPath(), QSettings::IniFormat);
    s.beginGroup(QStringLiteral("Recording"));
    const QString fmtStr =
      s.value(QStringLiteral("format"), QStringLiteral("mp4")).toString().toLower();
    m_format =
      (fmtStr == QLatin1String("gif")) ? RecordingFormat::Gif : RecordingFormat::Mp4;
    m_fps = s.value(QStringLiteral("fps"), m_format == RecordingFormat::Gif ? 15 : 30)
              .toInt();
    m_drawMouse = s.value(QStringLiteral("drawMouse"), true).toBool();
    s.endGroup();
    m_loadingPrefs = false;
}

void RecordingHudWidget::savePreferences()
{
    if (m_loadingPrefs) {
        return;
    }
    QSettings s(recordingSettingsIniPath(), QSettings::IniFormat);
    s.beginGroup(QStringLiteral("Recording"));
    s.setValue(QStringLiteral("format"),
               m_format == RecordingFormat::Gif ? QStringLiteral("gif")
                                                : QStringLiteral("mp4"));
    s.setValue(QStringLiteral("fps"), m_fps);
    s.setValue(QStringLiteral("drawMouse"), m_drawMouse);
    s.endGroup();
}

void RecordingHudWidget::setupUi()
{
    const auto pal = LiquidGlass::currentPalette();

    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(12, 8, 12, 8);
    lay->setSpacing(7);

    m_statusDot = new QLabel(QStringLiteral("●"), this);
    m_statusDot->setFixedWidth(14);
    m_statusDot->setAlignment(Qt::AlignCenter);

    m_statusLabel = new QLabel(QStringLiteral("REC // 就绪"), this);
    m_sizeLabel = new QLabel(
      QStringLiteral("%1×%2").arg(m_physicalRect.width()).arg(m_physicalRect.height()),
      this);

    m_mp4Btn = new QPushButton(QStringLiteral("MP4"), this);
    m_mp4Btn->setCheckable(true);
    m_mp4Btn->setChecked(m_format == RecordingFormat::Mp4);
    m_mp4Btn->setCursor(Qt::PointingHandCursor);
    connect(m_mp4Btn, &QPushButton::clicked, this, [this]() {
        onFormatChanged(RecordingFormat::Mp4);
    });

    m_gifBtn = new QPushButton(QStringLiteral("GIF"), this);
    m_gifBtn->setCheckable(true);
    m_gifBtn->setChecked(m_format == RecordingFormat::Gif);
    m_gifBtn->setCursor(Qt::PointingHandCursor);
    connect(m_gifBtn, &QPushButton::clicked, this, [this]() {
        onFormatChanged(RecordingFormat::Gif);
    });

    m_fpsCombo = new QComboBox(this);
    m_fpsCombo->setCursor(Qt::PointingHandCursor);
    LiquidGlass::styleComboBox(m_fpsCombo);
    rebuildFpsOptions(m_fps);
    connect(m_fpsCombo,
            qOverload<int>(&QComboBox::currentIndexChanged),
            this,
            &RecordingHudWidget::onFpsChanged);

    m_cursorBtn = new QPushButton(QStringLiteral("光标"), this);
    m_cursorBtn->setCheckable(true);
    m_cursorBtn->setChecked(m_drawMouse);
    m_cursorBtn->setCursor(Qt::PointingHandCursor);
    m_cursorBtn->setToolTip(QStringLiteral("录制鼠标光标指针"));
    connect(m_cursorBtn, &QPushButton::toggled, this, [this](bool on) {
        m_drawMouse = on;
        savePreferences();
    });

    m_startBtn = new QPushButton(QStringLiteral("● 开始录制"), this);
    m_startBtn->setCursor(Qt::PointingHandCursor);
    connect(
      m_startBtn, &QPushButton::clicked, this, &RecordingHudWidget::onStartClicked);

    m_stopBtn = new QPushButton(QStringLiteral("■ 停止并保存"), this);
    m_stopBtn->setCursor(Qt::PointingHandCursor);
    connect(
      m_stopBtn, &QPushButton::clicked, this, &RecordingHudWidget::onStopClicked);

    m_openDirBtn = new QPushButton(QStringLiteral("打开目录"), this);
    m_openDirBtn->setCursor(Qt::PointingHandCursor);
    connect(m_openDirBtn,
            &QPushButton::clicked,
            this,
            &RecordingHudWidget::onOpenFolderClicked);

    m_copyPathBtn = new QPushButton(QStringLiteral("复制路径"), this);
    m_copyPathBtn->setCursor(Qt::PointingHandCursor);
    connect(m_copyPathBtn,
            &QPushButton::clicked,
            this,
            &RecordingHudWidget::onCopyPathClicked);

    m_cancelBtn = new QPushButton(QStringLiteral("取消"), this);
    m_cancelBtn->setCursor(Qt::PointingHandCursor);
    connect(
      m_cancelBtn, &QPushButton::clicked, this, &RecordingHudWidget::onCancelClicked);

    lay->addWidget(m_statusDot);
    lay->addWidget(m_statusLabel);
    lay->addWidget(m_sizeLabel);
    lay->addWidget(m_mp4Btn);
    lay->addWidget(m_gifBtn);
    lay->addWidget(m_fpsCombo);
    lay->addWidget(m_cursorBtn);
    lay->addWidget(m_startBtn);
    lay->addWidget(m_stopBtn);
    lay->addWidget(m_openDirBtn);
    lay->addWidget(m_copyPathBtn);
    lay->addWidget(m_cancelBtn);

    const QString inputBg = pal.dark ? QStringLiteral("rgba(6, 12, 24, 190)")
                                     : QStringLiteral("rgba(255, 255, 255, 215)");
    setStyleSheet(
      QStringLiteral(
        "QLabel { color: %1; font-family: 'Consolas', 'Microsoft YaHei UI'; "
        "font-size: 12px; font-weight: 700; background: transparent; }"
        "QPushButton { color: %1; background-color: %2; border: 1px solid %3; "
        "border-radius: 7px; padding: 5px 10px; font-family: 'Microsoft YaHei UI'; "
        "font-size: 12px; font-weight: 600; }"
        "QPushButton:hover { background-color: %4; border-color: %5; }"
        "QPushButton:checked { background-color: %6; border-color: %5; color: %5; }"
        "QPushButton:disabled { opacity: 0.45; }"
        "QComboBox { color: %1; background-color: %7; border: 1px solid rgba(15, 45, 95, 36); "
        "border-radius: 7px; padding: 4px 8px; font-family: 'Consolas', 'Microsoft YaHei UI'; "
        "font-size: 12px; }"
        "QComboBox QAbstractItemView { background-color: #F8FBFF; color: %1; "
        "border: 1px solid %5; selection-background-color: %6; }")
        .arg(pal.textPrimary.name(),
             pal.cardBg.name(QColor::HexArgb),
             pal.cardBorder.name(QColor::HexArgb),
             pal.hoverBg.name(QColor::HexArgb),
             pal.accent.name(),
             pal.accentSoft.name(QColor::HexArgb),
             inputBg));

    m_sizeLabel->setStyleSheet(
      QStringLiteral("color: %1; font-family: 'Consolas', monospace; "
                     "font-size: 11px; background: transparent;")
        .arg(pal.textSecondary.name()));

    m_startBtn->setStyleSheet(
      QStringLiteral(
        "QPushButton { color: #FFFFFF; background-color: #FF2A6D; "
        "border: 1px solid #FF5C8F; border-radius: 7px; padding: 5px 12px; "
        "font-family: 'Microsoft YaHei UI'; font-size: 12px; font-weight: 700; }"
        "QPushButton:hover { background-color: #FF447E; }"
        "QPushButton:disabled { background-color: rgba(255, 42, 109, 70); color: rgba(255,255,255,120); }"));

    m_stopBtn->setStyleSheet(
      QStringLiteral(
        "QPushButton { color: #041019; background-color: %1; "
        "border: 1px solid %1; border-radius: 7px; padding: 5px 12px; "
        "font-family: 'Microsoft YaHei UI'; font-size: 12px; font-weight: 700; }"
        "QPushButton:hover { background-color: %2; }")
        .arg(pal.accent.name(), pal.accentHover.name()));

    if (!ScreenRecorder::isNativeRecordingSupported()) {
        setUiPhase(UiPhase::Error, QStringLiteral("当前平台暂不支持原生录屏"));
        m_startBtn->setEnabled(false);
    } else {
        setUiPhase(UiPhase::Ready);
    }
}

void RecordingHudWidget::rebuildFpsOptions(int preferredFps)
{
    m_fpsCombo->blockSignals(true);
    m_fpsCombo->clear();
    const QVector<int> choices = (m_format == RecordingFormat::Gif)
                                   ? QVector<int>{ 10, 15, 20 }
                                   : QVector<int>{ 15, 30, 60 };
    int bestIdx = 1;
    for (int i = 0; i < choices.size(); ++i) {
        m_fpsCombo->addItem(QStringLiteral("%1 FPS").arg(choices[i]), choices[i]);
        if (choices[i] == preferredFps) {
            bestIdx = i;
        }
    }
    m_fpsCombo->setCurrentIndex(bestIdx);
    m_fps = choices[bestIdx];
    m_fpsCombo->blockSignals(false);
}

void RecordingHudWidget::positionWindows()
{
    if (m_userPositioned) {
        return;
    }
    QScreen* scr = screenForHudRect(m_logicalRect);
    const QRect bounds = scr ? scr->availableGeometry() : QRect(0, 0, 1920, 1080);

    adjustSize();
    const int bw = width();
    const int bh = height();
    int bx = m_logicalRect.left() + (m_logicalRect.width() - bw) / 2;
    bx = std::clamp(bx, bounds.left() + 8, std::max(bounds.left() + 8, bounds.right() - bw - 8));
    int by = m_logicalRect.bottom() + 10;
    if (by + bh > bounds.bottom() - 8) {
        const int aboveY = m_logicalRect.top() - bh - 10;
        if (aboveY >= bounds.top() + 8) {
            by = aboveY;
        } else {
            by = bounds.bottom() - bh - 12;
        }
    }
    move(bx, by);
}

void RecordingHudWidget::setUiPhase(UiPhase phase, const QString& detailText)
{
    m_phase = phase;
    const auto pal = LiquidGlass::currentPalette();

    const bool isReady = (phase == UiPhase::Ready || phase == UiPhase::Error);
    const bool isRec = (phase == UiPhase::Recording);
    const bool isDone = (phase == UiPhase::Completed);

    m_mp4Btn->setVisible(isReady);
    m_gifBtn->setVisible(isReady);
    m_fpsCombo->setVisible(isReady);
    m_cursorBtn->setVisible(isReady);
    m_startBtn->setVisible(isReady);
    m_sizeLabel->setVisible(isReady || isRec);

    m_stopBtn->setVisible(isRec);
    m_openDirBtn->setVisible(isDone);
    m_copyPathBtn->setVisible(isDone);

    if (phase == UiPhase::Ready) {
        m_statusDot->setStyleSheet(
          QStringLiteral("color: %1; background: transparent;").arg(pal.accent.name()));
        m_statusLabel->setText(QStringLiteral("REC // 就绪"));
        m_cancelBtn->setText(QStringLiteral("取消"));
        m_cancelBtn->setEnabled(true);
        if (m_frameOverlay) {
            m_frameOverlay->setVisualMode(
              RecordingInternal::RecordingFrameOverlay::VisualMode::Ready);
        }
    } else if (phase == UiPhase::Recording) {
        m_statusDot->setStyleSheet(
          QStringLiteral("color: #FF2A6D; background: transparent;"));
        m_statusLabel->setText(QStringLiteral("REC 00:00"));
        m_cancelBtn->setText(QStringLiteral("丢弃"));
        m_cancelBtn->setEnabled(true);
        if (m_frameOverlay) {
            m_frameOverlay->setVisualMode(
              RecordingInternal::RecordingFrameOverlay::VisualMode::Recording);
        }
    } else if (phase == UiPhase::ConvertingGif) {
        m_statusDot->setStyleSheet(
          QStringLiteral("color: %1; background: transparent;")
            .arg(pal.accentSecondary.name()));
        m_statusLabel->setText(QStringLiteral("正在生成高画质 GIF..."));
        m_cancelBtn->setText(QStringLiteral("取消"));
        m_cancelBtn->setEnabled(true);
        if (m_frameOverlay) {
            m_frameOverlay->setVisualMode(
              RecordingInternal::RecordingFrameOverlay::VisualMode::Converting);
        }
    } else if (phase == UiPhase::Completed) {
        m_statusDot->setStyleSheet(
          QStringLiteral("color: #00FFA3; background: transparent;"));
        const QString name = QFileInfo(m_lastSavedPath).fileName();
        m_statusLabel->setText(QStringLiteral("已保存：%1").arg(name));
        m_cancelBtn->setText(QStringLiteral("关闭"));
        m_cancelBtn->setEnabled(true);
        if (m_frameOverlay) {
            m_frameOverlay->hide();
        }
    } else {
        m_statusDot->setStyleSheet(
          QStringLiteral("color: #FF5555; background: transparent;"));
        m_statusLabel->setText(detailText.isEmpty() ? QStringLiteral("录制失败")
                                                    : detailText);
        m_cancelBtn->setText(QStringLiteral("关闭"));
        m_cancelBtn->setEnabled(true);
        if (m_frameOverlay) {
            m_frameOverlay->setVisualMode(
              RecordingInternal::RecordingFrameOverlay::VisualMode::Ready);
        }
    }

    adjustSize();
    positionWindows();
}

void RecordingHudWidget::onFormatChanged(RecordingFormat fmt)
{
    m_format = fmt;
    m_mp4Btn->setChecked(fmt == RecordingFormat::Mp4);
    m_gifBtn->setChecked(fmt == RecordingFormat::Gif);
    rebuildFpsOptions(fmt == RecordingFormat::Gif ? 15 : 30);
    savePreferences();
}

void RecordingHudWidget::onFpsChanged(int index)
{
    if (index < 0) {
        return;
    }
    m_fps = m_fpsCombo->itemData(index).toInt();
    savePreferences();
}

void RecordingHudWidget::onStartClicked()
{
    if (!ScreenRecorder::isNativeRecordingSupported()) {
        setUiPhase(UiPhase::Error, QStringLiteral("当前平台暂不支持原生录屏"));
        return;
    }
    m_autoCloseTimer.stop();

    QString saveDir = ConfigHandler().savePath();
    if (saveDir.isEmpty() || !QDir(saveDir).exists()) {
        saveDir = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    }
    if (saveDir.isEmpty()) {
        saveDir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    }

    RecordingOptions opt;
    opt.physicalRect = m_physicalRect;
    opt.format = m_format;
    opt.fps = m_fps;
    opt.drawMouse = m_drawMouse;
    opt.outputPath = ScreenRecorder::generateDefaultOutputPath(m_format, saveDir);

    QString err;
    if (!m_recorder->start(opt, &err)) {
        setUiPhase(UiPhase::Error, err);
        return;
    }

    m_recordStopwatch.restart();
    m_elapsedUiTimer.start();
}

void RecordingHudWidget::onStopClicked()
{
    m_elapsedUiTimer.stop();
    m_stopBtn->setEnabled(false);
    m_recorder->stop();
}

void RecordingHudWidget::onCancelClicked()
{
    if (m_recorder && m_recorder->state() != ScreenRecorder::State::Idle) {
        m_recorder->cancel();
    }
    close();
}

void RecordingHudWidget::onRecorderStateChanged(ScreenRecorder::State state)
{
    if (state == ScreenRecorder::State::Recording) {
        setUiPhase(UiPhase::Recording);
    } else if (state == ScreenRecorder::State::ConvertingGif) {
        m_elapsedUiTimer.stop();
        setUiPhase(UiPhase::ConvertingGif);
    }
}

void RecordingHudWidget::onRecorderFinished(const QString& outputPath)
{
    m_elapsedUiTimer.stop();
    m_lastSavedPath = QDir::toNativeSeparators(outputPath);

    FlameshotDaemon::copyToClipboard(
      m_lastSavedPath, QStringLiteral("录屏路径已复制到剪贴板"));
    if (FlameshotDaemon::instance()) {
        FlameshotDaemon::instance()->sendTrayNotification(
          QStringLiteral("录屏已保存（路径已复制）：%1").arg(m_lastSavedPath),
          QStringLiteral("区域录屏完成"));
    }

    setUiPhase(UiPhase::Completed);
    m_autoCloseTimer.start();
}

void RecordingHudWidget::onRecorderFailed(const QString& errorMessage)
{
    m_elapsedUiTimer.stop();
    m_stopBtn->setEnabled(true);
    setUiPhase(UiPhase::Error, errorMessage);
}

void RecordingHudWidget::onOpenFolderClicked()
{
    if (m_lastSavedPath.isEmpty()) {
        return;
    }
    const QFileInfo fi(m_lastSavedPath);
    QDesktopServices::openUrl(QUrl::fromLocalFile(fi.absolutePath()));
}

void RecordingHudWidget::onCopyPathClicked()
{
    if (m_lastSavedPath.isEmpty()) {
        return;
    }
    FlameshotDaemon::copyToClipboard(m_lastSavedPath);
}

void RecordingHudWidget::updateElapsedTimer()
{
    if (m_phase != UiPhase::Recording) {
        return;
    }
    const qint64 secs = m_recordStopwatch.elapsed() / 1000;
    const qint64 mm = secs / 60;
    const qint64 ss = secs % 60;
    m_statusLabel->setText(
      QStringLiteral("REC %1:%2")
        .arg(mm, 2, 10, QLatin1Char('0'))
        .arg(ss, 2, 10, QLatin1Char('0')));
    const bool blink = ((m_recordStopwatch.elapsed() / 500) % 2) == 0;
    m_statusDot->setStyleSheet(
      QStringLiteral("color: %1; background: transparent;")
        .arg(blink ? QStringLiteral("#FF2A6D")
                   : QStringLiteral("rgba(255, 42, 109, 60)")));
}

void RecordingHudWidget::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    LiquidGlass::applyWin11Backdrop(this, LiquidGlass::isDarkTheme(), true);
    applyHudCaptureExclusion(this);
    if (m_frameOverlay && m_phase != UiPhase::Completed) {
        m_frameOverlay->show();
        applyHudCaptureExclusion(m_frameOverlay);
    }
}

void RecordingHudWidget::closeEvent(QCloseEvent* event)
{
    m_elapsedUiTimer.stop();
    m_autoCloseTimer.stop();
    if (m_frameOverlay) {
        m_frameOverlay->hide();
    }
    QWidget::closeEvent(event);
}

void RecordingHudWidget::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    if (!p.isActive()) {
        return;
    }
    LiquidGlass::paintGlassWindowShell(
      p, QRectF(rect()), 12.0, LiquidGlass::currentPalette());
}

void RecordingHudWidget::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        onCancelClicked();
        return;
    }
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        if (m_phase == UiPhase::Ready && m_startBtn->isEnabled()) {
            onStartClicked();
        } else if (m_phase == UiPhase::Recording) {
            onStopClicked();
        }
        return;
    }
    QWidget::keyPressEvent(event);
}

void RecordingHudWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = true;
        m_dragOffset = event->globalPosition().toPoint() - frameGeometry().topLeft();
    }
    QWidget::mousePressEvent(event);
}

void RecordingHudWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (m_dragging) {
        m_userPositioned = true;
        move(event->globalPosition().toPoint() - m_dragOffset);
    }
    QWidget::mouseMoveEvent(event);
}

void RecordingHudWidget::mouseReleaseEvent(QMouseEvent* event)
{
    m_dragging = false;
    QWidget::mouseReleaseEvent(event);
}
