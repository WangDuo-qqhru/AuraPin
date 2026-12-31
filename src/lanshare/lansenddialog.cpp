// SPDX-License-Identifier: GPL-3.0-or-later

#include "lansenddialog.h"
#include "lanshareconfig.h"
#include "lanshareservice.h"
#include "utils/liquidglasstheme.h"
#include "widgets/glasstoast.h"

#include <QApplication>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <algorithm>

LanSendDialog::LanSendDialog(LanShareService* service, QWidget* parent)
  : QWidget(parent)
  , m_service(service)
{
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                   Qt::Dialog);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose);
    setFixedWidth(468);

    setupUi();

    if (m_service) {
        connect(m_service,
                &LanShareService::peerDiscovered,
                this,
                &LanSendDialog::onPeerDiscovered);
        connect(m_service,
                &LanShareService::sendFinished,
                this,
                &LanSendDialog::onSendFinished);
    }
}

void LanSendDialog::setupUi()
{
    const auto pal = LiquidGlass::currentPalette();
    const QString text = pal.textPrimary.name();
    const QString muted = pal.textSecondary.name();
    const QString accent = pal.accent.name();
    const QString border = pal.cardBorder.name(QColor::HexArgb);
    const QString soft = pal.accentSoft.name(QColor::HexArgb);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 16);
    root->setSpacing(10);

    // 1. 顶栏（可拖拽）
    m_dragHeader = new QWidget(this);
    m_dragHeader->setCursor(Qt::SizeAllCursor);
    m_dragHeader->installEventFilter(this);
    auto* hLay = new QHBoxLayout(m_dragHeader);
    hLay->setContentsMargins(2, 0, 0, 0);
    hLay->setSpacing(8);

    auto* titleLbl = new QLabel(QStringLiteral("局域网跨电脑快传"), m_dragHeader);
    titleLbl->setStyleSheet(
      QStringLiteral("font-family: 'Microsoft YaHei UI'; font-size: 15px; "
                     "font-weight: 700; color: %1;")
        .arg(text));

    m_selfInfoLabel = new QLabel(m_dragHeader);
    m_selfInfoLabel->setStyleSheet(
      QStringLiteral("font-family: 'Consolas'; font-size: 10.5px; font-weight: 600; "
                     "color: %1; background: %2; border: 1px solid %3; "
                     "border-radius: 5px; padding: 2px 7px;")
        .arg(accent, soft, border));

    auto* closeBtn = new QPushButton(QStringLiteral("×"), m_dragHeader);
    closeBtn->setFixedSize(26, 26);
    closeBtn->setCursor(Qt::PointingHandCursor);
    closeBtn->setStyleSheet(
      QStringLiteral("QPushButton { border: none; border-radius: 6px; "
                     "background: transparent; color: %1; font-size: 16px; }"
                     "QPushButton:hover { background: #FF2A85; color: #FFFFFF; }")
        .arg(text));
    connect(closeBtn, &QPushButton::clicked, this, &QWidget::close);

    hLay->addWidget(titleLbl);
    hLay->addStretch();
    hLay->addWidget(m_selfInfoLabel);
    hLay->addWidget(closeBtn);
    root->addWidget(m_dragHeader);

    // 2. 上半区：发什么
    auto* contentCard = new QFrame(this);
    contentCard->setStyleSheet(
      QStringLiteral("QFrame { background: rgba(255, 255, 255, 165); "
                     "border: 1px solid %1; border-radius: 10px; }")
        .arg(border));
    auto* cLay = new QVBoxLayout(contentCard);
    cLay->setContentsMargins(10, 8, 10, 8);
    cLay->setSpacing(6);

    auto* cTop = new QHBoxLayout();
    auto* cTitle = new QLabel(QStringLiteral("发送内容"), contentCard);
    cTitle->setStyleSheet(
      QStringLiteral("border: none; background: transparent; font-size: 12px; "
                     "font-weight: 700; color: %1;")
        .arg(muted));
    m_switchModeBtn = new QPushButton(QStringLiteral("切换为发文字"), contentCard);
    m_switchModeBtn->setCursor(Qt::PointingHandCursor);
    m_switchModeBtn->setStyleSheet(
      QStringLiteral("QPushButton { background: %1; color: %2; border: 1px solid %3; "
                     "border-radius: 5px; padding: 2px 8px; font-size: 11px; }"
                     "QPushButton:hover { border-color: %2; }")
        .arg(soft, accent, border));
    connect(m_switchModeBtn, &QPushButton::clicked, this, [this]() {
        if (m_imageMode) {
            setTextPayload(m_textEdit ? m_textEdit->toPlainText() : QString());
        } else if (!m_image.isNull()) {
            setImagePayload(m_image);
        }
    });
    cTop->addWidget(cTitle);
    cTop->addStretch();
    cTop->addWidget(m_switchModeBtn);
    cLay->addLayout(cTop);

    m_previewStack = new QStackedWidget(contentCard);
    m_previewStack->setStyleSheet(QStringLiteral("background: transparent; border: none;"));

    // Page 0: 图片预览
    auto* imgPage = new QWidget(m_previewStack);
    auto* imgLay = new QVBoxLayout(imgPage);
    imgLay->setContentsMargins(0, 2, 0, 0);
    imgLay->setSpacing(4);
    m_imagePreviewLabel = new QLabel(imgPage);
    m_imagePreviewLabel->setFixedHeight(118);
    m_imagePreviewLabel->setAlignment(Qt::AlignCenter);
    m_imagePreviewLabel->setStyleSheet(
      QStringLiteral("background: rgba(240, 246, 255, 160); "
                     "border: 1px dashed %1; border-radius: 8px;")
        .arg(border));
    m_imageMetaLabel = new QLabel(imgPage);
    m_imageMetaLabel->setAlignment(Qt::AlignCenter);
    m_imageMetaLabel->setStyleSheet(
      QStringLiteral("font-size: 11.5px; color: %1; border: none;").arg(muted));
    imgLay->addWidget(m_imagePreviewLabel);
    imgLay->addWidget(m_imageMetaLabel);

    // Page 1: 文字输入/编辑
    auto* txtPage = new QWidget(m_previewStack);
    auto* txtLay = new QVBoxLayout(txtPage);
    txtLay->setContentsMargins(0, 2, 0, 0);
    txtLay->setSpacing(4);
    m_textEdit = new QPlainTextEdit(txtPage);
    m_textEdit->setFixedHeight(118);
    m_textEdit->setPlaceholderText(
      QStringLiteral("此处已填入剪贴板文字，也可直接输入或修改后再发送..."));
    m_textEdit->setStyleSheet(
      QStringLiteral("QPlainTextEdit { background: rgba(255, 255, 255, 220); "
                     "color: %1; border: 1px solid %2; border-radius: 8px; "
                     "padding: 6px 8px; font-family: 'Microsoft YaHei UI'; "
                     "font-size: 12.5px; }")
        .arg(text, border));
    m_textCountLabel = new QLabel(QStringLiteral("0 字符"), txtPage);
    m_textCountLabel->setAlignment(Qt::AlignRight);
    m_textCountLabel->setStyleSheet(
      QStringLiteral("font-size: 11px; color: %1; border: none;").arg(muted));
    connect(m_textEdit, &QPlainTextEdit::textChanged, this, [this]() {
        if (m_textCountLabel) {
            m_textCountLabel->setText(
              QStringLiteral("%1 字符").arg(m_textEdit->toPlainText().size()));
        }
    });
    txtLay->addWidget(m_textEdit);
    txtLay->addWidget(m_textCountLabel);

    m_previewStack->addWidget(imgPage);
    m_previewStack->addWidget(txtPage);
    cLay->addWidget(m_previewStack);
    root->addWidget(contentCard);

    // 3. 下半区：发给谁
    auto* peerCard = new QFrame(this);
    peerCard->setStyleSheet(
      QStringLiteral("QFrame { background: rgba(255, 255, 255, 165); "
                     "border: 1px solid %1; border-radius: 10px; }")
        .arg(border));
    auto* pLay = new QVBoxLayout(peerCard);
    pLay->setContentsMargins(10, 8, 10, 8);
    pLay->setSpacing(6);

    auto* pHead = new QHBoxLayout();
    auto* pTitle = new QLabel(
      QStringLiteral("选择接收设备（点击或按 1~9 / Enter 发送）"), peerCard);
    pTitle->setStyleSheet(
      QStringLiteral("border: none; background: transparent; font-size: 12px; "
                     "font-weight: 700; color: %1;")
        .arg(muted));
    pHead->addWidget(pTitle);
    pHead->addStretch();
    pLay->addLayout(pHead);

    m_peerList = new QListWidget(peerCard);
    m_peerList->setFixedHeight(160);
    m_peerList->setCursor(Qt::PointingHandCursor);
    m_peerList->setStyleSheet(
      QStringLiteral("QListWidget { background: transparent; border: none; outline: none; }"
                     "QListWidget::item { background: rgba(255, 255, 255, 210); "
                     "color: %1; border: 1px solid %2; border-radius: 8px; "
                     "padding: 8px 10px; margin-bottom: 5px; "
                     "font-family: 'Microsoft YaHei UI'; font-size: 12.5px; }"
                     "QListWidget::item:hover { background: %3; border-color: %4; }"
                     "QListWidget::item:selected { background: %3; border: 1.5px solid %4; color: %1; }")
        .arg(text, border, soft, accent));
    connect(m_peerList, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        if (!item) {
            return;
        }
        sendToPeerIndex(m_peerList->row(item));
    });
    pLay->addWidget(m_peerList);

    m_emptyHintLabel = new QLabel(
      QStringLiteral("正在搜索同局域网在线的 AuraPin 设备...\n"
                     "提示：请确保接收方已开启 AuraPin 且允许专用网络防火墙"),
      peerCard);
    m_emptyHintLabel->setAlignment(Qt::AlignCenter);
    m_emptyHintLabel->setWordWrap(true);
    m_emptyHintLabel->setStyleSheet(
      QStringLiteral("border: none; color: %1; font-size: 11.5px; padding: 14px 6px;")
        .arg(muted));
    pLay->addWidget(m_emptyHintLabel);
    root->addWidget(peerCard);

    // 4. 底部操作条
    auto* footLay = new QHBoxLayout();
    footLay->setSpacing(8);
    const QString btnStyle =
      QStringLiteral("QPushButton { background: rgba(255, 255, 255, 190); color: %1; "
                     "border: 1px solid %2; border-radius: 6px; padding: 4px 10px; "
                     "font-size: 12px; }"
                     "QPushButton:hover { background: %3; color: %4; border-color: %4; }")
        .arg(text, border, soft, accent);

    m_refreshBtn = new QPushButton(QStringLiteral("刷新设备"), this);
    m_refreshBtn->setStyleSheet(btnStyle);
    m_refreshBtn->setCursor(Qt::PointingHandCursor);
    connect(m_refreshBtn, &QPushButton::clicked, this, [this]() {
        if (m_service) {
            m_sortedPeers.clear();
            rebuildPeerList();
            m_service->discoverPeers();
        }
    });

    m_manualIpBtn = new QPushButton(QStringLiteral("手动输入 IP..."), this);
    m_manualIpBtn->setStyleSheet(btnStyle);
    m_manualIpBtn->setCursor(Qt::PointingHandCursor);
    connect(m_manualIpBtn,
            &QPushButton::clicked,
            this,
            &LanSendDialog::onManualIpClicked);

    m_statusLabel = new QLabel(QString(), this);
    m_statusLabel->setStyleSheet(
      QStringLiteral("font-size: 12px; color: %1;").arg(accent));

    footLay->addWidget(m_refreshBtn);
    footLay->addWidget(m_manualIpBtn);
    footLay->addSpacing(4);
    footLay->addWidget(m_statusLabel, 1);
    root->addLayout(footLay);

    adjustSize();
}

