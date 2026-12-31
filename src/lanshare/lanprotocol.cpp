// SPDX-License-Identifier: GPL-3.0-or-later

#include "lanprotocol.h"
#include "lancrypto.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonDocument>
#include <QUuid>
#include <QtEndian>

namespace LanProtocol {

namespace {

constexpr char kMagicBytes[4] = { 'A', 'P', 'I', 'N' };

quint32 readBe32(const char* p)
{
    return qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(p));
}

void writeBe32(QByteArray& dst, quint32 val)
{
    char buf[4];
    qToBigEndian<quint32>(val, reinterpret_cast<uchar*>(buf));
    dst.append(buf, 4);
}

} // namespace

QString normalizeIpv4String(const QHostAddress& addr)
{
    bool ok = false;
    const quint32 ip4 = addr.toIPv4Address(&ok);
    if (ok) {
        return QHostAddress(ip4).toString();
    }
    return addr.toString();
}

bool isPrivateLanAddress(const QHostAddress& addr)
{
    if (addr.isNull()) {
        return false;
    }
    bool ok = false;
    const quint32 ip = addr.toIPv4Address(&ok);
    if (!ok) {
        return addr.isLoopback();
    }
    const quint8 b0 = static_cast<quint8>((ip >> 24) & 0xFF);
    const quint8 b1 = static_cast<quint8>((ip >> 16) & 0xFF);

    // 127.0.0.0/8 (loopback)
    if (b0 == 127) {
        return true;
    }
    // 10.0.0.0/8
    if (b0 == 10) {
        return true;
    }
    // 172.16.0.0/12
    if (b0 == 172 && b1 >= 16 && b1 <= 31) {
        return true;
    }
    // 192.168.0.0/16
    if (b0 == 192 && b1 == 168) {
        return true;
    }
    // 169.254.0.0/16 (link-local)
    if (b0 == 169 && b1 == 254) {
        return true;
    }
    return false;
}

QByteArray encodeImageBytes(const QImage& image, QString& outFormat)
{
    if (image.isNull()) {
        outFormat.clear();
        return {};
    }
    QByteArray pngBytes;
    {
        QBuffer buf(&pngBytes);
        buf.open(QIODevice::WriteOnly);
        if (image.save(&buf, "PNG")) {
            outFormat = QStringLiteral("png");
            if (static_cast<quint32>(pngBytes.size()) <= kMaxImageBytes) {
                return pngBytes;
            }
        }
    }

    for (const int quality : { 92, 82, 70 }) {
        QByteArray webpBytes;
        QBuffer buf(&webpBytes);
        buf.open(QIODevice::WriteOnly);
        if (image.save(&buf, "WEBP", quality) &&
            static_cast<quint32>(webpBytes.size()) <= kMaxImageBytes) {
            outFormat = QStringLiteral("webp");
            return webpBytes;
        }
    }

    outFormat.clear();
    return {};
}

QByteArray buildHeaderAad(const QJsonObject& header)
{
    const QString s = QStringLiteral("%1|%2|%3|%4|%5|%6")
                        .arg(header.value(QStringLiteral("type")).toString(),
                             header.value(QStringLiteral("senderId")).toString(),
                             header.value(QStringLiteral("sha256")).toString(),
                             QString::number(
                               header.value(QStringLiteral("ts")).toInteger()),
                             header.value(QStringLiteral("reqId")).toString(),
                             header.value(QStringLiteral("keyMode")).toString());
    return s.toUtf8();
}

