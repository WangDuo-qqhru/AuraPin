// SPDX-License-Identifier: GPL-3.0-or-later

#include "textpinwidget.h"
#include "clipboardpinmanager.h"
#include "utils/liquidglasstheme.h"
#ifndef AURAPIN_PIN_TEST_ONLY
#include "core/flameshotdaemon.h"
#include "utils/confighandler.h"
#endif

#include <QApplication>
#include <QClipboard>
#include <QFontMetrics>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QShortcut>
#include <QSizeGrip>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QWindow>
#include <algorithm>

TextPinWidget::TextPinWidget(const QString& text, QWidget* parent)
  : QWidget(parent)
{
    setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                   Qt::Tool);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose);
    setFocusPolicy(Qt::StrongFocus);
    setWindowTitle(QStringLiteral("AuraPin 文本贴图"));

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(10, 10, 10, 10);

    m_card = new QFrame(this);
    m_card->setObjectName(QStringLiteral("TextPinCard"));
    auto* shadow = new QGraphicsDropShadowEffect(m_card);
    shadow->setBlurRadius(18);
    shadow->setOffset(0, 3);
    shadow->setColor(QColor(0, 0, 0, 58));
    m_card->setGraphicsEffect(shadow);

    auto* cardLayout = new QVBoxLayout(m_card);
    cardLayout->setContentsMargins(10, 6, 10, 6);
    cardLayout->setSpacing(4);

    // Compact draggable header
    m_header = new QWidget(m_card);
    m_header->setFixedHeight(26);
    m_header->setCursor(Qt::SizeAllCursor);
    m_header->installEventFilter(this);

    auto* headerLayout = new QHBoxLayout(m_header);
    headerLayout->setContentsMargins(2, 0, 0, 0);
    headerLayout->setSpacing(4);

    const auto pal = LiquidGlass::currentPalette();
    auto* titleLabel = new QLabel(QStringLiteral("文本便签"), m_header);
    titleLabel->setStyleSheet(
      QStringLiteral(
        "color: %1; font-family: 'Microsoft YaHei UI'; font-size: 11px;")
        .arg(pal.textSecondary.name()));

    auto* copyBtn = new QPushButton(QStringLiteral("复制"), m_header);
    copyBtn->setFocusPolicy(Qt::NoFocus);
    copyBtn->setCursor(Qt::PointingHandCursor);
    copyBtn->setFixedHeight(22);
    copyBtn->setStyleSheet(
      QStringLiteral(
        "QPushButton {"
        "  border: none; border-radius: 5px; background: %1;"
        "  color: %2; font-family: 'Microsoft YaHei UI'; font-size: 11px;"
        "  padding: 0 8px;"
        "}"
        "QPushButton:hover { background: %3; color: %4; }")
        .arg(pal.hoverBg.name(QColor::HexArgb),
             pal.textPrimary.name(),
             pal.accentSoft.name(QColor::HexArgb),
             pal.accent.name()));
    connect(copyBtn, &QPushButton::clicked, this, [this]() {
        QApplication::clipboard()->setText(m_editor->toPlainText());
    });

    auto* closeBtn = new QPushButton(QStringLiteral("×"), m_header);
    closeBtn->setFocusPolicy(Qt::NoFocus);
    closeBtn->setCursor(Qt::PointingHandCursor);
    closeBtn->setFixedSize(22, 22);
    closeBtn->setStyleSheet(
      QStringLiteral(
        "QPushButton {"
        "  border: none; border-radius: 5px; background: transparent;"
        "  color: %1; font-size: 14px;"
        "}"
        "QPushButton:hover { background: rgba(217, 48, 37, 40); color: #E5484D; }")
        .arg(pal.textSecondary.name()));
    connect(closeBtn, &QPushButton::clicked, this, &QWidget::close);

    headerLayout->addWidget(titleLabel);
    headerLayout->addStretch();
    headerLayout->addWidget(copyBtn);
    headerLayout->addWidget(closeBtn);
    cardLayout->addWidget(m_header);

    m_editor = new QPlainTextEdit(text, m_card);
    m_editor->setReadOnly(true);
    m_editor->setFrameStyle(QFrame::NoFrame);
    m_editor->setContextMenuPolicy(Qt::CustomContextMenu);
    m_editor->setStyleSheet(
      QStringLiteral(
        "QPlainTextEdit {"
        "  background: transparent;"
        "  color: %1;"
        "  selection-background-color: %2;"
        "  selection-color: %1;"
        "}")
        .arg(pal.textPrimary.name(), pal.accentSoft.name(QColor::HexArgb)));
    applyFontSize(m_fontPointSize);
    connect(m_editor,
            &QWidget::customContextMenuRequested,
            this,
            [this](const QPoint& p) {
                showContextMenu(mapFromGlobal(m_editor->mapToGlobal(p)));
            });
    cardLayout->addWidget(m_editor, 1);

    // Bottom corner size grip
    auto* bottomRow = new QHBoxLayout();
    bottomRow->setContentsMargins(0, 0, 0, 0);
    auto* tipLabel = new QLabel(
      QStringLiteral("Ctrl+滚轮调字号 · Alt+滚轮调透明"), m_card);
    tipLabel->setStyleSheet(
      QStringLiteral(
        "color: %1; font-family: 'Microsoft YaHei UI'; font-size: 10px;")
        .arg(pal.textSecondary.name()));
    auto* grip = new QSizeGrip(m_card);
    grip->setFixedSize(12, 12);
    bottomRow->addWidget(tipLabel);
    bottomRow->addStretch();
    bottomRow->addWidget(grip, 0, Qt::AlignBottom | Qt::AlignRight);
    cardLayout->addLayout(bottomRow);

    outerLayout->addWidget(m_card);

    // Compute smart initial size based on text content
    QFontMetrics fm(m_editor->font());
    const QStringList lines = text.split('\n');
    int maxLineW = 200;
    for (int i = 0; i < std::min<int>(lines.size(), 40); ++i) {
        maxLineW = std::max(maxLineW, fm.horizontalAdvance(lines[i]));
    }
    const int contentW = qBound(260, maxLineW + 48, 520);
    const int estLines =
      std::max<int>(lines.size(), (maxLineW / std::max(1, contentW - 40)) + 1);
    const int contentH =
      qBound(120, estLines * (fm.lineSpacing() + 2) + 74, 380);
    resize(contentW + 20, contentH + 20);

    updateCardBorder(false);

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
            &TextPinWidget::showContextMenu);
}