void LanSendDialog::setImagePayload(const QImage& image)
{
    m_image = image;
    m_imageMode = true;
    m_previewStack->setCurrentIndex(0);
    m_switchModeBtn->setVisible(true);
    m_switchModeBtn->setText(QStringLiteral("切换为发文字"));

    if (!image.isNull()) {
        const QPixmap pm = QPixmap::fromImage(image).scaled(
          380, 108, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        m_imagePreviewLabel->setPixmap(pm);
        m_imageMetaLabel->setText(
          QStringLiteral("图片 · %1 × %2 px")
            .arg(image.width())
            .arg(image.height()));
    }
}

void LanSendDialog::setTextPayload(const QString& text)
{
    m_imageMode = false;
    m_previewStack->setCurrentIndex(1);
    m_switchModeBtn->setVisible(!m_image.isNull());
    m_switchModeBtn->setText(QStringLiteral("切回发图片"));
    m_textEdit->setPlainText(text);
    m_textEdit->setFocus();
}

void LanSendDialog::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    LiquidGlass::applyWin11Backdrop(this, LiquidGlass::isDarkTheme(), true);

    if (m_service) {
        if (!m_service->isRunning()) {
            m_service->start();
        }
        const QStringList ips = m_service->localLanIps();
        const QString ipStr = ips.isEmpty() ? QStringLiteral("127.0.0.1") : ips.first();
        const QString lockIcon =
          LanShareConfig::roomPassphrase().isEmpty() ? QString() : QStringLiteral(" 🔒");
        m_selfInfoLabel->setText(
          QStringLiteral("%1:%2%3")
            .arg(ipStr)
            .arg(m_service->tcpListenPort())
            .arg(lockIcon));

        m_sortedPeers.clear();
        rebuildPeerList();
        m_service->discoverPeers();
    }

    QScreen* scr = QGuiApplication::screenAt(QCursor::pos());
    if (!scr) {
        scr = QGuiApplication::primaryScreen();
    }
    if (scr) {
        const QRect avail = scr->availableGeometry();
        move(avail.center().x() - width() / 2,
             avail.center().y() - height() / 2);
    }
}

