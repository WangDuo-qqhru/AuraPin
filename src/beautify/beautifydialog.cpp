// SPDX-License-Identifier: GPL-3.0-or-later

#include "beautifydialog.h"

#include "core/flameshotdaemon.h"
#include "utils/globalvalues.h"
#include "utils/liquidglasstheme.h"
#include "utils/screenshotsaver.h"
#include "widgets/glasstoast.h"

#include <QCheckBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRect>
#include <QSettings>
#include <QShowEvent>
#include <QSizeGrip>
#include <QSlider>
#include <QVBoxLayout>
#include <algorithm>

namespace BeautifyInternal {

class PreviewCanvas : public QWidget
{
public:
    explicit PreviewCanvas(QWidget* parent = nullptr)
      : QWidget(parent)
    {
        setMinimumSize(320, 260);
    }

    void setRenderedImage(const QImage& img, bool checkerboard)
    {
        m_image = img;
        m_checkerboard = checkerboard;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        if (!p.isActive()) {
            return;
        }
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);

        const auto pal = LiquidGlass::currentPalette();
        const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setPen(QPen(pal.cardBorder, 1.0));
        p.setBrush(pal.dark ? QColor(12, 16, 28, 130)
                            : QColor(244, 248, 255, 165));
        p.drawRoundedRect(box, 10.0, 10.0);

        if (m_image.isNull()) {
            return;
        }

        const QRectF inner = box.adjusted(14.0, 14.0, -14.0, -14.0);
        const qreal sx = inner.width() / std::max(1, m_image.width());
        const qreal sy = inner.height() / std::max(1, m_image.height());
        const qreal scale = std::min({ sx, sy, 1.0 });
        const qreal dw = m_image.width() * scale;
        const qreal dh = m_image.height() * scale;
        const QRectF target(inner.center().x() - dw * 0.5,
                            inner.center().y() - dh * 0.5,
                            dw,
                            dh);

        if (m_checkerboard) {
            p.save();
            p.setClipRect(target);
            constexpr int cell = 12;
            const QColor c1 =
              pal.dark ? QColor(34, 42, 58) : QColor(232, 237, 245);
            const QColor c2 =
              pal.dark ? QColor(24, 30, 44) : QColor(250, 252, 255);
            for (int y = qFloor(target.top()); y < qCeil(target.bottom());
                 y += cell) {
                for (int x = qFloor(target.left()); x < qCeil(target.right());
                     x += cell) {
                    const bool alt = (((x - qFloor(target.left())) / cell +
                                       (y - qFloor(target.top())) / cell) %
                                      2) == 0;
                    p.fillRect(QRect(x, y, cell, cell), alt ? c1 : c2);
                }
            }
            p.restore();
        }

        p.drawImage(target, m_image);
    }

private:
    QImage m_image;
    bool m_checkerboard{ false };
};

} // namespace BeautifyInternal

BeautifyDialog::BeautifyDialog(const QPixmap& sourcePixmap, QWidget* parent)
  : QWidget(parent)
  , m_sourceImage(sourcePixmap.toImage())
{
    setWindowIcon(QIcon(GlobalValues::iconPath()));
    setWindowTitle(QStringLiteral("AuraPin - 截图美化导出"));
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_DeleteOnClose, true);
    resize(880, 560);
    setMinimumSize(700, 460);

    loadPreferences();
    setupUi();
    refreshPreview();
}

void BeautifyDialog::loadPreferences()
{
    m_loadingPrefs = true;
    QSettings s(LiquidGlass::uiConfigFilePath(), QSettings::IniFormat);
    s.beginGroup(QStringLiteral("Beautify"));
    m_options.preset = static_cast<BeautifyPreset>(
      qBound(0, s.value(QStringLiteral("preset"), 0).toInt(), 5));
    m_options.padding =
      qBound(0, s.value(QStringLiteral("padding"), 36).toInt(), 80);
    m_options.cornerRadius =
      qBound(0, s.value(QStringLiteral("cornerRadius"), 14).toInt(), 32);
    m_options.shadowRadius =
      qBound(0, s.value(QStringLiteral("shadowRadius"), 24).toInt(), 48);
    m_options.shadowEnabled =
      s.value(QStringLiteral("shadowEnabled"), true).toBool();
    m_options.windowFrame =
      s.value(QStringLiteral("windowFrame"), false).toBool();
    s.endGroup();
    m_loadingPrefs = false;
}

