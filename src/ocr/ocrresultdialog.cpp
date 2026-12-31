// SPDX-License-Identifier: GPL-3.0-or-later

#include "ocrresultdialog.h"
#include "core/flameshotdaemon.h"
#include "ocrformatter.h"
#include "rapidocrengine.h"
#include "utils/confighandler.h"
#include "utils/liquidglasstheme.h"
#include "utils/shortcutmatcher.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QShowEvent>
#include <QSizeGrip>
#include <QSplitter>
#include <QTextBlock>
#include <QTextCursor>
#include <QTimer>
#include <QToolTip>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace OcrInternal {

class OcrImageCanvas : public QWidget
{
    Q_OBJECT
public:
    explicit OcrImageCanvas(const QImage& image, QWidget* parent = nullptr)
      : QWidget(parent)
      , m_image(image)
    {
        setMouseTracking(true);
        setMinimumSize(180, 180);
    }

    void setLines(const QVector<OcrLine>& lines)
    {
        m_lines = lines;
        m_hoveredIndex = -1;
        update();
    }

    double zoomFactor() const { return m_zoom; }

    void setZoomFactor(double factor, const QPointF& anchor = QPointF())
    {
        const double clamped = std::clamp(factor, 0.2, 5.0);
        if (qFuzzyCompare(clamped, m_zoom) && m_hasCustomZoom) {
            return;
        }
        m_hasCustomZoom = true;
        const QPointF oldOrigin = imageOrigin();
        const double oldZoom = m_zoom;
        m_zoom = clamped;

        if (!anchor.isNull() && oldZoom > 0.0) {
            const QPointF imgPos = (anchor - oldOrigin) / oldZoom;
            const QPointF baseOrigin = centeredOriginForZoom(m_zoom);
            const QPointF targetOrigin = anchor - imgPos * m_zoom;
            m_panOffset = targetOrigin - baseOrigin;
        }
        emit zoomChanged(m_zoom);
        update();
    }

    void zoomBy(double multiplier)
    {
        setZoomFactor(m_zoom * multiplier, rect().center());
    }

    void setActualPixels()
    {
        m_hasCustomZoom = true;
        m_panOffset = QPointF(0.0, 0.0);
        m_zoom = 1.0;
        emit zoomChanged(m_zoom);
        update();
    }

    void fitToView()
    {
        if (m_image.isNull() || width() <= 24 || height() <= 24) {
            return;
        }
        const double availW = width() - 24.0;
        const double availH = height() - 24.0;
        const double sx = availW / m_image.width();
        const double sy = availH / m_image.height();
        m_zoom = std::clamp(std::min({ sx, sy, 1.0 }), 0.2, 5.0);
        m_panOffset = QPointF(0.0, 0.0);
        emit zoomChanged(m_zoom);
        update();
    }

signals:
    void zoomChanged(double zoom);
    void lineClicked(int index);

protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QWidget::resizeEvent(event);
        if (!m_hasCustomZoom) {
            fitToView();
        }
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);

        const auto pal = LiquidGlass::currentPalette();
        p.fillRect(
          rect(),
          pal.dark ? QColor(18, 22, 30, 155) : QColor(246, 248, 252, 165));

        if (m_image.isNull()) {
            return;
        }

        const QRectF target = imageRect();
        p.setPen(QPen(pal.cardBorder, 1.0));
        p.setBrush(pal.cardBg);
        p.drawRect(target.adjusted(-1, -1, 1, 1));
        p.drawImage(target, m_image);

        for (int i = 0; i < m_lines.size(); ++i) {
            const QRectF box = mapImageRectToWidget(m_lines.at(i).boundingBox);
            if (!box.isValid()) {
                continue;
            }
            const bool hovered = (i == m_hoveredIndex);
            QColor stroke = pal.accent;
            stroke.setAlpha(hovered ? 225 : 130);
            QColor fill = pal.accent;
            fill.setAlpha(hovered ? 56 : 22);
            p.setPen(QPen(stroke, hovered ? 1.5 : 1.0));
            p.setBrush(fill);
            p.drawRoundedRect(box, 2.0, 2.0);
        }
    }

    void wheelEvent(QWheelEvent* event) override
    {
        const double delta = event->angleDelta().y();
        if (qFuzzyIsNull(delta)) {
            event->ignore();
            return;
        }
        const double factor = delta > 0 ? 1.12 : (1.0 / 1.12);
        setZoomFactor(m_zoom * factor, event->position());
        event->accept();
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton) {
            m_dragging = true;
            m_movedDuringDrag = false;
            m_lastMousePos = event->position();
            setCursor(Qt::ClosedHandCursor);
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        const QPointF pos = event->position();
        if (m_dragging) {
            const QPointF delta = pos - m_lastMousePos;
            if (delta.manhattanLength() > 2.0) {
                m_movedDuringDrag = true;
            }
            m_panOffset += delta;
            m_lastMousePos = pos;
            update();
            event->accept();
            return;
        }

        int hit = -1;
        for (int i = 0; i < m_lines.size(); ++i) {
            if (mapImageRectToWidget(m_lines.at(i).boundingBox).contains(pos)) {
                hit = i;
                break;
            }
        }
        if (hit != m_hoveredIndex) {
            m_hoveredIndex = hit;
            if (hit >= 0) {
                setCursor(Qt::PointingHandCursor);
                QToolTip::showText(
                  event->globalPosition().toPoint(),
                  m_lines.at(hit).text,
                  this);
            } else {
                setCursor(Qt::OpenHandCursor);
                QToolTip::hideText();
            }
            update();
        }
        QWidget::mouseMoveEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && m_dragging) {
            m_dragging = false;
            setCursor(m_hoveredIndex >= 0 ? Qt::PointingHandCursor
                                          : Qt::OpenHandCursor);
            if (!m_movedDuringDrag && m_hoveredIndex >= 0) {
                emit lineClicked(m_hoveredIndex);
            }
            event->accept();
            return;
        }
        QWidget::mouseReleaseEvent(event);
    }

