// SPDX-License-Identifier: GPL-3.0-or-later

#include "filepinwidget.h"
#include "clipboardpinmanager.h"
#include "utils/liquidglasstheme.h"
#ifndef AURAPIN_PIN_TEST_ONLY
#include "utils/confighandler.h"
#endif

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QDrag>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QProcess>
#include <QShortcut>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QWindow>

FilePinWidget::FilePinWidget(const QStringList& filePaths, QWidget* parent)
  : QWidget(parent)
  , m_filePaths(filePaths)
{
    setWindowFlags(Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint |
                   Qt::Tool);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose);
    setFocusPolicy(Qt::StrongFocus);
    setWindowTitle(QStringLiteral("AuraPin 文件贴图"));

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(10, 10, 10, 10);

    m_card = new QFrame(this);
    m_card->setObjectName(QStringLiteral("FilePinCard"));
    auto* shadow = new QGraphicsDropShadowEffect(m_card);
    shadow->setBlurRadius(18);
    shadow->setOffset(0, 3);
    shadow->setColor(QColor(0, 0, 0, 58));
    m_card->setGraphicsEffect(shadow);

    auto* rowLayout = new QHBoxLayout(m_card);
    rowLayout->setContentsMargins(14, 12, 16, 12);
    rowLayout->setSpacing(12);

    const QString primaryPath =
      m_filePaths.isEmpty() ? QString() : m_filePaths.first();
    QFileInfo primaryInfo(primaryPath);

    QFileIconProvider iconProvider;
    QIcon fileIcon = iconProvider.icon(primaryInfo);
    QPixmap iconPix = fileIcon.pixmap(44, 44);

    m_iconLabel = new QLabel(m_card);
    m_iconLabel->setFixedSize(46, 46);
    m_iconLabel->setAlignment(Qt::AlignCenter);
    m_iconLabel->setPixmap(iconPix);
    m_iconLabel->setCursor(Qt::OpenHandCursor);
    m_iconLabel->setToolTip(QStringLiteral("按住图标可拖拽文件到其他应用"));
    m_iconLabel->installEventFilter(this);
    rowLayout->addWidget(m_iconLabel);

    auto* infoLayout = new QVBoxLayout();
    infoLayout->setContentsMargins(0, 2, 0, 2);
    infoLayout->setSpacing(3);

    QString titleText = primaryInfo.fileName();
    if (titleText.isEmpty()) {
        titleText = primaryPath;
    }
    if (m_filePaths.size() > 1) {
        titleText = QStringLiteral("%1 等 %2 项")
                      .arg(titleText)
                      .arg(m_filePaths.size());
    }

    QString sizeText;
    if (m_filePaths.size() == 1) {
        sizeText = primaryInfo.isDir()
                     ? QStringLiteral("文件夹")
                     : ClipboardPinManager::formatFileSize(primaryInfo.size());
    } else {
        qint64 totalBytes = 0;
        for (const QString& p : m_filePaths) {
            QFileInfo fi(p);
            if (!fi.isDir()) {
                totalBytes += fi.size();
            }
        }
        sizeText = QStringLiteral("共 %1").arg(
          ClipboardPinManager::formatFileSize(totalBytes));
    }

    const auto pal = LiquidGlass::currentPalette();
    auto* titleLabel = new QLabel(titleText, m_card);
    titleLabel->setStyleSheet(
      QStringLiteral(
        "color: %1; font-family: 'Microsoft YaHei UI';"
        "font-size: 14px; font-weight: 600;")
        .arg(pal.textPrimary.name()));
    titleLabel->setMaximumWidth(250);
    titleLabel->setTextFormat(Qt::PlainText);

    auto* sizeLabel = new QLabel(sizeText, m_card);
    sizeLabel->setStyleSheet(
      QStringLiteral(
        "color: %1; font-family: 'Microsoft YaHei UI'; font-size: 12px;")
        .arg(pal.textSecondary.name()));

    infoLayout->addWidget(titleLabel);
    infoLayout->addWidget(sizeLabel);
    rowLayout->addLayout(infoLayout, 1);

    outerLayout->addWidget(m_card);
    m_card->setMinimumWidth(260);
    m_card->setMaximumWidth(350);
    setToolTip(m_filePaths.join(QStringLiteral("\n")) +
               QStringLiteral("\n双击打开，拖动图标可拖出文件"));

    updateCardBorder(false);
    adjustSize();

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
            &FilePinWidget::showContextMenu);
}

