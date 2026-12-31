// SPDX-License-Identifier: GPL-3.0-or-later

#include "lanshareservice.h"
#include "lancrypto.h"

#include <QAbstractSocket>
#include <QCryptographicHash>
#include <QDateTime>
#include <QHostAddress>
#include <QNetworkAddressEntry>
#include <QNetworkInterface>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUdpSocket>
#include <QUuid>
#include <algorithm>
#include <memory>

namespace {

constexpr int kMaxConcurrentInbound = 4;
constexpr int kReadTimeoutMs = 10000;
constexpr int kDecisionTimeoutMs = 15000;
constexpr int kConnectTimeoutMs = 6000;
constexpr int kAckTimeoutMs = 20000;

} // namespace

LanShareService::LanShareService(QObject* parent, bool bindDiscoveryUdp)
  : QObject(parent)
  , m_bindDiscoveryUdp(bindDiscoveryUdp)
{
}

LanShareService::~LanShareService()
{
    stop();
}

void LanShareService::setIsolatedProfileForTests(
  const QString& deviceId,
  const QString& deviceName,
  LanShareConfig::ReceivePolicy policy,
  const QString& roomPassphrase)
{
    m_useIsolatedProfile = true;
    m_isolatedId = deviceId;
    m_isolatedName = deviceName;
    m_isolatedPolicy = policy;
    m_isolatedPassphrase = roomPassphrase;
}

void LanShareService::addIsolatedTrustedPeerForTests(
  const LanShareConfig::TrustedPeer& tp)
{
    m_isolatedTrusted.insert(tp.deviceId, tp);
}

bool LanShareService::findIsolatedTrustedPeerForTests(
  const QString& deviceId,
  LanShareConfig::TrustedPeer& outPeer) const
{
    if (!m_isolatedTrusted.contains(deviceId)) {
        return false;
    }
    outPeer = m_isolatedTrusted.value(deviceId);
    return true;
}

QString LanShareService::selfDeviceId() const
{
    return m_useIsolatedProfile ? m_isolatedId : LanShareConfig::deviceId();
}

QString LanShareService::selfDeviceName() const
{
    return m_useIsolatedProfile ? m_isolatedName : LanShareConfig::deviceName();
}

LanShareConfig::ReceivePolicy LanShareService::selfPolicy() const
{
    return m_useIsolatedProfile ? m_isolatedPolicy
                                : LanShareConfig::receivePolicy();
}

QString LanShareService::selfPassphrase() const
{
    return m_useIsolatedProfile ? m_isolatedPassphrase
                                : LanShareConfig::roomPassphrase();
}

bool LanShareService::lookupTrustedPeer(
  const QString& deviceId,
  LanShareConfig::TrustedPeer& outPeer) const
{
    if (m_useIsolatedProfile) {
        return findIsolatedTrustedPeerForTests(deviceId, outPeer);
    }
    return LanShareConfig::findTrustedPeer(deviceId, outPeer);
}

void LanShareService::saveTrustedPeer(const LanShareConfig::TrustedPeer& tp)
{
    if (m_useIsolatedProfile) {
        m_isolatedTrusted.insert(tp.deviceId, tp);
        return;
    }
    LanShareConfig::addOrUpdateTrustedPeer(tp);
}