void LanSendDialog::onPeerDiscovered(const LanProtocol::PeerInfo& peer)
{
    bool replaced = false;
    for (auto& p : m_sortedPeers) {
        if (p.deviceId == peer.deviceId) {
            p = peer;
            replaced = true;
            break;
        }
    }
    if (!replaced) {
        m_sortedPeers.append(peer);
    }

    const QString recentId = LanShareConfig::recentPeerId();
    std::sort(m_sortedPeers.begin(),
              m_sortedPeers.end(),
              [&recentId](const LanProtocol::PeerInfo& a,
                          const LanProtocol::PeerInfo& b) {
                  const bool aRec = (!recentId.isEmpty() && a.deviceId == recentId);
                  const bool bRec = (!recentId.isEmpty() && b.deviceId == recentId);
                  if (aRec != bRec) {
                      return aRec;
                  }
                  if (a.isTrusted != b.isTrusted) {
                      return a.isTrusted;
                  }
                  return a.deviceName.compare(b.deviceName, Qt::CaseInsensitive) < 0;
              });
    rebuildPeerList();
}

void LanSendDialog::rebuildPeerList()
{
    m_peerList->clear();
    const bool hasPeers = !m_sortedPeers.isEmpty();
    m_peerList->setVisible(hasPeers);
    m_emptyHintLabel->setVisible(!hasPeers);

    const QString recentId = LanShareConfig::recentPeerId();
    for (int i = 0; i < m_sortedPeers.size(); ++i) {
        const auto& p = m_sortedPeers.at(i);
        QStringList badges;
        if (!recentId.isEmpty() && p.deviceId == recentId) {
            badges << QStringLiteral("常用");
        }
        if (p.isTrusted) {
            badges << QStringLiteral("已信任加密");
        } else if (p.requiresAuth) {
            badges << QStringLiteral("口令加密");
        }
        if (p.isManual) {
            badges << QStringLiteral("手动");
        }

        const QString idxTag =
          (i < 9) ? QStringLiteral("[%1] ").arg(i + 1) : QString();
        const QString badgeStr =
          badges.isEmpty() ? QString()
                           : QStringLiteral(" · %1").arg(badges.join(QStringLiteral(" / ")));
        const QString line = QStringLiteral("%1%2  (%3:%4)%5")
                               .arg(idxTag, p.deviceName, p.address)
                               .arg(p.tcpPort)
                               .arg(badgeStr);
        m_peerList->addItem(line);
    }
    if (hasPeers) {
        m_peerList->setCurrentRow(0);
    }
    adjustSize();
}