QByteArray buildTransferFrame(const Payload& payload,
                              const QByteArray& rawBytes,
                              const QString& imageFormat,
                              const QByteArray& aesKey32,
                              const QString& keyMode,
                              QString* outError)
{
    if (rawBytes.isEmpty()) {
        if (outError) {
            *outError = QStringLiteral("发送内容不能为空");
        }
        return {};
    }
    const quint32 maxAllowed = (payload.type == PayloadType::Image)
                                 ? kMaxImageBytes
                                 : kMaxTextBytes;
    if (static_cast<quint32>(rawBytes.size()) > maxAllowed) {
        if (outError) {
            *outError = QStringLiteral("内容体积超过局域网传输限制");
        }
        return {};
    }

    const qint64 ts = payload.timestampSec > 0
                        ? payload.timestampSec
                        : QDateTime::currentSecsSinceEpoch();
    const QString reqId =
      payload.requestId.isEmpty()
        ? QUuid::createUuid().toString(QUuid::WithoutBraces)
        : payload.requestId;
    const QString shaHex = QString::fromLatin1(
      QCryptographicHash::hash(rawBytes, QCryptographicHash::Sha256).toHex());

    QJsonObject hdr;
    hdr.insert(QStringLiteral("type"),
               payload.type == PayloadType::Image ? QStringLiteral("image")
                                                  : QStringLiteral("text"));
    if (!imageFormat.isEmpty()) {
        hdr.insert(QStringLiteral("format"), imageFormat);
    }
    hdr.insert(QStringLiteral("senderId"), payload.senderId);
    hdr.insert(QStringLiteral("senderName"), payload.senderName);
    hdr.insert(QStringLiteral("width"), payload.width);
    hdr.insert(QStringLiteral("height"), payload.height);
    hdr.insert(QStringLiteral("charCount"), payload.charCount);
    hdr.insert(QStringLiteral("preview"), payload.preview.left(80));
    hdr.insert(QStringLiteral("sha256"), shaHex);
    hdr.insert(QStringLiteral("ts"), ts);
    hdr.insert(QStringLiteral("reqId"), reqId);
    hdr.insert(
      QStringLiteral("keyMode"),
      aesKey32.size() == 32 ? keyMode : QStringLiteral("none"));

    quint8 flags = 0;
    QByteArray wirePayload = rawBytes;
    if (aesKey32.size() == 32) {
        QByteArray nonce;
        QByteArray ciphertext;
        QByteArray tag;
        if (!LanCrypto::encryptAesGcm(
              aesKey32, rawBytes, buildHeaderAad(hdr), nonce, ciphertext, tag)) {
            if (outError) {
                *outError = QStringLiteral("AES-256-GCM 加密失败");
            }
            return {};
        }
        flags |= kFlagEncrypted;
        hdr.insert(QStringLiteral("nonce"),
                   QString::fromLatin1(nonce.toBase64()));
        hdr.insert(QStringLiteral("tag"), QString::fromLatin1(tag.toBase64()));
        wirePayload = ciphertext;
    }

    const QByteArray hdrBytes =
      QJsonDocument(hdr).toJson(QJsonDocument::Compact);
    if (static_cast<quint32>(hdrBytes.size()) > kMaxHeaderBytes) {
        if (outError) {
            *outError = QStringLiteral("协议头超出长度限制");
        }
        return {};
    }

    QByteArray out;
    out.reserve(14 + hdrBytes.size() + wirePayload.size());
    out.append(kMagicBytes, 4);
    out.append(static_cast<char>(kProtocolVersion));
    out.append(static_cast<char>(flags));
    writeBe32(out, static_cast<quint32>(hdrBytes.size()));
    writeBe32(out, static_cast<quint32>(wirePayload.size()));
    out.append(hdrBytes);
    out.append(wirePayload);
    return out;
}

QByteArray buildDiscoverDatagram(const QString& senderId,
                                 const QString& senderName,
                                 quint16 replyPort)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("magic"), QStringLiteral("APIN_LAN"));
    obj.insert(QStringLiteral("v"), 1);
    obj.insert(QStringLiteral("op"), QStringLiteral("discover"));
    obj.insert(QStringLiteral("id"), senderId);
    obj.insert(QStringLiteral("name"), senderName);
    obj.insert(QStringLiteral("replyPort"), static_cast<int>(replyPort));
    return QJsonDocument(obj).toJson(QJsonDocument::Compact);
}

QByteArray buildAnnounceDatagram(const QString& deviceId,
                                 const QString& deviceName,
                                 quint16 tcpPort,
                                 bool requiresAuth)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("magic"), QStringLiteral("APIN_LAN"));
    obj.insert(QStringLiteral("v"), 1);
    obj.insert(QStringLiteral("op"), QStringLiteral("announce"));
    obj.insert(QStringLiteral("id"), deviceId);
    obj.insert(QStringLiteral("name"), deviceName);
    obj.insert(QStringLiteral("tcpPort"), static_cast<int>(tcpPort));
    obj.insert(QStringLiteral("enc"), requiresAuth);
    return QJsonDocument(obj).toJson(QJsonDocument::Compact);
}