bool LanShareService::start()
{
    if (!m_useIsolatedProfile && !LanShareConfig::isEnabled()) {
        stop();
        return false;
    }
    if (isRunning()) {
        return true;
    }

    if (!m_tcpServer) {
        m_tcpServer = new QTcpServer(this);
        connect(m_tcpServer,
                &QTcpServer::newConnection,
                this,
                &LanShareService::onNewTcpConnection);
    }

    const quint16 prefPort =
      m_useIsolatedProfile ? 0 : LanShareConfig::preferredPort();
    const QHostAddress listenAddr =
      m_useIsolatedProfile ? QHostAddress::LocalHost : QHostAddress::AnyIPv4;

    if (!m_tcpServer->listen(listenAddr, prefPort)) {
        if (prefPort != 0) {
            m_tcpServer->listen(listenAddr, 0);
        }
    }
    if (!m_tcpServer->isListening()) {
        emit serviceStateChanged(false, 0);
        return false;
    }

    if (m_bindDiscoveryUdp) {
        if (!m_udpListenSocket) {
            m_udpListenSocket = new QUdpSocket(this);
            connect(m_udpListenSocket,
                    &QUdpSocket::readyRead,
                    this,
                    &LanShareService::onUdpReadyRead);
        }
        if (m_udpListenSocket->state() != QAbstractSocket::BoundState) {
            m_udpListenSocket->bind(
              QHostAddress::AnyIPv4,
              LanProtocol::kDiscoveryPort,
              QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint);
        }

        if (!m_discoverReplySocket) {
            m_discoverReplySocket = new QUdpSocket(this);
            connect(m_discoverReplySocket,
                    &QUdpSocket::readyRead,
                    this,
                    &LanShareService::onDiscoverReplyReadyRead);
        }
        if (m_discoverReplySocket->state() != QAbstractSocket::BoundState) {
            m_discoverReplySocket->bind(QHostAddress::AnyIPv4, 0);
        }
    }

    emit serviceStateChanged(true, m_tcpServer->serverPort());
    return true;
}

void LanShareService::stop()
{
    const QList<quint64> pendingIds = m_pendingTransfers.keys();
    for (quint64 id : pendingIds) {
        PendingTransfer pt = m_pendingTransfers.take(id);
        if (pt.decisionTimer) {
            pt.decisionTimer->stop();
            pt.decisionTimer->deleteLater();
        }
        if (pt.socket) {
            pt.socket->disconnect();
            pt.socket->abort();
            pt.socket->deleteLater();
        }
        emit incomingConfirmationCancelled(id);
    }
    m_pendingTransfers.clear();
    m_activeInboundCount = 0;

    for (const QPointer<QTcpSocket>& outSock : m_activeOutboundSockets) {
        if (outSock) {
            outSock->disconnect();
            outSock->abort();
            outSock->deleteLater();
        }
    }
    m_activeOutboundSockets.clear();

    if (m_udpListenSocket) {
        m_udpListenSocket->close();
    }
    if (m_discoverReplySocket) {
        m_discoverReplySocket->close();
    }
    if (m_tcpServer && m_tcpServer->isListening()) {
        m_tcpServer->close();
    }
    emit serviceStateChanged(false, 0);
}

void LanShareService::reloadConfig()
{
    if (!m_useIsolatedProfile && !LanShareConfig::isEnabled()) {
        stop();
        return;
    }
    if (!isRunning()) {
        start();
    }
}

void LanShareService::ensureHealthy()
{
    if (!m_useIsolatedProfile && !LanShareConfig::isEnabled()) {
        return;
    }
    if (!isRunning()) {
        start();
        return;
    }
    if (m_bindDiscoveryUdp) {
        if (m_udpListenSocket &&
            m_udpListenSocket->state() != QAbstractSocket::BoundState) {
            m_udpListenSocket->close();
            m_udpListenSocket->bind(
              QHostAddress::AnyIPv4,
              LanProtocol::kDiscoveryPort,
              QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint);
        }
        if (m_discoverReplySocket &&
            m_discoverReplySocket->state() != QAbstractSocket::BoundState) {
            m_discoverReplySocket->close();
            m_discoverReplySocket->bind(QHostAddress::AnyIPv4, 0);
        }
    }
}

bool LanShareService::isRunning() const
{
    return m_tcpServer && m_tcpServer->isListening();
}

quint16 LanShareService::tcpListenPort() const
{
    return isRunning() ? m_tcpServer->serverPort() : 0;
}

QStringList LanShareService::localLanIps() const
{
    QStringList ips;
    const auto ifaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& iface : ifaces) {
        const auto flags = iface.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) ||
            !flags.testFlag(QNetworkInterface::IsRunning) ||
            flags.testFlag(QNetworkInterface::IsLoopBack)) {
            continue;
        }
        for (const QNetworkAddressEntry& entry : iface.addressEntries()) {
            const QHostAddress ip = entry.ip();
            if (ip.protocol() == QAbstractSocket::IPv4Protocol &&
                LanProtocol::isPrivateLanAddress(ip)) {
                ips.append(ip.toString());
            }
        }
    }
    if (ips.isEmpty()) {
        ips.append(QStringLiteral("127.0.0.1"));
    }
    return ips;
}