void FilePinWidget::updateCardBorder(bool hovered)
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
        "QFrame#FilePinCard {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 %1, stop:1 %2);"
        "  border: %3;"
        "  border-radius: 12px;"
        "}")
        .arg(pal.windowFillTop.name(QColor::HexArgb),
             pal.windowFillBottom.name(QColor::HexArgb),
             border));
}

bool FilePinWidget::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_iconLabel) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                m_iconDragStart = me->pos();
                return true;
            }
        } else if (event->type() == QEvent::MouseMove) {
            auto* me = static_cast<QMouseEvent*>(event);
            if ((me->buttons() & Qt::LeftButton) &&
                (me->pos() - m_iconDragStart).manhattanLength() >=
                  QApplication::startDragDistance() &&
                !m_filePaths.isEmpty()) {
                auto* drag = new QDrag(this);
                auto* mime = new QMimeData();
                QList<QUrl> urls;
                for (const QString& p : m_filePaths) {
                    urls.append(QUrl::fromLocalFile(p));
                }
                mime->setUrls(urls);
                drag->setMimeData(mime);
                const QPixmap pm = m_iconLabel->pixmap();
                if (!pm.isNull()) {
                    drag->setPixmap(pm);
                    drag->setHotSpot(QPoint(pm.width() / 2, pm.height() / 2));
                }
                drag->exec(Qt::CopyAction | Qt::MoveAction);
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void FilePinWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        if (QWindow* win = windowHandle()) {
            win->startSystemMove();
            return;
        }
    }
    QWidget::mousePressEvent(event);
}

void FilePinWidget::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        openPrimaryFile();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void FilePinWidget::wheelEvent(QWheelEvent* event)
{
    const int dy = event->angleDelta().y();
    if (dy != 0) {
        m_opacity = qBound(0.2, m_opacity + (dy > 0 ? 0.08 : -0.08), 1.0);
        setWindowOpacity(m_opacity);
    }
    event->accept();
}

void FilePinWidget::enterEvent(QEnterEvent*)
{
    updateCardBorder(true);
}

void FilePinWidget::leaveEvent(QEvent*)
{
    updateCardBorder(false);
}

void FilePinWidget::openPrimaryFile()
{
    if (m_filePaths.isEmpty()) {
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_filePaths.first()));
}

void FilePinWidget::revealInExplorer()
{
    if (m_filePaths.isEmpty()) {
        return;
    }
#ifdef Q_OS_WIN
    const QString nativePath = QDir::toNativeSeparators(m_filePaths.first());
    QProcess::startDetached(
      QStringLiteral("explorer.exe"),
      { QStringLiteral("/select,"), nativePath });
#else
    QDesktopServices::openUrl(
      QUrl::fromLocalFile(QFileInfo(m_filePaths.first()).absolutePath()));
#endif
}

void FilePinWidget::copyFilesToClipboard()
{
    if (m_filePaths.isEmpty()) {
        return;
    }
    auto* mime = new QMimeData();
    QList<QUrl> urls;
    for (const QString& p : m_filePaths) {
        urls.append(QUrl::fromLocalFile(p));
    }
    mime->setUrls(urls);
    QApplication::clipboard()->setMimeData(mime);
}

void FilePinWidget::showContextMenu(const QPoint& pos)
{
    QMenu menu(this);
    menu.setStyleSheet(LiquidGlass::menuStyleSheet(LiquidGlass::currentPalette()));
    QAction* openAct = menu.addAction(QStringLiteral("打开文件"));
    QAction* revealAct = menu.addAction(QStringLiteral("在资源管理器中显示"));
    menu.addSeparator();
    QAction* copyFileAct = menu.addAction(QStringLiteral("复制文件"));
    QAction* copyPathAct = menu.addAction(QStringLiteral("复制路径"));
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
    if (chosen == openAct) {
        openPrimaryFile();
    } else if (chosen == revealAct) {
        revealInExplorer();
    } else if (chosen == copyFileAct) {
        copyFilesToClipboard();
    } else if (chosen == copyPathAct) {
        QApplication::clipboard()->setText(
          m_filePaths.join(QStringLiteral("\n")));
    } else if (chosen == topAct) {
        ClipboardPinManager::toggleAlwaysOnTop(this);
    } else if (chosen == ctAct) {
        ClipboardPinManager::setWindowClickThrough(
          this, !ClipboardPinManager::isWindowClickThrough(this));
    } else if (chosen == closeAct) {
        close();
    }
}