bool parseDiscoveryDatagram(const QByteArray& data,
                            const QHostAddress& senderAddr,
                            QString& outOp,
                            PeerInfo& outPeer,
                            quint16& outReplyPort)
{
    if (data.isEmpty() || data.size() > 2048 ||
        !isPrivateLanAddress(senderAddr)) {
        return false;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(data);
    if (!doc.isObject()) {
        return false;
    }
    const QJsonObject obj = doc.object();
    if (obj.value(QStringLiteral("magic")).toString() !=
          QStringLiteral("APIN_LAN") ||
        obj.value(QStringLiteral("v")).toInt() != 1) {
        return false;
    }
    outOp = obj.value(QStringLiteral("op")).toString();
    outPeer.deviceId = obj.value(QStringLiteral("id")).toString();
    outPeer.deviceName = obj.value(QStringLiteral("name")).toString();
    outPeer.address = normalizeIpv4String(senderAddr);
    outPeer.tcpPort =
      static_cast<quint16>(obj.value(QStringLiteral("tcpPort")).toInt(0));
    outPeer.requiresAuth = obj.value(QStringLiteral("enc")).toBool(false);
    outPeer.lastSeenMs = QDateTime::currentMSecsSinceEpoch();
    outReplyPort =
      static_cast<quint16>(obj.value(QStringLiteral("replyPort")).toInt(0));
    return !outPeer.deviceId.isEmpty();
}

QByteArray buildAckFrame(const QString& status,
                         const QString& message,
                         const QByteArray& pairedKey32)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("status"), status);
    if (!message.isEmpty()) {
        obj.insert(QStringLiteral("message"), message);
    }
    if (pairedKey32.size() == 32) {
        obj.insert(QStringLiteral("pairedKey"),
                   QString::fromLatin1(pairedKey32.toBase64()));
    }
    return QJsonDocument(obj).toJson(QJsonDocument::Compact) + '\n';
}

bool parseAckFrame(const QByteArray& data,
                   QString& outStatus,
                   QString& outMessage,
                   QByteArray& outPairedKey32)
{
    const QByteArray trimmed = data.trimmed();
    const QJsonDocument doc = QJsonDocument::fromJson(trimmed);
    if (!doc.isObject()) {
        return false;
    }
    const QJsonObject obj = doc.object();
    outStatus = obj.value(QStringLiteral("status")).toString();
    outMessage = obj.value(QStringLiteral("message")).toString();
    const QString keyB64 = obj.value(QStringLiteral("pairedKey")).toString();
    outPairedKey32 =
      keyB64.isEmpty() ? QByteArray() : QByteArray::fromBase64(keyB64.toLatin1());
    return !outStatus.isEmpty();
}

void FrameParser::reset()
{
    m_state = State::ReadingPrefix;
    m_buffer.clear();
    m_headerLen = 0;
    m_payloadLen = 0;
    m_frame = ParsedFrame{};
    m_error.clear();
}

void FrameParser::append(const QByteArray& chunk)
{
    if (m_state == State::Complete || m_state == State::Error ||
        chunk.isEmpty()) {
        return;
    }
    m_buffer.append(chunk);

    if (m_state == State::ReadingPrefix) {
        if (m_buffer.size() < kPrefixSize) {
            return;
        }
        if (memcmp(m_buffer.constData(), kMagicBytes, 4) != 0) {
            m_state = State::Error;
            m_error = QStringLiteral("非法协议魔数");
            m_buffer.clear();
            return;
        }
        const quint8 ver = static_cast<quint8>(m_buffer.at(4));
        if (ver != kProtocolVersion) {
            m_state = State::Error;
            m_error = QStringLiteral("不支持的协议版本");
            m_buffer.clear();
            return;
        }
        const quint8 flags = static_cast<quint8>(m_buffer.at(5));
        m_frame.encrypted = (flags & kFlagEncrypted) != 0;
        m_headerLen = readBe32(m_buffer.constData() + 6);
        m_payloadLen = readBe32(m_buffer.constData() + 10);

        if (m_headerLen == 0 || m_headerLen > kMaxHeaderBytes ||
            m_payloadLen == 0 || m_payloadLen > (kMaxImageBytes + 4096)) {
            m_state = State::Error;
            m_error = QStringLiteral("协议头或载荷长度超出安全上限");
            m_buffer.clear();
            return;
        }

        m_buffer.remove(0, kPrefixSize);
        m_state = State::ReadingBody;
    }

    if (m_state == State::ReadingBody) {
        const quint64 totalNeeded =
          static_cast<quint64>(m_headerLen) + static_cast<quint64>(m_payloadLen);
        if (static_cast<quint64>(m_buffer.size()) < totalNeeded) {
            return;
        }

        const QByteArray hdrBytes =
          m_buffer.left(static_cast<int>(m_headerLen));
        const QJsonDocument doc = QJsonDocument::fromJson(hdrBytes);
        if (!doc.isObject()) {
            m_state = State::Error;
            m_error = QStringLiteral("协议头 JSON 解析失败");
            m_buffer.clear();
            return;
        }

        m_frame.header = doc.object();
        m_frame.payloadBytes =
          m_buffer.mid(static_cast<int>(m_headerLen),
                       static_cast<int>(m_payloadLen));
        m_buffer.clear();
        m_state = State::Complete;
    }
}

} // namespace LanProtocol