void LanShareService::discoverPeers()
{
    m_peers.clear();

    // 保留手动配置的历史设备
    if (!m_useIsolatedProfile) {
        for (const auto& mp : LanShareConfig::manualPeers()) {
            LanProtocol::PeerInfo p;
            p.deviceId =
              QStringLiteral("manual:%1:%2").arg(mp.address).arg(mp.port);
            p.deviceName =
              mp.label.isEmpty() ? mp.address : mp.label;
            p.address = mp.address;
            p.tcpPort = mp.port;
            p.isManual = true;
            p.lastSeenMs = QDateTime::currentMSecsSinceEpoch();
            m_peers.append(p);
            emit peerDiscovered(p);
        }
    }

    if (!m_bindDiscoveryUdp) {
        return;
    }
    if (!isRunning()) {
        start();
    }
    broadcastDiscoverOnce();
    QTimer::singleShot(1100, this, [this]() {
        if (isRunning()) {
            broadcastDiscoverOnce();
        }
    });
}

void LanShareService::broadcastDiscoverOnce()
{
    if (!m_discoverReplySocket) {
        return;
    }
    if (m_discoverReplySocket->state() != QAbstractSocket::BoundState) {
        if (!m_discoverReplySocket->bind(QHostAddress::AnyIPv4, 0)) {
            return;
        }
    }
    const quint16 replyPort = m_discoverReplySocket->localPort();
    const QByteArray dgram = LanProtocol::buildDiscoverDatagram(
      selfDeviceId(), selfDeviceName(), replyPort);

    QList<QHostAddress> targets;
    const auto ifaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& iface : ifaces) {
        const auto flags = iface.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) ||
            !flags.testFlag(QNetworkInterface::IsRunning) ||
            flags.testFlag(QNetworkInterface::IsLoopBack)) {
            continue;
        }
        for (const QNetworkAddressEntry& entry : iface.addressEntries()) {
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol &&
                !entry.broadcast().isNull()) {
                if (!targets.contains(entry.broadcast())) {
                    targets.append(entry.broadcast());
                }
            }
        }
    }
    if (!targets.contains(QHostAddress::Broadcast)) {
        targets.append(QHostAddress::Broadcast);
    }

    for (const QHostAddress& bcast : targets) {
        m_discoverReplySocket->writeDatagram(
          dgram, bcast, LanProtocol::kDiscoveryPort);
    }
}

QVector<LanProtocol::PeerInfo> LanShareService::cachedPeers() const
{
    return m_peers;
}

void LanShareService::onUdpReadyRead()
{
    while (m_udpListenSocket && m_udpListenSocket->hasPendingDatagrams()) {
        QByteArray dgram;
        dgram.resize(static_cast<int>(m_udpListenSocket->pendingDatagramSize()));
        QHostAddress sender;
        quint16 senderPort = 0;
        m_udpListenSocket->readDatagram(
          dgram.data(), dgram.size(), &sender, &senderPort);

        QString op;
        LanProtocol::PeerInfo peer;
        quint16 replyPort = 0;
        if (!LanProtocol::parseDiscoveryDatagram(
              dgram, sender, op, peer, replyPort)) {
            continue;
        }
        if (peer.deviceId == selfDeviceId()) {
            continue;
        }
        if (op == QLatin1String("discover") && isRunning()) {
            const quint16 targetPort =
              replyPort > 0 ? replyPort : senderPort;
            const QByteArray resp = LanProtocol::buildAnnounceDatagram(
              selfDeviceId(),
              selfDeviceName(),
              tcpListenPort(),
              !selfPassphrase().isEmpty());
            m_udpListenSocket->writeDatagram(resp, sender, targetPort);
        }
    }
}

