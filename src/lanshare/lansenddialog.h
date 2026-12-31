// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "lanprotocol.h"

#include <QImage>
#include <QVector>
#include <QWidget>

class LanShareService;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;

class LanSendDialog : public QWidget
{
    Q_OBJECT
public:
    explicit LanSendDialog(LanShareService* service, QWidget* parent = nullptr);

    void setImagePayload(const QImage& image);
    void setTextPayload(const QString& text);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;

private slots:
    void onPeerDiscovered(const LanProtocol::PeerInfo& peer);
    void onSendFinished(bool ok, const QString& peerName, const QString& msg);
    void onManualIpClicked();

private:
    void setupUi();
    void rebuildPeerList();
    void sendToPeerIndex(int index);
    void setSendingState(bool sending, const QString& statusText = QString());

    LanShareService* m_service{ nullptr };
    bool m_imageMode{ false };
    QImage m_image;
    bool m_sending{ false };
    bool m_dragging{ false };
    QPoint m_dragOffset;

    QWidget* m_dragHeader{ nullptr };
    QLabel* m_selfInfoLabel{ nullptr };
    QStackedWidget* m_previewStack{ nullptr };
    QLabel* m_imagePreviewLabel{ nullptr };
    QLabel* m_imageMetaLabel{ nullptr };
    QPushButton* m_switchModeBtn{ nullptr };
    QPlainTextEdit* m_textEdit{ nullptr };
    QLabel* m_textCountLabel{ nullptr };
    QListWidget* m_peerList{ nullptr };
    QLabel* m_emptyHintLabel{ nullptr };
    QLabel* m_statusLabel{ nullptr };
    QPushButton* m_refreshBtn{ nullptr };
    QPushButton* m_manualIpBtn{ nullptr };
    QVector<LanProtocol::PeerInfo> m_sortedPeers;
};
