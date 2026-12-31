// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QHostAddress>
#include <QImage>
#include <QJsonObject>
#include <QString>

namespace LanProtocol {

constexpr quint16 kDiscoveryPort = 47832;
constexpr quint8 kProtocolVersion = 1;
constexpr quint8 kFlagEncrypted = 0x01;
constexpr quint32 kMaxHeaderBytes = 16 * 1024;
constexpr quint32 kMaxTextBytes = 2 * 1024 * 1024;
constexpr quint32 kMaxImageBytes = 25 * 1024 * 1024;
constexpr qint64 kMaxTimestampSkewSec = 300;

enum class PayloadType
{
    Unknown = 0,
    Image = 1,
    Text = 2
};

struct PeerInfo
{
    QString deviceId;
    QString deviceName;
    QString address;
    quint16 tcpPort{ 0 };
    bool requiresAuth{ false };
    bool isManual{ false };
    bool isTrusted{ false };
    qint64 lastSeenMs{ 0 };
};

struct Payload
{
    PayloadType type{ PayloadType::Unknown };
    QImage image;
    QString text;
    QString senderId;
    QString senderName;
    QString senderAddress;
    QString sha256Hex;
    QString safetyCode;
    QString requestId;
    QString keyMode;
    bool encrypted{ false };
    qint64 timestampSec{ 0 };
    int width{ 0 };
    int height{ 0 };
    int charCount{ 0 };
    QString preview;
};

struct ParsedFrame
{
    bool encrypted{ false };
    QJsonObject header;
    QByteArray payloadBytes;
};

bool isPrivateLanAddress(const QHostAddress& addr);
QString normalizeIpv4String(const QHostAddress& addr);

QByteArray encodeImageBytes(const QImage& image, QString& outFormat);
QByteArray buildHeaderAad(const QJsonObject& header);

QByteArray buildTransferFrame(const Payload& payload,
                              const QByteArray& rawBytes,
                              const QString& imageFormat,
                              const QByteArray& aesKey32,
                              const QString& keyMode,
                              QString* outError = nullptr);

QByteArray buildDiscoverDatagram(const QString& senderId,
                                 const QString& senderName,
                                 quint16 replyPort);
QByteArray buildAnnounceDatagram(const QString& deviceId,
                                 const QString& deviceName,
                                 quint16 tcpPort,
                                 bool requiresAuth);

bool parseDiscoveryDatagram(const QByteArray& data,
                            const QHostAddress& senderAddr,
                            QString& outOp,
                            PeerInfo& outPeer,
                            quint16& outReplyPort);

QByteArray buildAckFrame(const QString& status,
                         const QString& message = QString(),
                         const QByteArray& pairedKey32 = QByteArray());
bool parseAckFrame(const QByteArray& data,
                   QString& outStatus,
                   QString& outMessage,
                   QByteArray& outPairedKey32);

class FrameParser
{
public:
    enum class State
    {
        ReadingPrefix,
        ReadingBody,
        Complete,
        Error
    };

    void append(const QByteArray& chunk);
    State state() const { return m_state; }
    QString errorMessage() const { return m_error; }
    const ParsedFrame& frame() const { return m_frame; }
    void reset();

private:
    static constexpr int kPrefixSize = 14;
    State m_state{ State::ReadingPrefix };
    QByteArray m_buffer;
    quint32 m_headerLen{ 0 };
    quint32 m_payloadLen{ 0 };
    ParsedFrame m_frame;
    QString m_error;
};

} // namespace LanProtocol

Q_DECLARE_METATYPE(LanProtocol::Payload)
Q_DECLARE_METATYPE(LanProtocol::PeerInfo)