void LanShareService::onDiscoverReplyReadyRead()
{
    while (m_discoverReplySocket &&
           m_discoverReplySocket->hasPendingDatagrams()) {
        QByteArray dgram;
        dgram.resize(
          static_cast<int>(m_discoverReplySocket->pendingDatagramSize()));
        QHostAddress sender;
        quint16 senderPort = 0;
        m_discoverReplySocket->readDatagram(
          dgram.data(), dgram.size(), &sender, &senderPort);

        QString op;
        LanProtocol::PeerInfo peer;
        quint16 replyPort = 0;
        if (!LanProtocol::parseDiscoveryDatagram(
              dgram, sender, op, peer, replyPort)) {
            continue;
        }
        if (op != QLatin1String("announce") ||
            peer.deviceId == selfDeviceId() || peer.tcpPort == 0) {
            continue;
        }

        LanShareConfig::TrustedPeer tp;
        peer.isTrusted = lookupTrustedPeer(peer.deviceId, tp);

        bool updated = false;
        for (auto& existing : m_peers) {
            if (existing.deviceId == peer.deviceId) {
                existing = peer;
                updated = true;
                break;
            }
        }
        if (!updated) {
            m_peers.append(peer);
        }
        emit peerDiscovered(peer);
    }
}

void LanShareService::onNewTcpConnection()
{
    while (m_tcpServer && m_tcpServer->hasPendingConnections()) {
        QTcpSocket* sock = m_tcpServer->nextPendingConnection();
        if (!sock) {
            continue;
        }
        const QHostAddress peerAddr = sock->peerAddress();
        if (!LanProtocol::isPrivateLanAddress(peerAddr) ||
            m_activeInboundCount >= kMaxConcurrentInbound) {
            sock->abort();
            sock->deleteLater();
            continue;
        }

        ++m_activeInboundCount;
        const QString peerIp = LanProtocol::normalizeIpv4String(peerAddr);
        auto parser = std::make_shared<LanProtocol::FrameParser>();
        auto frameHandled = std::make_shared<bool>(false);
        auto readyReadConn = std::make_shared<QMetaObject::Connection>();
        auto* readTimer = new QTimer(sock);
        readTimer->setSingleShot(true);
        readTimer->setInterval(kReadTimeoutMs);

        connect(readTimer, &QTimer::timeout, sock, [sock]() {
            if (sock->state() == QAbstractSocket::ConnectedState) {
                sock->write(LanProtocol::buildAckFrame(
                  QStringLiteral("error"), QStringLiteral("接收超时")));
                sock->flush();
                sock->disconnectFromHost();
            }
        });

        connect(sock,
                &QTcpSocket::disconnected,
                this,
                [this, sock]() {
                    m_activeInboundCount = qMax(0, m_activeInboundCount - 1);
                    QList<quint64> orphanedIds;
                    for (auto it = m_pendingTransfers.cbegin();
                         it != m_pendingTransfers.cend();
                         ++it) {
                        if (it->socket == sock) {
                            orphanedIds.append(it.key());
                        }
                    }
                    for (quint64 id : orphanedIds) {
                        PendingTransfer pt = m_pendingTransfers.take(id);
                        if (pt.decisionTimer) {
                            pt.decisionTimer->stop();
                            pt.decisionTimer->deleteLater();
                        }
                        emit incomingConfirmationCancelled(id);
                    }
                    sock->deleteLater();
                });

        *readyReadConn = connect(
          sock,
          &QTcpSocket::readyRead,
          this,
          [this, sock, parser, frameHandled, readyReadConn, readTimer, peerIp]() {
              if (*frameHandled) {
                  return;
              }
              readTimer->start();
              parser->append(sock->readAll());
              if (parser->state() == LanProtocol::FrameParser::State::Error) {
                  *frameHandled = true;
                  QObject::disconnect(*readyReadConn);
                  readTimer->stop();
                  sock->write(LanProtocol::buildAckFrame(
                    QStringLiteral("error"), parser->errorMessage()));
                  sock->flush();
                  sock->disconnectFromHost();
                  return;
              }
              if (parser->state() ==
                  LanProtocol::FrameParser::State::Complete) {
                  *frameHandled = true;
                  QObject::disconnect(*readyReadConn);
                  readTimer->stop();
                  handleInboundFrame(sock, parser->frame(), peerIp);
              }
          });

        readTimer->start();
    }
}