void LanSendDialog::sendToPeerIndex(int index)
{
    if (m_sending || !m_service || index < 0 || index >= m_sortedPeers.size()) {
        return;
    }
    const auto peer = m_sortedPeers.at(index);

    if (m_imageMode) {
        if (m_image.isNull()) {
            m_statusLabel->setText(QStringLiteral("当前没有可发送的图片"));
            return;
        }
        setSendingState(
          true, QStringLiteral("正在发送图片至 %1...").arg(peer.deviceName));
        m_service->sendImage(peer, m_image);
    } else {
        const QString txt = m_textEdit->toPlainText();
        if (txt.isEmpty()) {
            m_statusLabel->setText(QStringLiteral("请输入或粘贴要发送的文字"));
            return;
        }
        setSendingState(
          true, QStringLiteral("正在发送文字至 %1...").arg(peer.deviceName));
        m_service->sendText(peer, txt);
    }
}

void LanSendDialog::setSendingState(bool sending, const QString& statusText)
{
    m_sending = sending;
    m_peerList->setEnabled(!sending);
    m_refreshBtn->setEnabled(!sending);
    m_manualIpBtn->setEnabled(!sending);
    m_statusLabel->setText(statusText);
}

void LanSendDialog::onSendFinished(bool ok,
                                   const QString& peerName,
                                   const QString& msg)
{
    setSendingState(false, ok ? QString() : msg);
    if (ok) {
        GlassToast::showMessage(
          QStringLiteral("已发送至「%1」：%2").arg(peerName, msg));
        close();
    } else {
        m_statusLabel->setStyleSheet(QStringLiteral("font-size: 12px; color: #FF3B7F;"));
        m_statusLabel->setText(msg);
    }
}