void TextPinWidget::applyFontSize(int pt)
{
    m_fontPointSize = qBound(8, pt, 26);
    QFont f(QStringLiteral("Microsoft YaHei UI"), m_fontPointSize);
    m_editor->setFont(f);
}

void TextPinWidget::updateCardBorder(bool hovered)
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
        "QFrame#TextPinCard {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 %1, stop:1 %2);"
        "  border: %3;"
        "  border-radius: 12px;"
        "}")
        .arg(pal.windowFillTop.name(QColor::HexArgb),
             pal.windowFillBottom.name(QColor::HexArgb),
             border));
}

bool TextPinWidget::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_header && event->type() == QEvent::MouseButtonPress) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::LeftButton) {
            if (QWindow* win = windowHandle()) {
                win->startSystemMove();
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void TextPinWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        if (QWindow* win = windowHandle()) {
            win->startSystemMove();
            return;
        }
    }
    QWidget::mousePressEvent(event);
}

void TextPinWidget::wheelEvent(QWheelEvent* event)
{
    const int dy = event->angleDelta().y();
    if (dy != 0) {
        if (event->modifiers() & Qt::ControlModifier) {
            applyFontSize(m_fontPointSize + (dy > 0 ? 1 : -1));
            event->accept();
            return;
        }
        if (event->modifiers() & Qt::AltModifier) {
            m_opacity = qBound(0.2, m_opacity + (dy > 0 ? 0.08 : -0.08), 1.0);
            setWindowOpacity(m_opacity);
            event->accept();
            return;
        }
    }
    QWidget::wheelEvent(event);
}

void TextPinWidget::enterEvent(QEnterEvent*)
{
    updateCardBorder(true);
}

void TextPinWidget::leaveEvent(QEvent*)
{
    updateCardBorder(false);
}

void TextPinWidget::showContextMenu(const QPoint& pos)
{
    QMenu menu(this);
    menu.setStyleSheet(LiquidGlass::menuStyleSheet(LiquidGlass::currentPalette()));
    LiquidGlass::prepareMenuForPopup(&menu);
    QAction* copyAllAct = menu.addAction(QStringLiteral("复制全部文本"));
#ifndef AURAPIN_PIN_TEST_ONLY
    QAction* lanSendAct = menu.addAction(QStringLiteral("发送到局域网设备..."));
#endif
    QAction* editableAct = menu.addAction(QStringLiteral("允许编辑"));
    editableAct->setCheckable(true);
    editableAct->setChecked(!m_editor->isReadOnly());

    QAction* wrapAct = menu.addAction(QStringLiteral("自动换行"));
    wrapAct->setCheckable(true);
    wrapAct->setChecked(m_editor->lineWrapMode() ==
                        QPlainTextEdit::WidgetWidth);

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
    if (chosen == copyAllAct) {
        QApplication::clipboard()->setText(m_editor->toPlainText());
#ifndef AURAPIN_PIN_TEST_ONLY
    } else if (chosen == lanSendAct) {
        FlameshotDaemon::sendTextToLan(m_editor->toPlainText());
#endif
    } else if (chosen == editableAct) {
        m_editor->setReadOnly(!editableAct->isChecked());
    } else if (chosen == wrapAct) {
        m_editor->setLineWrapMode(wrapAct->isChecked()
                                    ? QPlainTextEdit::WidgetWidth
                                    : QPlainTextEdit::NoWrap);
    } else if (chosen == topAct) {
        ClipboardPinManager::toggleAlwaysOnTop(this);
    } else if (chosen == ctAct) {
        ClipboardPinManager::setWindowClickThrough(
          this, !ClipboardPinManager::isWindowClickThrough(this));
    } else if (chosen == closeAct) {
        close();
    }
}