void LanShareService::pruneReplayCache(qint64 nowSec)
{
    for (auto it = m_seenRequestIds.begin(); it != m_seenRequestIds.end();) {
        if (qAbs(nowSec - it.value()) > LanProtocol::kMaxTimestampSkewSec) {
            it = m_seenRequestIds.erase(it);
        } else {
            ++it;
        }
    }
}

void LanShareService::handleInboundFrame(QTcpSocket* sock,
                                         const LanProtocol::ParsedFrame& frame,
                                         const QString& peerIp)
{
    const QJsonObject& hdr = frame.header;
    const QString typeStr = hdr.value(QStringLiteral("type")).toString();
    const QString senderId = hdr.value(QStringLiteral("senderId")).toString();
    const QString senderName =
      hdr.value(QStringLiteral("senderName")).toString().left(48);
    const QString shaHex = hdr.value(QStringLiteral("sha256")).toString();
    const QString reqId = hdr.value(QStringLiteral("reqId")).toString();
    const QString keyMode = hdr.value(QStringLiteral("keyMode")).toString();
    const qint64 ts = hdr.value(QStringLiteral("ts")).toInteger();
    const qint64 nowSec = QDateTime::currentSecsSinceEpoch();

    if (senderId.isEmpty() || reqId.isEmpty() ||
        qAbs(nowSec - ts) > LanProtocol::kMaxTimestampSkewSec) {
        sock->write(LanProtocol::buildAckFrame(
          QStringLiteral("error"), QStringLiteral("时间戳过期或报文无效")));
        sock->flush();
        sock->disconnectFromHost();
        return;
    }

    pruneReplayCache(nowSec);
    if (m_seenRequestIds.contains(reqId)) {
        sock->write(LanProtocol::buildAckFrame(
          QStringLiteral("error"), QStringLiteral("检测到重放请求")));
        sock->flush();
        sock->disconnectFromHost();
        return;
    }
    m_seenRequestIds.insert(reqId, ts);

    LanShareConfig::TrustedPeer trustedPeer;
    const bool isKnownTrusted = lookupTrustedPeer(senderId, trustedPeer);
    const QString roomPass = selfPassphrase();

    QByteArray plaintextBytes;
    bool roomAuthenticated = false;
    bool peerAuthenticated = false;

    if (frame.encrypted) {
        QByteArray key32;
        if (keyMode == QLatin1String("peer")) {
            if (!isKnownTrusted || trustedPeer.sharedKey32.size() != 32) {
                sock->write(LanProtocol::buildAckFrame(
                  QStringLiteral("auth_failed"),
                  QStringLiteral("对方持有未知的设备密钥")));
                sock->flush();
                sock->disconnectFromHost();
                return;
            }
            key32 = trustedPeer.sharedKey32;
            peerAuthenticated = true;
        } else if (keyMode == QLatin1String("room")) {
            if (roomPass.isEmpty()) {
                sock->write(LanProtocol::buildAckFrame(
                  QStringLiteral("auth_failed"),
                  QStringLiteral("本机未设置团队共享口令")));
                sock->flush();
                sock->disconnectFromHost();
                return;
            }
            key32 = LanCrypto::deriveKeyFromPassphrase(roomPass, QByteArray());
            roomAuthenticated = true;
        } else {
            sock->write(LanProtocol::buildAckFrame(
              QStringLiteral("auth_failed"), QStringLiteral("未知加密模式")));
            sock->flush();
            sock->disconnectFromHost();
            return;
        }

        const QByteArray nonce = QByteArray::fromBase64(
          hdr.value(QStringLiteral("nonce")).toString().toLatin1());
        const QByteArray tag = QByteArray::fromBase64(
          hdr.value(QStringLiteral("tag")).toString().toLatin1());
        if (!LanCrypto::decryptAesGcm(key32,
                                      nonce,
                                      frame.payloadBytes,
                                      tag,
                                      LanProtocol::buildHeaderAad(hdr),
                                      plaintextBytes)) {
            sock->write(LanProtocol::buildAckFrame(
              QStringLiteral("auth_failed"),
              QStringLiteral("解密或认证校验失败（口令或密钥不匹配）")));
            sock->flush();
            sock->disconnectFromHost();
            return;
        }
    } else {
        if (!roomPass.isEmpty()) {
            sock->write(LanProtocol::buildAckFrame(
              QStringLiteral("auth_failed"),
              QStringLiteral("接收方已启用团队共享口令加密")));
            sock->flush();
            sock->disconnectFromHost();
            return;
        }
        plaintextBytes = frame.payloadBytes;
    }

    const QString actualSha = QString::fromLatin1(
      QCryptographicHash::hash(plaintextBytes, QCryptographicHash::Sha256)
        .toHex());
    if (actualSha != shaHex) {
        sock->write(LanProtocol::buildAckFrame(
          QStringLiteral("error"), QStringLiteral("SHA-256 数据校验失败")));
        sock->flush();
        sock->disconnectFromHost();
        return;
    }

    LanProtocol::Payload payload;
    payload.senderId = senderId;
    payload.senderName =
      senderName.isEmpty() ? peerIp : senderName;
    payload.senderAddress = peerIp;
    payload.sha256Hex = shaHex;
    payload.safetyCode =
      LanCrypto::computeSafetyCode(senderId, selfDeviceId(), shaHex);
    payload.requestId = reqId;
    payload.keyMode = keyMode;
    payload.encrypted = frame.encrypted;
    payload.timestampSec = ts;

    if (typeStr == QLatin1String("image")) {
        if (static_cast<quint32>(plaintextBytes.size()) >
            LanProtocol::kMaxImageBytes) {
            sock->write(LanProtocol::buildAckFrame(
              QStringLiteral("error"), QStringLiteral("图片超过安全体积上限")));
            sock->flush();
            sock->disconnectFromHost();
            return;
        }
        QImage img;
        if (!img.loadFromData(plaintextBytes) || img.isNull()) {
            sock->write(LanProtocol::buildAckFrame(
              QStringLiteral("error"), QStringLiteral("无效图片数据")));
            sock->flush();
            sock->disconnectFromHost();
            return;
        }
        payload.type = LanProtocol::PayloadType::Image;
        payload.image = img;
        payload.width = img.width();
        payload.height = img.height();
    } else if (typeStr == QLatin1String("text")) {
        if (static_cast<quint32>(plaintextBytes.size()) >
            LanProtocol::kMaxTextBytes) {
            sock->write(LanProtocol::buildAckFrame(
              QStringLiteral("error"), QStringLiteral("文本超过安全长度上限")));
            sock->flush();
            sock->disconnectFromHost();
            return;
        }
        payload.type = LanProtocol::PayloadType::Text;
        payload.text = QString::fromUtf8(plaintextBytes);
        payload.charCount = payload.text.size();
        payload.preview = payload.text.simplified().left(80);
    } else {
        sock->write(LanProtocol::buildAckFrame(
          QStringLiteral("error"), QStringLiteral("不支持的内容类型")));
        sock->flush();
        sock->disconnectFromHost();
        return;
    }

    const auto policy = selfPolicy();
    const bool directlyTrusted = peerAuthenticated || roomAuthenticated ||
                                 (isKnownTrusted && !frame.encrypted);

    if (directlyTrusted ||
        policy == LanShareConfig::ReceivePolicy::AutoAcceptAll) {
        if (isKnownTrusted) {
            trustedPeer.deviceName = payload.senderName;
            trustedPeer.lastIp = peerIp;
            saveTrustedPeer(trustedPeer);
        }
        emit payloadReceived(payload);
        sock->write(LanProtocol::buildAckFrame(QStringLiteral("ok")));
        sock->flush();
        sock->disconnectFromHost();
        return;
    }

    if (policy == LanShareConfig::ReceivePolicy::TrustedOnly) {
        sock->write(LanProtocol::buildAckFrame(
          QStringLiteral("rejected"),
          QStringLiteral("对方仅接收已信任设备发送的内容")));
        sock->flush();
        sock->disconnectFromHost();
        return;
    }

    // ConfirmFirst：陌生设备首次发送，弹出不抢焦点的右下角确认卡片
    const quint64 transferId = m_nextTransferId++;
    PendingTransfer pt;
    pt.id = transferId;
    pt.socket = sock;
    pt.payload = payload;
    pt.decisionTimer = new QTimer(this);
    pt.decisionTimer->setSingleShot(true);
    pt.decisionTimer->setInterval(kDecisionTimeoutMs);
    connect(pt.decisionTimer, &QTimer::timeout, this, [this, transferId]() {
        respondToIncoming(transferId, false, false);
    });
    m_pendingTransfers.insert(transferId, pt);
    pt.decisionTimer->start();

    emit incomingConfirmationRequired(transferId, payload);
}

