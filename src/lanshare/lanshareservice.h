// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "lanprotocol.h"
#include "lanshareconfig.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QVector>

class QTcpServer;
class QTcpSocket;
class QUdpSocket;
class QTimer;

class LanShareService : public QObject
{
    Q_OBJECT
public:
    explicit LanShareService(QObject* parent = nullptr,
                             bool bindDiscoveryUdp = true);
    ~LanShareService() override;

    bool start();
    void stop();
    void reloadConfig();
    void ensureHealthy();

    bool isRunning() const;
    quint16 tcpListenPort() const;
    QStringList localLanIps() const;

    void discoverPeers();
    QVector<LanProtocol::PeerInfo> cachedPeers() const;

    void sendImage(const LanProtocol::PeerInfo& peer, const QImage& image);
    void sendText(const LanProtocol::PeerInfo& peer, const QString& text);
    void respondToIncoming(quint64 transferId, bool accept, bool trustPeer);

    // 仅供单元测试使用的单实例隔离配置（不影响正式运行）
    void setIsolatedProfileForTests(
      const QString& deviceId,
      const QString& deviceName,
      LanShareConfig::ReceivePolicy policy,
      const QString& roomPassphrase = QString());
    void addIsolatedTrustedPeerForTests(const LanShareConfig::TrustedPeer& tp);
    bool findIsolatedTrustedPeerForTests(const QString& deviceId,
                                         LanShareConfig::TrustedPeer& outPeer) const;

signals:
    void serviceStateChanged(bool running, quint16 port);
    void peerDiscovered(const LanProtocol::PeerInfo& peer);
    void payloadReceived(const LanProtocol::Payload& payload);
    void incomingConfirmationRequired(quint64 transferId,
                                      const LanProtocol::Payload& payload);
    void incomingConfirmationCancelled(quint64 transferId);
    void sendFinished(bool ok,
                      const QString& peerName,
                      const QString& message);

private slots:
    void onNewTcpConnection();
    void onUdpReadyRead();
    void onDiscoverReplyReadyRead();

private:
    struct PendingTransfer
    {
        quint64 id{ 0 };
        QPointer<QTcpSocket> socket;
        QTimer* decisionTimer{ nullptr };
        LanProtocol::Payload payload;
    };

    void handleInboundFrame(QTcpSocket* sock,
                            const LanProtocol::ParsedFrame& frame,
                            const QString& peerIp);
    void sendFrameToPeer(const LanProtocol::PeerInfo& peer,
                         const LanProtocol::Payload& basePayload,
                         const QByteArray& rawBytes,
                         const QString& imageFormat);
    void broadcastDiscoverOnce();
    void pruneReplayCache(qint64 nowSec);

    QString selfDeviceId() const;
    QString selfDeviceName() const;
    LanShareConfig::ReceivePolicy selfPolicy() const;
    QString selfPassphrase() const;
    bool lookupTrustedPeer(const QString& deviceId,
                           LanShareConfig::TrustedPeer& outPeer) const;
    void saveTrustedPeer(const LanShareConfig::TrustedPeer& tp);

    bool m_bindDiscoveryUdp{ true };
    QTcpServer* m_tcpServer{ nullptr };
    QUdpSocket* m_udpListenSocket{ nullptr };
    QUdpSocket* m_discoverReplySocket{ nullptr };
    QVector<LanProtocol::PeerInfo> m_peers;
    QHash<quint64, PendingTransfer> m_pendingTransfers;
    QList<QPointer<QTcpSocket>> m_activeOutboundSockets;
    QHash<QString, qint64> m_seenRequestIds;
    int m_activeInboundCount{ 0 };
    quint64 m_nextTransferId{ 1 };

    bool m_useIsolatedProfile{ false };
    QString m_isolatedId;
    QString m_isolatedName;
    LanShareConfig::ReceivePolicy m_isolatedPolicy{
        LanShareConfig::ReceivePolicy::ConfirmFirst
    };
    QString m_isolatedPassphrase;
    QHash<QString, LanShareConfig::TrustedPeer> m_isolatedTrusted;
};