void BeautifyDialog::savePreferences() const
{
    if (m_loadingPrefs) {
        return;
    }
    QSettings s(LiquidGlass::uiConfigFilePath(), QSettings::IniFormat);
    s.beginGroup(QStringLiteral("Beautify"));
    s.setValue(QStringLiteral("preset"), static_cast<int>(m_options.preset));
    s.setValue(QStringLiteral("padding"), m_options.padding);
    s.setValue(QStringLiteral("cornerRadius"), m_options.cornerRadius);
    s.setValue(QStringLiteral("shadowRadius"), m_options.shadowRadius);
    s.setValue(QStringLiteral("shadowEnabled"), m_options.shadowEnabled);
    s.setValue(QStringLiteral("windowFrame"), m_options.windowFrame);
    s.endGroup();
}

void BeautifyDialog::setupUi()
{
    const auto pal = LiquidGlass::currentPalette();
    const QString text = pal.textPrimary.name();
    const QString muted = pal.textSecondary.name();
    const QString divider = pal.divider.name(QColor::HexArgb);
    const QString cardBg = pal.cardBg.name(QColor::HexArgb);
    const QString cardBorder = pal.cardBorder.name(QColor::HexArgb);
    const QString accent = pal.accent.name();
    const QString accentSec = pal.accentSecondary.name();
    const QString hoverBg = pal.hoverBg.name(QColor::HexArgb);
    const QString trackOff =
      pal.dark ? QStringLiteral("rgba(255, 255, 255, 28)")
               : QStringLiteral("rgba(0, 50, 120, 32)");

    setStyleSheet(
      QStringLiteral(
        "QLabel { color: %1; font-family: 'Microsoft YaHei UI'; background: transparent; }"
        "QLabel[secTitle=\"true\"] { font-size: 13px; font-weight: 700; }"
        "QLabel[mutedTxt=\"true\"] { color: %2; font-size: 12px; }"
        "QLabel[monoVal=\"true\"] { color: %3; font-family: 'Consolas'; font-size: 11.5px; font-weight: 700; }"
        "QCheckBox { color: %1; font-family: 'Microsoft YaHei UI'; font-size: 12.5px; spacing: 8px; }"
        "QCheckBox::indicator { width: 16px; height: 16px; border-radius: 5px; border: 1.5px solid %4; background: transparent; }"
        "QCheckBox::indicator:checked { border-color: %3; background: %3; }"
        "QSlider::groove:horizontal { height: 5px; border-radius: 2.5px; background: %7; }"
        "QSlider::sub-page:horizontal { height: 5px; border-radius: 2.5px; background: qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 %3,stop:1 %8); }"
        "QSlider::handle:horizontal { width: 14px; height: 14px; margin: -5px 0; border-radius: 7px; background: #FFFFFF; border: 2px solid %3; }"
        "QPushButton[actionBtn=\"true\"] { background: %5; color: %1; border: 1px solid %4; border-radius: 8px; padding: 6px 14px; font-family: 'Microsoft YaHei UI'; font-size: 12.5px; font-weight: 600; }"
        "QPushButton[actionBtn=\"true\"]:hover { background: %6; border-color: %3; color: %3; }"
        "QPushButton[primaryBtn=\"true\"] { background: %3; color: #041019; border: 1px solid %3; border-radius: 8px; padding: 6px 16px; font-family: 'Microsoft YaHei UI'; font-size: 12.5px; font-weight: 700; }")
        .arg(text, muted, accent, cardBorder, cardBg, hoverBg, trackOff, accentSec));

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 10, 12, 12);
    root->setSpacing(10);

    // 1. Header
    m_headerBar = new QWidget(this);
    m_headerBar->setFixedHeight(36);
    m_headerBar->installEventFilter(this);
    auto* hdr = new QHBoxLayout(m_headerBar);
    hdr->setContentsMargins(6, 0, 2, 0);

    auto* tagLbl = new QLabel(QStringLiteral("BEAUTIFY // 截图美化导出"), m_headerBar);
    tagLbl->setStyleSheet(
      QStringLiteral("color: %1; font-family: 'Consolas', 'Microsoft YaHei UI'; "
                     "font-size: 12px; font-weight: 700;")
        .arg(accent));

    m_sizeInfoLabel = new QLabel(m_headerBar);
    m_sizeInfoLabel->setProperty("mutedTxt", true);

    auto* closeBtn = new QPushButton(QStringLiteral("×"), m_headerBar);
    closeBtn->setFixedSize(28, 28);
    closeBtn->setCursor(Qt::PointingHandCursor);
    closeBtn->setStyleSheet(
      QStringLiteral("QPushButton { border: none; border-radius: 6px; color: %1; "
                     "background: transparent; font-size: 16px; }"
                     "QPushButton:hover { background: #FF2A85; color: #FFFFFF; }")
        .arg(text));
    connect(closeBtn, &QPushButton::clicked, this, &QWidget::close);

    hdr->addWidget(tagLbl);
    hdr->addSpacing(12);
    hdr->addWidget(m_sizeInfoLabel);
    hdr->addStretch();
    hdr->addWidget(closeBtn);
    root->addWidget(m_headerBar);

    // 2. Main split: Preview left + Controls right
    auto* body = new QHBoxLayout();
    body->setSpacing(14);

    m_canvas = new BeautifyInternal::PreviewCanvas(this);
    body->addWidget(m_canvas, 1);

    auto* ctrlPanel = new QFrame(this);
    ctrlPanel->setFixedWidth(258);
    ctrlPanel->setStyleSheet(
      QStringLiteral("QFrame { background: %1; border: 1px solid %2; border-radius: 12px; }")
        .arg(cardBg, cardBorder));
    auto* cLay = new QVBoxLayout(ctrlPanel);
    cLay->setContentsMargins(14, 14, 14, 14);
    cLay->setSpacing(11);

    auto* presetLbl = new QLabel(QStringLiteral("背景风格预设"), ctrlPanel);
    presetLbl->setProperty("secTitle", true);
    cLay->addWidget(presetLbl);

    auto* presetGrid = new QGridLayout();
    presetGrid->setSpacing(8);
    const auto allPresets = BeautifyRenderer::presets();
    for (int i = 0; i < allPresets.size(); ++i) {
        const auto& info = allPresets.at(i);
        auto* btn = new QPushButton(info.name, ctrlPanel);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFixedHeight(34);
        connect(btn, &QPushButton::clicked, this, [this, preset = info.preset]() {
            m_options.preset = preset;
            updatePresetCards();
            savePreferences();
            refreshPreview();
        });
        presetGrid->addWidget(btn, i / 2, i % 2);
        m_presetBtns.append({ info.preset, btn });
    }
    cLay->addLayout(presetGrid);
    updatePresetCards();

    auto addSliderRow = [&](const QString& labelText,
                            int minV,
                            int maxV,
                            int initV,
                            QSlider** outSlider,
                            QLabel** outValLabel) {
        auto* rowHdr = new QHBoxLayout();
        auto* l = new QLabel(labelText, ctrlPanel);
        l->setProperty("mutedTxt", true);
        auto* v = new QLabel(QStringLiteral("%1 px").arg(initV), ctrlPanel);
        v->setProperty("monoVal", true);
        rowHdr->addWidget(l);
        rowHdr->addStretch();
        rowHdr->addWidget(v);
        cLay->addLayout(rowHdr);

        auto* sl = new QSlider(Qt::Horizontal, ctrlPanel);
        sl->setRange(minV, maxV);
        sl->setValue(initV);
        cLay->addWidget(sl);
        *outSlider = sl;
        *outValLabel = v;
    };

    addSliderRow(QStringLiteral("画布内边距"),
                 0,
                 80,
                 m_options.padding,
                 &m_paddingSlider,
                 &m_paddingValLabel);
    connect(m_paddingSlider, &QSlider::valueChanged, this, [this](int val) {
        m_options.padding = val;
        m_paddingValLabel->setText(QStringLiteral("%1 px").arg(val));
        savePreferences();
        refreshPreview();
    });

    addSliderRow(QStringLiteral("截图圆角半径"),
                 0,
                 32,
                 m_options.cornerRadius,
                 &m_radiusSlider,
                 &m_radiusValLabel);
    connect(m_radiusSlider, &QSlider::valueChanged, this, [this](int val) {
        m_options.cornerRadius = val;
        m_radiusValLabel->setText(QStringLiteral("%1 px").arg(val));
        savePreferences();
        refreshPreview();
    });

    addSliderRow(QStringLiteral("立体阴影扩散"),
                 0,
                 48,
                 m_options.shadowRadius,
                 &m_shadowSlider,
                 &m_shadowValLabel);
    m_shadowSlider->setEnabled(m_options.shadowEnabled);
    connect(m_shadowSlider, &QSlider::valueChanged, this, [this](int val) {
        m_options.shadowRadius = val;
        m_shadowValLabel->setText(QStringLiteral("%1 px").arg(val));
        savePreferences();
        refreshPreview();
    });

    m_shadowCheck = new QCheckBox(QStringLiteral("启用柔和投影"), ctrlPanel);
    m_shadowCheck->setChecked(m_options.shadowEnabled);
    connect(m_shadowCheck, &QCheckBox::toggled, this, [this](bool on) {
        m_options.shadowEnabled = on;
        m_shadowSlider->setEnabled(on);
        savePreferences();
        refreshPreview();
    });
    cLay->addWidget(m_shadowCheck);

    m_windowFrameCheck =
      new QCheckBox(QStringLiteral("添加极简窗口装饰顶栏"), ctrlPanel);
    m_windowFrameCheck->setChecked(m_options.windowFrame);
    connect(m_windowFrameCheck, &QCheckBox::toggled, this, [this](bool on) {
        m_options.windowFrame = on;
        savePreferences();
        refreshPreview();
    });
    cLay->addWidget(m_windowFrameCheck);
    cLay->addStretch();

    body->addWidget(ctrlPanel);
    root->addLayout(body, 1);

    // 3. Footer actions
    auto* footer = new QHBoxLayout();
    footer->setSpacing(8);

    auto* pinBtn = new QPushButton(QStringLiteral("贴图到屏幕"), this);
    pinBtn->setProperty("actionBtn", true);
    pinBtn->setCursor(Qt::PointingHandCursor);
    connect(pinBtn, &QPushButton::clicked, this, &BeautifyDialog::onPinClicked);

    auto* saveBtn = new QPushButton(QStringLiteral("保存为 PNG (Ctrl+S)"), this);
    saveBtn->setProperty("actionBtn", true);
    saveBtn->setCursor(Qt::PointingHandCursor);
    connect(saveBtn, &QPushButton::clicked, this, &BeautifyDialog::onSaveClicked);

    auto* copyBtn = new QPushButton(QStringLiteral("复制美化图 (Enter)"), this);
    copyBtn->setProperty("primaryBtn", true);
    copyBtn->setCursor(Qt::PointingHandCursor);
    connect(copyBtn, &QPushButton::clicked, this, &BeautifyDialog::onCopyClicked);

    auto* grip = new QSizeGrip(this);
    grip->setFixedSize(14, 14);

    footer->addStretch();
    footer->addWidget(pinBtn);
    footer->addWidget(saveBtn);
    footer->addWidget(copyBtn);
    footer->addWidget(grip, 0, Qt::AlignBottom);
    root->addLayout(footer);

    Q_UNUSED(divider);
}