void LanShareService::respondToIncoming(quint64 transferId,
                                        bool accept,
                                        bool trustPeer)
{
    if (!m_pendingTransfers.contains(transferId)) {
        return;
    }
    PendingTransfer pt = m_pendingTransfers.take(transferId);
    if (pt.decisionTimer) {
        pt.decisionTimer->stop();
        pt.decisionTimer->deleteLater();
    }

    QTcpSocket* sock = pt.socket.data();
    if (!accept) {
        if (sock && sock->state() == QAbstractSocket::ConnectedState) {
            sock->write(LanProtocol::buildAckFrame(
              QStringLiteral("rejected"), QStringLiteral("对方拒绝接收")));
            sock->flush();
            sock->disconnectFromHost();
        }
        return;
    }

    QByteArray newKey;
    if (trustPeer) {
        newKey = LanCrypto::generateRandomBytes(32);
        LanShareConfig::TrustedPeer tp;
        tp.deviceId = pt.payload.senderId;
        tp.deviceName = pt.payload.senderName;
        tp.lastIp = pt.payload.senderAddress;
        tp.sharedKey32 = newKey;
        tp.trustedAtSec = QDateTime::currentSecsSinceEpoch();
        saveTrustedPeer(tp);
    }

    emit payloadReceived(pt.payload);

    if (sock && sock->state() == QAbstractSocket::ConnectedState) {
        if (trustPeer && newKey.size() == 32) {
            sock->write(LanProtocol::buildAckFrame(
              QStringLiteral("paired_ok"), QString(), newKey));
        } else {
            sock->write(LanProtocol::buildAckFrame(QStringLiteral("ok")));
        }
        sock->flush();
        sock->disconnectFromHost();
    }
}