private:
    QPointF centeredOriginForZoom(double zoom) const
    {
        const double w = m_image.width() * zoom;
        const double h = m_image.height() * zoom;
        return QPointF((width() - w) * 0.5, (height() - h) * 0.5);
    }

    QPointF imageOrigin() const
    {
        return centeredOriginForZoom(m_zoom) + m_panOffset;
    }

    QRectF imageRect() const
    {
        const QPointF o = imageOrigin();
        return QRectF(o.x(),
                      o.y(),
                      m_image.width() * m_zoom,
                      m_image.height() * m_zoom);
    }

    QRectF mapImageRectToWidget(const QRectF& box) const
    {
        const QPointF o = imageOrigin();
        return QRectF(o.x() + box.x() * m_zoom,
                      o.y() + box.y() * m_zoom,
                      box.width() * m_zoom,
                      box.height() * m_zoom);
    }

    QImage m_image;
    QVector<OcrLine> m_lines;
    double m_zoom{ 1.0 };
    bool m_hasCustomZoom{ false };
    QPointF m_panOffset{ 0.0, 0.0 };
    bool m_dragging{ false };
    bool m_movedDuringDrag{ false };
    QPointF m_lastMousePos;
    int m_hoveredIndex{ -1 };
};

} // namespace OcrInternal

namespace {
QIcon makePinIcon(bool active)
{
    QPixmap pm(18, 18);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const auto pal = LiquidGlass::currentPalette();
    const QColor c = active ? pal.accent : pal.textSecondary;
    p.setPen(QPen(c, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(QPointF(11.0, 3.0), QPointF(15.0, 7.0));
    p.drawLine(QPointF(10.0, 4.0), QPointF(7.0, 7.0));
    p.drawLine(QPointF(14.0, 8.0), QPointF(11.0, 11.0));
    p.drawLine(QPointF(6.0, 6.0), QPointF(12.0, 12.0));
    p.drawLine(QPointF(9.0, 9.0), QPointF(3.5, 14.5));
    return QIcon(pm);
}

QIcon makeImageHeaderIcon(const QColor& ink)
{
    QPixmap pm(16, 16);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(ink, 1.3));
    p.drawRoundedRect(QRectF(2.0, 2.5, 12.0, 11.0), 2.0, 2.0);
    p.drawEllipse(QPointF(5.6, 6.2), 1.2, 1.2);
    p.drawPolyline(QPolygonF({ QPointF(3.0, 12.0),
                               QPointF(7.2, 8.2),
                               QPointF(10.0, 10.6),
                               QPointF(11.8, 9.0),
                               QPointF(13.5, 12.0) }));
    return QIcon(pm);
}

QIcon makeCopyIcon(const QColor& ink)
{
    QPixmap pm(16, 16);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(ink, 1.3));
    p.drawRoundedRect(QRectF(5.0, 2.5, 8.5, 9.5), 1.5, 1.5);
    p.drawLine(QPointF(3.0, 5.0), QPointF(3.0, 13.0));
    p.drawLine(QPointF(3.0, 13.0), QPointF(10.5, 13.0));
    return QIcon(pm);
}
} // namespace