void LanSendDialog::onManualIpClicked()
{
    bool ok = false;
    const QString input = QInputDialog::getText(
      this,
      QStringLiteral("手动添加局域网设备"),
      QStringLiteral("请输入对方右上角显示的 IP:端口（如 192.168.1.25:54321）："),
      QLineEdit::Normal,
      QString(),
      &ok);
    if (!ok || input.trimmed().isEmpty()) {
        return;
    }

    const QString trimmed = input.trimmed();
    const int colonIdx = trimmed.lastIndexOf(QLatin1Char(':'));
    if (colonIdx <= 0) {
        m_statusLabel->setText(QStringLiteral("格式应为 IP:端口"));
        return;
    }
    const QString ipStr = trimmed.left(colonIdx).trimmed();
    bool portOk = false;
    const quint16 port = trimmed.mid(colonIdx + 1).toUShort(&portOk);
    const QHostAddress addr(ipStr);
    if (!portOk || port == 0 || !LanProtocol::isPrivateLanAddress(addr)) {
        m_statusLabel->setText(QStringLiteral("请输入有效的局域网 IP 和端口"));
        return;
    }

    LanShareConfig::ManualPeer mp;
    mp.label = ipStr;
    mp.address = ipStr;
    mp.port = port;
    LanShareConfig::addManualPeer(mp);

    LanProtocol::PeerInfo p;
    p.deviceId = QStringLiteral("manual:%1:%2").arg(ipStr).arg(port);
    p.deviceName = ipStr;
    p.address = ipStr;
    p.tcpPort = port;
    p.isManual = true;
    onPeerDiscovered(p);
}

bool LanSendDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_dragHeader) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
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

void LanSendDialog::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    }
    if (!m_textEdit->hasFocus()) {
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
            const int row =
              m_peerList->currentRow() >= 0 ? m_peerList->currentRow() : 0;
            sendToPeerIndex(row);
            return;
        }
        if (event->key() >= Qt::Key_1 && event->key() <= Qt::Key_9) {
            sendToPeerIndex(event->key() - Qt::Key_1);
            return;
        }
    } else if ((event->modifiers() & Qt::ControlModifier) &&
               (event->key() == Qt::Key_Return ||
                event->key() == Qt::Key_Enter)) {
        const int row =
          m_peerList->currentRow() >= 0 ? m_peerList->currentRow() : 0;
        sendToPeerIndex(row);
        return;
    }
    QWidget::keyPressEvent(event);
}

void LanSendDialog::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    if (!p.isActive()) {
        return;
    }
    LiquidGlass::paintGlassWindowShell(
      p, QRectF(rect()), 12.0, LiquidGlass::currentPalette());
}