void LanShareService::sendImage(const LanProtocol::PeerInfo& peer,
                                const QImage& image)
{
    if (image.isNull()) {
        emit sendFinished(
          false, peer.deviceName, QStringLiteral("图片为空，无法发送"));
        return;
    }
    QString fmt;
    const QByteArray imgBytes = LanProtocol::encodeImageBytes(image, fmt);
    if (imgBytes.isEmpty()) {
        emit sendFinished(
          false,
          peer.deviceName,
          QStringLiteral("图片体积超过 25 MB 上限，无法发送"));
        return;
    }

    LanProtocol::Payload p;
    p.type = LanProtocol::PayloadType::Image;
    p.width = image.width();
    p.height = image.height();
    sendFrameToPeer(peer, p, imgBytes, fmt);
}

void LanShareService::sendText(const LanProtocol::PeerInfo& peer,
                               const QString& text)
{
    if (text.isEmpty()) {
        emit sendFinished(
          false, peer.deviceName, QStringLiteral("文本内容为空"));
        return;
    }
    const QByteArray utf8 = text.toUtf8();
    LanProtocol::Payload p;
    p.type = LanProtocol::PayloadType::Text;
    p.charCount = text.size();
    p.preview = text.simplified().left(80);
    sendFrameToPeer(peer, p, utf8, QString());
}