OcrResultDialog::OcrResultDialog(RapidOcrEngine* engine,
                                 const QPixmap& sourcePixmap,
                                 const QString& initialProfile,
                                 OcrLayoutMode initialLayout,
                                 bool initialDirectCopy,
                                 bool autoStart,
                                 QWidget* parent)
  : QWidget(parent)
  , m_engine(engine)
  , m_sourcePixmap(sourcePixmap)
  , m_sourceImage(sourcePixmap.toImage())
  , m_currentProfile(initialProfile)
  , m_layoutMode(initialLayout)
  , m_directCopy(initialDirectCopy)
{
    setAttribute(Qt::WA_DeleteOnClose, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setWindowTitle(QStringLiteral("AuraPin - 文字识别"));
    resize(840, 540);
    setMinimumSize(620, 380);

    setupUi();

    if (m_engine) {
        connect(m_engine,
                &RapidOcrEngine::finished,
                this,
                &OcrResultDialog::onRecognitionFinished);
    }
    if (autoStart) {
        startRecognition();
    }
}

void OcrResultDialog::setupUi()
{
    const auto pal = LiquidGlass::currentPalette();
    const QString text = pal.textPrimary.name();
    const QString muted = pal.textSecondary.name();
    const QString divider = pal.divider.name(QColor::HexArgb);
    const QString hoverBg = pal.hoverBg.name(QColor::HexArgb);
    const QString pressBg = pal.pressedBg.name(QColor::HexArgb);
    const QString accent = pal.accent.name();
    const QString accentSoft = pal.accentSoft.name(QColor::HexArgb);
    const QString comboBg =
      pal.dark ? QStringLiteral("rgba(22, 26, 36, 185)")
               : QStringLiteral("rgba(255, 255, 255, 215)");
    const QString barTint =
      pal.dark ? QStringLiteral("rgba(255, 255, 255, 10)")
               : QStringLiteral("rgba(255, 255, 255, 95)");
    const QString subBarTint =
      pal.dark ? QStringLiteral("rgba(255, 255, 255, 6)")
               : QStringLiteral("rgba(255, 255, 255, 65)");

    setStyleSheet(
      QStringLiteral(
        "OcrResultDialog { background: transparent; }"
        "QPushButton { border: none; border-radius: 7px; padding: 4px 8px; "
        "color: %1; font-family: 'Microsoft YaHei UI', 'Segoe UI', sans-serif; "
        "font-size: 13px; background: transparent; }"
        "QPushButton:hover { background: %2; }"
        "QPushButton:pressed { background: %3; }"
        "QPlainTextEdit { border: none; background: transparent; color: %1; "
        "font-family: 'Microsoft YaHei UI', 'Segoe UI', sans-serif; "
        "font-size: 14px; selection-background-color: %4; }"
        "QComboBox { border: 1px solid rgba(15, 45, 95, 36); border-radius: 7px; "
        "padding: 4px 10px; background: rgba(255, 255, 255, 210); color: %1; min-width: 124px; }"
        "QComboBox:hover { border-color: %7; }"
        "QComboBox QAbstractItemView { background-color: #F8FBFF; color: %1; "
        "selection-background-color: %4; selection-color: %7; border: 1px solid rgba(15, 45, 95, 40); "
        "padding: 3px; }")
        .arg(text,
             hoverBg,
             pressBg,
             accentSoft,
             divider,
             comboBg,
             accent,
             pal.dark ? QStringLiteral("#232834") : QStringLiteral("#FFFFFF")));

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(1, 1, 1, 1);
    rootLayout->setSpacing(0);

    // 1. Top bar
    m_headerBar = new QWidget(this);
    m_headerBar->setObjectName(QStringLiteral("OcrHeaderBar"));
    m_headerBar->setFixedHeight(42);
    m_headerBar->setStyleSheet(
      QStringLiteral("QWidget#OcrHeaderBar { background: %1; "
                     "border-bottom: 1px solid %2; border-top-left-radius: 12px; "
                     "border-top-right-radius: 12px; }")
        .arg(barTint, divider));
    m_headerBar->installEventFilter(this);

    auto* headerLayout = new QHBoxLayout(m_headerBar);
    headerLayout->setContentsMargins(12, 0, 8, 0);
    headerLayout->setSpacing(4);

    m_layoutBtn = new QPushButton(QStringLiteral("T  排版  ▾"), m_headerBar);
    m_layoutBtn->setObjectName(QStringLiteral("OcrLayoutBtn"));
    m_layoutBtn->setToolTip(QStringLiteral("调整识别结果排版方式"));
    m_layoutBtn->setStyleSheet(
      QStringLiteral(
        "QPushButton#OcrLayoutBtn { border: none; border-radius: 7px; "
        "padding: 4px 10px; color: %1; font-size: 13px; background: transparent; }"
        "QPushButton#OcrLayoutBtn:hover { background: %2; }"
        "QPushButton#OcrLayoutBtn:pressed { background: %3; }"
        "QPushButton#OcrLayoutBtn::menu-indicator { image: none; width: 0px; }")
        .arg(text, hoverBg, pressBg));
    auto* layoutMenu = new QMenu(m_layoutBtn);
    layoutMenu->setStyleSheet(LiquidGlass::menuStyleSheet(pal));
    auto* layoutGroup = new QActionGroup(layoutMenu);
    layoutGroup->setExclusive(true);

    auto addLayoutAction = [&](const QString& label, OcrLayoutMode mode) {
        QAction* act = layoutMenu->addAction(label);
        act->setCheckable(true);
        act->setChecked(m_layoutMode == mode);
        layoutGroup->addAction(act);
        connect(act, &QAction::triggered, this, [this, mode]() {
            if (m_layoutMode != mode) {
                m_layoutMode = mode;
                emit layoutModeChanged(mode);
                applyFormattedResult();
            }
        });
    };
    addLayoutAction(QStringLiteral("保留原有换行"), OcrLayoutMode::PreserveLines);
    addLayoutAction(QStringLiteral("智能合并段落"), OcrLayoutMode::MergeParagraphs);
    addLayoutAction(QStringLiteral("去除多余空格"), OcrLayoutMode::StripSpaces);
    m_layoutBtn->setMenu(layoutMenu);

    m_settingsBtn = new QPushButton(QStringLiteral("⚙ 设置"), m_headerBar);
    connect(m_settingsBtn,
            &QPushButton::clicked,
            this,
            &OcrResultDialog::onSettingsClicked);

    m_pinBtn = new QPushButton(m_headerBar);
    m_pinBtn->setCheckable(true);
    m_pinBtn->setFixedSize(30, 30);
    m_pinBtn->setIcon(makePinIcon(false));
    m_pinBtn->setToolTip(QStringLiteral("窗口置顶"));
    connect(m_pinBtn,
            &QPushButton::toggled,
            this,
            &OcrResultDialog::onTogglePinClicked);

    m_minBtn = new QPushButton(QStringLiteral("—"), m_headerBar);
    m_minBtn->setFixedSize(30, 30);
    connect(m_minBtn, &QPushButton::clicked, this, &QWidget::showMinimized);

    m_maxBtn = new QPushButton(QStringLiteral("□"), m_headerBar);
    m_maxBtn->setFixedSize(30, 30);
    connect(m_maxBtn, &QPushButton::clicked, this, [this]() {
        if (isMaximized()) {
            showNormal();
        } else {
            showMaximized();
        }
    });

    m_closeBtn = new QPushButton(QStringLiteral("×"), m_headerBar);
    m_closeBtn->setFixedSize(30, 30);
    m_closeBtn->setStyleSheet(QStringLiteral(
      "QPushButton { font-size: 16px; border-radius: 6px; }"
      "QPushButton:hover { background: #E81123; color: #FFFFFF; }"));
    connect(m_closeBtn, &QPushButton::clicked, this, &QWidget::close);

    headerLayout->addWidget(m_layoutBtn);
    auto* ocrTag = new QLabel(QStringLiteral("OCR // OFFLINE HUD"), m_headerBar);
    ocrTag->setStyleSheet(
      QStringLiteral("color: %1; font-family: 'Consolas'; font-size: 10.5px; "
                     "font-weight: 600; padding-left: 8px;")
        .arg(accent));
    headerLayout->addWidget(ocrTag);
    headerLayout->addStretch();
    headerLayout->addWidget(m_settingsBtn);
    headerLayout->addWidget(m_pinBtn);
    headerLayout->addWidget(m_minBtn);
    headerLayout->addWidget(m_maxBtn);
    headerLayout->addWidget(m_closeBtn);
    rootLayout->addWidget(m_headerBar);

    // 2. Dual-pane splitter
    m_splitter = new QSplitter(Qt::Horizontal, this);
    m_splitter->setHandleWidth(1);
    m_splitter->setStyleSheet(
      QStringLiteral("QSplitter::handle { background: %1; }").arg(divider));

    // Left pane
    auto* leftPane = new QWidget(m_splitter);
    auto* leftLayout = new QVBoxLayout(leftPane);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(0);

    auto* leftHeader = new QWidget(leftPane);
    leftHeader->setObjectName(QStringLiteral("OcrLeftHeader"));
    leftHeader->setFixedHeight(36);
    leftHeader->setStyleSheet(
      QStringLiteral("QWidget#OcrLeftHeader { background: %1; "
                     "border-bottom: 1px solid %2; }")
        .arg(subBarTint, divider));
    auto* lhLayout = new QHBoxLayout(leftHeader);
    lhLayout->setContentsMargins(14, 0, 12, 0);
    lhLayout->setSpacing(6);
    auto* imgIconLbl = new QLabel(leftHeader);
    imgIconLbl->setPixmap(makeImageHeaderIcon(pal.textSecondary).pixmap(16, 16));
    auto* origTitle = new QLabel(QStringLiteral("原始图像"), leftHeader);
    origTitle->setStyleSheet(
      QStringLiteral("font-size: 13px; font-weight: 500; color: %1;").arg(text));
    lhLayout->addWidget(imgIconLbl);
    lhLayout->addWidget(origTitle);
    lhLayout->addStretch();
    leftLayout->addWidget(leftHeader);

    m_canvas = new OcrInternal::OcrImageCanvas(m_sourceImage, leftPane);
    leftLayout->addWidget(m_canvas, 1);

    auto* leftFooter = new QWidget(leftPane);
    leftFooter->setObjectName(QStringLiteral("OcrLeftFooter"));
    leftFooter->setFixedHeight(36);
    leftFooter->setStyleSheet(
      QStringLiteral("QWidget#OcrLeftFooter { background: %1; "
                     "border-top: 1px solid %2; }")
        .arg(subBarTint, divider));
    auto* lfLayout = new QHBoxLayout(leftFooter);
    lfLayout->setContentsMargins(14, 0, 12, 0);
    lfLayout->setSpacing(4);

    m_resolutionLabel = new QLabel(
      QStringLiteral("%1 × %2 px")
        .arg(m_sourceImage.width())
        .arg(m_sourceImage.height()),
      leftFooter);
    m_resolutionLabel->setStyleSheet(
      QStringLiteral("color: %1; font-size: 12px;").arg(muted));

    m_zoomOutBtn = new QPushButton(QStringLiteral("⊖"), leftFooter);
    m_zoomOutBtn->setFixedSize(26, 26);
    m_zoomOutBtn->setToolTip(QStringLiteral("缩小图像"));
    connect(m_zoomOutBtn, &QPushButton::clicked, this, [this]() {
        m_canvas->zoomBy(1.0 / 1.2);
    });

    m_zoomPctLabel = new QLabel(QStringLiteral("100%"), leftFooter);
    m_zoomPctLabel->setFixedWidth(40);
    m_zoomPctLabel->setAlignment(Qt::AlignCenter);
    m_zoomPctLabel->setStyleSheet(
      QStringLiteral("color: %1; font-size: 12px;").arg(muted));

    m_zoomInBtn = new QPushButton(QStringLiteral("⊕"), leftFooter);
    m_zoomInBtn->setFixedSize(26, 26);
    m_zoomInBtn->setToolTip(QStringLiteral("放大图像"));
    connect(m_zoomInBtn, &QPushButton::clicked, this, [this]() {
        m_canvas->zoomBy(1.2);
    });

    m_zoomOneToOneBtn = new QPushButton(QStringLiteral("1:1"), leftFooter);
    m_zoomOneToOneBtn->setFixedHeight(26);
    m_zoomOneToOneBtn->setToolTip(QStringLiteral("恢复原始像素大小"));
    connect(m_zoomOneToOneBtn,
            &QPushButton::clicked,
            m_canvas,
            &OcrInternal::OcrImageCanvas::setActualPixels);

    m_copyImageBtn = new QPushButton(leftFooter);
    m_copyImageBtn->setIcon(makeCopyIcon(pal.textSecondary));
    m_copyImageBtn->setFixedSize(28, 26);
    m_copyImageBtn->setToolTip(QStringLiteral("复制原始图像"));
    connect(m_copyImageBtn,
            &QPushButton::clicked,
            this,
            &OcrResultDialog::onCopyImageClicked);

    lfLayout->addWidget(m_resolutionLabel);
    lfLayout->addStretch();
    lfLayout->addWidget(m_zoomOutBtn);
    lfLayout->addWidget(m_zoomPctLabel);
    lfLayout->addWidget(m_zoomInBtn);
    lfLayout->addWidget(m_zoomOneToOneBtn);
    lfLayout->addWidget(m_copyImageBtn);
    leftLayout->addWidget(leftFooter);

    // Right pane
    auto* rightPane = new QWidget(m_splitter);
    auto* rightLayout = new QVBoxLayout(rightPane);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(0);

    auto* rightHeader = new QWidget(rightPane);
    rightHeader->setObjectName(QStringLiteral("OcrRightHeader"));
    rightHeader->setFixedHeight(36);
    rightHeader->setStyleSheet(
      QStringLiteral("QWidget#OcrRightHeader { background: %1; "
                     "border-bottom: 1px solid %2; }")
        .arg(subBarTint, divider));
    auto* rhLayout = new QHBoxLayout(rightHeader);
    rhLayout->setContentsMargins(16, 0, 12, 0);
    rhLayout->setSpacing(8);

    auto* resTitle = new QLabel(QStringLiteral("识别结果"), rightHeader);
    resTitle->setStyleSheet(
      QStringLiteral("font-size: 13px; font-weight: 500; color: %1;").arg(text));
    auto* editableTag = new QLabel(QStringLiteral("可编辑"), rightHeader);
    editableTag->setStyleSheet(
      QStringLiteral("font-size: 12px; color: %1;").arg(muted));

    m_copyTextBtn = new QPushButton(QStringLiteral("复制文本"), rightHeader);
    m_copyTextBtn->setIcon(makeCopyIcon(pal.textSecondary));
    connect(m_copyTextBtn,
            &QPushButton::clicked,
            this,
            &OcrResultDialog::onCopyTextClicked);

    auto* lanSendTextBtn =
      new QPushButton(QStringLiteral("发送到局域网"), rightHeader);
    connect(lanSendTextBtn, &QPushButton::clicked, this, [this]() {
        if (m_textEdit) {
            FlameshotDaemon::sendTextToLan(m_textEdit->toPlainText());
        }
    });

    rhLayout->addWidget(resTitle);
    rhLayout->addWidget(editableTag);
    rhLayout->addStretch();
    rhLayout->addWidget(lanSendTextBtn);
    rhLayout->addWidget(m_copyTextBtn);
    rightLayout->addWidget(rightHeader);

    m_progressBar = new QProgressBar(rightPane);
    m_progressBar->setFixedHeight(2);
    m_progressBar->setTextVisible(false);
    m_progressBar->setRange(0, 0);
    m_progressBar->setStyleSheet(
      QStringLiteral("QProgressBar { border: none; background: transparent; }"
                     "QProgressBar::chunk { background: %1; }")
        .arg(accent));
    rightLayout->addWidget(m_progressBar);

    m_textEdit = new QPlainTextEdit(rightPane);
    m_textEdit->setContentsMargins(0, 0, 0, 0);
    m_textEdit->setStyleSheet(
      QStringLiteral("QPlainTextEdit { padding: 12px 16px; border: none; "
                     "background: %1; color: %2; font-size: 14px; line-height: 1.5; }")
        .arg(pal.dark ? QStringLiteral("rgba(16, 20, 28, 120)")
                      : QStringLiteral("rgba(255, 255, 255, 130)"),
             text));
    m_textEdit->setPlaceholderText(QStringLiteral("正在识别图像中的文字..."));
    rightLayout->addWidget(m_textEdit, 1);

    m_splitter->addWidget(leftPane);
    m_splitter->addWidget(rightPane);
    m_splitter->setStretchFactor(0, 48);
    m_splitter->setStretchFactor(1, 52);
    m_splitter->setSizes({ 395, 445 });
    rootLayout->addWidget(m_splitter, 1);

    connect(m_canvas,
            &OcrInternal::OcrImageCanvas::zoomChanged,
            this,
            [this](double z) {
                m_zoomPctLabel->setText(
                  QStringLiteral("%1%").arg(qRound(z * 100.0)));
            });
    connect(m_canvas,
            &OcrInternal::OcrImageCanvas::lineClicked,
            this,
            &OcrResultDialog::highlightLineInEditor);

    // 3. Bottom status & action bar
    auto* bottomBar = new QWidget(this);
    bottomBar->setObjectName(QStringLiteral("OcrBottomBar"));
    bottomBar->setFixedHeight(44);
    bottomBar->setStyleSheet(
      QStringLiteral("QWidget#OcrBottomBar { background: %1; "
                     "border-top: 1px solid %2; border-bottom-left-radius: 12px; "
                     "border-bottom-right-radius: 12px; }")
        .arg(barTint, divider));
    auto* bLayout = new QHBoxLayout(bottomBar);
    bLayout->setContentsMargins(14, 0, 8, 0);
    bLayout->setSpacing(10);

    m_statusIconLabel = new QLabel(QStringLiteral("●"), bottomBar);
    m_statusIconLabel->setStyleSheet(
      QStringLiteral("color: %1; font-size: 13px;").arg(accent));
    m_statusTextLabel = new QLabel(QStringLiteral("正在初始化 OCR..."), bottomBar);
    m_statusTextLabel->setStyleSheet(
      QStringLiteral("color: %1; font-size: 12.5px;").arg(text));

    m_directCopyCheck = new QCheckBox(QStringLiteral("下次直接复制"), bottomBar);
    m_directCopyCheck->setChecked(m_directCopy);
    m_directCopyCheck->setStyleSheet(
      QStringLiteral(
        "QCheckBox { color: %1; font-size: 12.5px; spacing: 6px; }"
        "QCheckBox::indicator { width: 16px; height: 16px; border-radius: 8px; "
        "border: 1.5px solid %2; background: transparent; }"
        "QCheckBox::indicator:checked { border-color: %3; background: %3; }")
        .arg(muted, divider, accent));
    connect(m_directCopyCheck, &QCheckBox::toggled, this, [this](bool on) {
        m_directCopy = on;
        emit directCopyChanged(on);
    });

    auto* langLbl = new QLabel(QStringLiteral("识别语言"), bottomBar);
    langLbl->setStyleSheet(
      QStringLiteral("color: %1; font-size: 12.5px;").arg(muted));

    m_languageCombo = new QComboBox(bottomBar);
    LiquidGlass::styleComboBox(m_languageCombo);
    if (m_engine) {
        const auto profiles = m_engine->availableProfiles();
        for (const auto& p : profiles) {
            m_languageCombo->addItem(p.name);
        }
    }
    if (m_languageCombo->count() == 0) {
        m_languageCombo->addItem(QStringLiteral("简体中文(V4)"));
    }
    const int initIdx = m_languageCombo->findText(m_currentProfile);
    if (initIdx >= 0) {
        m_languageCombo->setCurrentIndex(initIdx);
    } else {
        m_currentProfile = m_languageCombo->currentText();
    }
    connect(m_languageCombo,
            qOverload<int>(&QComboBox::currentIndexChanged),
            this,
            &OcrResultDialog::onLanguageChanged);

    auto* grip = new QSizeGrip(bottomBar);
    grip->setFixedSize(14, 14);

    bLayout->addWidget(m_statusIconLabel);
    bLayout->addWidget(m_statusTextLabel);
    bLayout->addStretch();
    bLayout->addWidget(m_directCopyCheck);
    bLayout->addWidget(langLbl);
    bLayout->addWidget(m_languageCombo);
    bLayout->addWidget(grip, 0, Qt::AlignBottom);
    rootLayout->addWidget(bottomBar);
}

void OcrResultDialog::startRecognition()
{
    if (!m_engine) {
        setStatus(QStringLiteral("OCR 引擎不可用"), QColor(217, 48, 37), false);
        return;
    }
    m_lastResult = OcrResult{};
    m_canvas->setLines({});
    m_textEdit->clear();
    setStatus(QStringLiteral("正在识别文字..."), QColor(43, 125, 233), true);
    m_activeReqId = m_engine->recognize(m_sourceImage, m_currentProfile);
}

void OcrResultDialog::setInitialResult(const OcrResult& result)
{
    m_activeReqId = 0;
    m_lastResult = result;
    m_canvas->setLines(result.lines);
    if (!result.ok) {
        setStatus(result.errorMessage, QColor(217, 48, 37), false);
        m_textEdit->setPlaceholderText(result.errorMessage);
        return;
    }
    if (result.lines.isEmpty()) {
        setStatus(QStringLiteral("未检测到文字"), QColor(214, 138, 0), false);
        m_textEdit->setPlaceholderText(QStringLiteral("图像中未检测到可识别文本"));
        return;
    }
    applyFormattedResult();
    setStatus(
      QStringLiteral("识别完成（%1 行）").arg(result.lines.size()),
      QColor(30, 168, 97),
      false);
}

void OcrResultDialog::onRecognitionFinished(quint64 requestId,
                                            const OcrResult& result)
{
    if (requestId != m_activeReqId) {
        return;
    }
    m_activeReqId = 0;
    m_lastResult = result;
    m_canvas->setLines(result.lines);

    if (!result.ok) {
        setStatus(result.errorMessage, QColor(217, 48, 37), false);
        m_textEdit->setPlaceholderText(result.errorMessage);
        return;
    }
    if (result.lines.isEmpty()) {
        setStatus(QStringLiteral("未检测到文字"), QColor(214, 138, 0), false);
        m_textEdit->clear();
        m_textEdit->setPlaceholderText(QStringLiteral("图像中未检测到可识别文本"));
        return;
    }
    applyFormattedResult();
    setStatus(
      QStringLiteral("识别完成（%1 行）").arg(result.lines.size()),
      QColor(30, 168, 97),
      false);
}

void OcrResultDialog::applyFormattedResult()
{
    if (!m_lastResult.ok || m_lastResult.lines.isEmpty()) {
        return;
    }
    m_textEdit->setPlainText(
      OcrFormatter::formatText(m_lastResult.lines, m_layoutMode));
}

void OcrResultDialog::setStatus(const QString& text,
                                const QColor& accentColor,
                                bool busy)
{
    m_progressBar->setVisible(busy);
    m_statusIconLabel->setText(busy ? QStringLiteral("●")
                                    : QStringLiteral("✓"));
    if (accentColor == QColor(217, 48, 37)) {
        m_statusIconLabel->setText(QStringLiteral("✕"));
    } else if (accentColor == QColor(214, 138, 0)) {
        m_statusIconLabel->setText(QStringLiteral("!"));
    }
    m_statusIconLabel->setStyleSheet(
      QStringLiteral("color: %1; font-size: 13px; font-weight: bold;")
        .arg(accentColor.name()));
    m_statusTextLabel->setText(text);
}

void OcrResultDialog::highlightLineInEditor(int lineIndex)
{
    if (lineIndex < 0 || lineIndex >= m_lastResult.lines.size()) {
        return;
    }
    const QString target = m_lastResult.lines.at(lineIndex).text;
    const QString fullText = m_textEdit->toPlainText();
    const int pos = fullText.indexOf(target);
    if (pos < 0) {
        return;
    }
    QTextCursor cur = m_textEdit->textCursor();
    cur.setPosition(pos);
    cur.setPosition(pos + target.size(), QTextCursor::KeepAnchor);
    m_textEdit->setTextCursor(cur);
    m_textEdit->ensureCursorVisible();
    m_textEdit->setFocus();
}

void OcrResultDialog::onCopyTextClicked()
{
    const QString txt = m_textEdit->toPlainText();
    if (txt.isEmpty()) {
        return;
    }
    QApplication::clipboard()->setText(txt);
    m_copyTextBtn->setText(QStringLiteral("已复制 ✓"));
    if (!m_copyResetScheduled) {
        m_copyResetScheduled = true;
        QTimer::singleShot(1500, this, [this]() {
            m_copyResetScheduled = false;
            m_copyTextBtn->setText(QStringLiteral("复制文本"));
        });
    }
}

void OcrResultDialog::onCopyImageClicked()
{
    if (!m_sourcePixmap.isNull()) {
        QApplication::clipboard()->setPixmap(m_sourcePixmap);
        setStatus(QStringLiteral("已复制原始图像到剪贴板"),
                  QColor(30, 168, 97),
                  false);
    }
}

void OcrResultDialog::onTogglePinClicked(bool checked)
{
    m_pinBtn->setIcon(makePinIcon(checked));
    setWindowFlag(Qt::WindowStaysOnTopHint, checked);
    show();
}

void OcrResultDialog::onLanguageChanged(int index)
{
    if (index < 0) {
        return;
    }
    const QString nextProfile = m_languageCombo->itemText(index);
    if (nextProfile.isEmpty() || nextProfile == m_currentProfile) {
        return;
    }
    m_currentProfile = nextProfile;
    emit languageChanged(m_currentProfile);
    startRecognition();
}

void OcrResultDialog::onSettingsClicked()
{
    const QString enginePath =
      m_engine ? m_engine->engineExecutablePath() : QStringLiteral("未初始化");
    const bool ready = m_engine && m_engine->isEngineAvailable();
    const QString ocrKey = ShortcutMatcher::displayLabel(
      ConfigHandler().shortcut(QStringLiteral("TYPE_OCR")));
    QMessageBox::information(
      this,
      QStringLiteral("本地 OCR 引擎设置"),
      QStringLiteral("引擎：RapidOCR-json (PP-OCRv4 离线模型)\n"
                     "状态：%1\n"
                     "路径：%2\n"
                     "快捷键：在截图或贴图上按 %3\n\n"
                     "勾选右下角“下次直接复制”后，触发 OCR 将静默识别并直接复制到剪贴板，不弹窗。")
        .arg(ready ? QStringLiteral("已就绪") : QStringLiteral("未找到可执行文件"),
             enginePath,
             ocrKey));
}

bool OcrResultDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_headerBar) {
        if (event->type() == QEvent::MouseButtonDblClick) {
            if (isMaximized()) {
                showNormal();
            } else {
                showMaximized();
            }
            return true;
        }
        if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton && !isMaximized()) {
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

void OcrResultDialog::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void OcrResultDialog::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    LiquidGlass::applyWin11Backdrop(this, LiquidGlass::isDarkTheme(), true);
}

void OcrResultDialog::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    if (!p.isActive()) {
        return;
    }
    LiquidGlass::paintGlassWindowShell(
      p,
      QRectF(rect()),
      isMaximized() ? 0.0 : 8.0,
      LiquidGlass::currentPalette());
}

#include "ocrresultdialog.moc"
