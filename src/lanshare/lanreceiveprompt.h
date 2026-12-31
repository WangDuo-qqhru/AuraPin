// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "lanprotocol.h"

#include <QWidget>

class QProgressBar;
class QTimer;

class LanReceivePrompt : public QWidget
{
    Q_OBJECT
public:
    explicit LanReceivePrompt(quint64 transferId,
                              const LanProtocol::Payload& payload,
                              QWidget* parent = nullptr);
    ~LanReceivePrompt() override;

    quint64 transferId() const { return m_transferId; }
    void cancelExternally();

signals:
    void decided(quint64 transferId, bool accept, bool trustPeer);

protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    void finish(bool accept, bool trustPeer);

    quint64 m_transferId{ 0 };
    bool m_finished{ false };
    int m_remainingMs{ 15000 };
    QProgressBar* m_countdownBar{ nullptr };
    QTimer* m_tickTimer{ nullptr };
};