void LanShareService::sendFrameToPeer(const LanProtocol::PeerInfo& peer,
                                      const LanProtocol::Payload& basePayload,
                                      const QByteArray& rawBytes,
                                      const QString& imageFormat)
{
    LanProtocol::Payload p = basePayload;
    p.senderId = selfDeviceId();
    p.senderName = selfDeviceName();

    QByteArray aesKey;
    QString keyMode = QStringLiteral("none");
    LanShareConfig::TrustedPeer tp;
    if (lookupTrustedPeer(peer.deviceId, tp) && tp.sharedKey32.size() == 32) {
        aesKey = tp.sharedKey32;
        keyMode = QStringLiteral("peer");
    } else if (!selfPassphrase().isEmpty()) {
        aesKey =
          LanCrypto::deriveKeyFromPassphrase(selfPassphrase(), QByteArray());
        keyMode = QStringLiteral("room");
    }

    QString buildErr;
    const QByteArray frameBytes = LanProtocol::buildTransferFrame(
      p, rawBytes, imageFormat, aesKey, keyMode, &buildErr);
    if (frameBytes.isEmpty()) {
        emit sendFinished(false, peer.deviceName, buildErr);
        return;
    }

    struct OutboundState
    {
        bool done{ false };
        QByteArray rxBuf;
    };

    auto* sock = new QTcpSocket(this);
    m_activeOutboundSockets.append(sock);
    auto* ackTimer = new QTimer(sock);
    ackTimer->setSingleShot(true);
    auto state = std::make_shared<OutboundState>();
    QPointer<LanShareService> self(this);
    QPointer<QTcpSocket> sockPtr(sock);

    auto finish = [self, sockPtr, ackTimer, state, peerName = peer.deviceName](
                    bool ok, const QString& msg) {
        if (state->done) {
            return;
        }
        state->done = true;
        if (ackTimer) {
            ackTimer->stop();
        }
        if (self && sockPtr) {
            self->m_activeOutboundSockets.removeAll(sockPtr);
        }
        if (sockPtr) {
            sockPtr->disconnect();
            sockPtr->abort();
            sockPtr->deleteLater();
        }
        if (self) {
            emit self->sendFinished(ok, peerName, msg);
        }
    };

    connect(ackTimer, &QTimer::timeout, sock, [finish]() {
        finish(false, QStringLiteral("连接或等待对方确认超时"));
    });

    connect(sock, &QTcpSocket::connected, sock, [sockPtr, frameBytes, ackTimer]() {
        if (!sockPtr) {
            return;
        }
        if (ackTimer) {
            ackTimer->start(kAckTimeoutMs);
        }
        sockPtr->write(frameBytes);
        sockPtr->flush();
    });

    connect(sock, &QTcpSocket::readyRead, this, [self, sockPtr, state, peer, finish]() {
        if (!sockPtr || state->done) {
            return;
        }
        state->rxBuf.append(sockPtr->readAll());
        if (!state->rxBuf.contains('\n')) {
            return;
        }
        QString status;
        QString msg;
        QByteArray pairedKey;
        if (!LanProtocol::parseAckFrame(state->rxBuf, status, msg, pairedKey)) {
            finish(false, QStringLiteral("对方返回了无效响应"));
            return;
        }
        if (status == QLatin1String("paired_ok")) {
            if (self && pairedKey.size() == 32 && !peer.deviceId.isEmpty()) {
                LanShareConfig::TrustedPeer newTp;
                newTp.deviceId = peer.deviceId;
                newTp.deviceName = peer.deviceName;
                newTp.lastIp = peer.address;
                newTp.sharedKey32 = pairedKey;
                newTp.trustedAtSec = QDateTime::currentSecsSinceEpoch();
                self->saveTrustedPeer(newTp);
            }
            if (self && !self->m_useIsolatedProfile && !peer.deviceId.isEmpty()) {
                LanShareConfig::setRecentPeerId(peer.deviceId);
            }
            finish(true, QStringLiteral("已加密送达并建立设备信任"));
        } else if (status == QLatin1String("ok")) {
            if (self && !self->m_useIsolatedProfile && !peer.deviceId.isEmpty()) {
                LanShareConfig::setRecentPeerId(peer.deviceId);
            }
            finish(true, QStringLiteral("已送达对方剪贴板"));
        } else {
            finish(false,
                   msg.isEmpty() ? QStringLiteral("对方未接收该内容") : msg);
        }
    });

    connect(sock,
            &QTcpSocket::errorOccurred,
            sock,
            [finish, sockPtr](QAbstractSocket::SocketError) {
                const QString errStr = sockPtr ? sockPtr->errorString()
                                               : QStringLiteral("连接已中断");
                finish(false,
                       QStringLiteral("网络传输失败：%1").arg(errStr));
            });

    ackTimer->start(kConnectTimeoutMs);
    sock->connectToHost(peer.address, peer.tcpPort);
}