void BeautifyDialog::updatePresetCards()
{
    const auto pal = LiquidGlass::currentPalette();
    for (const auto& item : m_presetBtns) {
        const auto info = BeautifyRenderer::presetInfo(item.preset);
        const bool selected = (item.preset == m_options.preset);
        const QString border =
          selected ? QStringLiteral("2px solid %1").arg(pal.accent.name())
                   : QStringLiteral("1px solid %1")
                       .arg(pal.cardBorder.name(QColor::HexArgb));
        QString bgCss;
        QString txtColor = info.darkFrame ? QStringLiteral("#F8FAFC")
                                          : QStringLiteral("#0F172A");
        if (info.transparent) {
            bgCss = pal.cardBg.name(QColor::HexArgb);
            txtColor = pal.textPrimary.name();
        } else {
            bgCss = QStringLiteral(
                      "qlineargradient(x1:0,y1:0,x2:1,y2:1,stop:0 %1,stop:1 %2)")
                      .arg(info.startColor.name(), info.endColor.name());
            if (info.preset == BeautifyPreset::AuroraCyan) {
                txtColor = QStringLiteral("#FFFFFF");
            }
        }
        item.btn->setStyleSheet(
          QStringLiteral(
            "QPushButton { background: %1; color: %2; border: %3; "
            "border-radius: 8px; font-family: 'Microsoft YaHei UI'; "
            "font-size: 11.5px; font-weight: 700; }")
            .arg(bgCss, txtColor, border));
    }
}

void BeautifyDialog::refreshPreview()
{
    m_renderedImage = BeautifyRenderer::render(m_sourceImage, m_options);
    const auto info = BeautifyRenderer::presetInfo(m_options.preset);
    if (m_canvas) {
        m_canvas->setRenderedImage(m_renderedImage, info.transparent);
    }
    if (m_sizeInfoLabel && !m_renderedImage.isNull()) {
        m_sizeInfoLabel->setText(
          QStringLiteral("输出尺寸：%1 × %2 px")
            .arg(m_renderedImage.width())
            .arg(m_renderedImage.height()));
    }
}

void BeautifyDialog::onCopyClicked()
{
    if (m_renderedImage.isNull()) {
        return;
    }
    FlameshotDaemon::copyToClipboard(QPixmap::fromImage(m_renderedImage));
    close();
}

void BeautifyDialog::onPinClicked()
{
    if (m_renderedImage.isNull()) {
        return;
    }
    const QPixmap pm = QPixmap::fromImage(m_renderedImage);
    QRect geo = frameGeometry();
    geo.setSize(pm.size());
    FlameshotDaemon::createPin(pm, geo);
    GlassToast::showMessage(QStringLiteral("已将美化图贴在桌面"));
    close();
}

void BeautifyDialog::onSaveClicked()
{
    if (m_renderedImage.isNull()) {
        return;
    }
    const QPixmap pm = QPixmap::fromImage(m_renderedImage);
    if (saveToFilesystemGUI(pm)) {
        close();
    }
}

bool BeautifyDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_headerBar) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                m_draggingWindow = true;
                m_dragOffset =
                  me->globalPosition().toPoint() - frameGeometry().topLeft();
                return true;
            }
        } else if (event->type() == QEvent::MouseMove) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (m_draggingWindow && (me->buttons() & Qt::LeftButton)) {
                move(me->globalPosition().toPoint() - m_dragOffset);
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            m_draggingWindow = false;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void BeautifyDialog::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        onCopyClicked();
        event->accept();
        return;
    }
    if ((event->modifiers() & Qt::ControlModifier) &&
        event->key() == Qt::Key_S) {
        onSaveClicked();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void BeautifyDialog::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    LiquidGlass::applyWin11Backdrop(this, LiquidGlass::isDarkTheme(), true);
}

void BeautifyDialog::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    if (!p.isActive()) {
        return;
    }
    LiquidGlass::paintGlassWindowShell(
      p, QRectF(rect()), 14.0, LiquidGlass::currentPalette());
}
