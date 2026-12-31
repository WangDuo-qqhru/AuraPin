// SPDX-License-Identifier: GPL-3.0-or-later

#include "lanshare/lancrypto.h"
#include "lanshare/lanprotocol.h"
#include "lanshare/lanshareconfig.h"
#include "lanshare/lanshareservice.h"

#include <QColor>
#include <QImage>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest/QtTest>

class TestLanTransfer : public QObject
{
    Q_OBJECT

private slots:
    void testPrivateLanAddressFilter()
    {
        QVERIFY(LanProtocol::isPrivateLanAddress(
          QHostAddress(QStringLiteral("127.0.0.1"))));
        QVERIFY(LanProtocol::isPrivateLanAddress(
          QHostAddress(QStringLiteral("192.168.1.50"))));
        QVERIFY(LanProtocol::isPrivateLanAddress(
          QHostAddress(QStringLiteral("10.20.30.40"))));
        QVERIFY(LanProtocol::isPrivateLanAddress(
          QHostAddress(QStringLiteral("172.16.5.9"))));
        QVERIFY(LanProtocol::isPrivateLanAddress(
          QHostAddress(QStringLiteral("172.31.255.1"))));

        QVERIFY(!LanProtocol::isPrivateLanAddress(
          QHostAddress(QStringLiteral("8.8.8.8"))));
        QVERIFY(!LanProtocol::isPrivateLanAddress(
          QHostAddress(QStringLiteral("172.32.0.1"))));
        QVERIFY(!LanProtocol::isPrivateLanAddress(
          QHostAddress(QStringLiteral("1.1.1.1"))));
    }

    void testAesGcmCryptoRoundTripAndTamper()
    {
        const QByteArray key1 =
          LanCrypto::deriveKeyFromPassphrase(QStringLiteral("AuraTeam#2026"),
                                             QByteArray());
        const QByteArray key2 =
          LanCrypto::deriveKeyFromPassphrase(QStringLiteral("WrongPass"),
                                             QByteArray());
        QCOMPARE(key1.size(), 32);
        QVERIFY(key1 != key2);

        const QByteArray plain =
          QByteArray("Hello AuraPin v3.0.0 中文加密测试 🚀");
        const QByteArray aad = QByteArray("aad-header-v1");
        QByteArray nonce;
        QByteArray cipher;
        QByteArray tag;

        QVERIFY(LanCrypto::encryptAesGcm(key1, plain, aad, nonce, cipher, tag));
        QCOMPARE(nonce.size(), 12);
        QCOMPARE(tag.size(), 16);
        QVERIFY(cipher != plain);

        QByteArray decrypted;
        QVERIFY(LanCrypto::decryptAesGcm(key1, nonce, cipher, tag, aad, decrypted));
        QCOMPARE(decrypted, plain);

        // 错密钥失败
        QByteArray badOut;
        QVERIFY(!LanCrypto::decryptAesGcm(key2, nonce, cipher, tag, aad, badOut));

        // 密文篡改失败
        QByteArray tamperedCipher = cipher;
        tamperedCipher[0] = static_cast<char>(tamperedCipher[0] ^ 0xFF);
        QVERIFY(!LanCrypto::decryptAesGcm(
          key1, nonce, tamperedCipher, tag, aad, badOut));

        // AAD 篡改失败
        QVERIFY(!LanCrypto::decryptAesGcm(
          key1, nonce, cipher, tag, QByteArray("aad-tampered"), badOut));
    }

    void testProtocolFrameChunkedAndGuards()
    {
        LanProtocol::Payload p;
        p.type = LanProtocol::PayloadType::Text;
        p.senderId = QStringLiteral("sender-1");
        p.senderName = QStringLiteral("PC-A");
        p.charCount = 12;
        p.preview = QStringLiteral("Hello World!");

        const QByteArray key = LanCrypto::generateRandomBytes(32);
        const QByteArray frame = LanProtocol::buildTransferFrame(
          p, QByteArray("Hello World!"), QString(), key, QStringLiteral("peer"));
        QVERIFY(!frame.isEmpty());

        // 分片半包解析
        LanProtocol::FrameParser parser;
        for (int i = 0; i < frame.size(); i += 7) {
            parser.append(frame.mid(i, 7));
        }
        QCOMPARE(parser.state(), LanProtocol::FrameParser::State::Complete);
        QVERIFY(parser.frame().encrypted);

        // 非法魔数拒绝
        LanProtocol::FrameParser badMagic;
        badMagic.append(QByteArray("BAD!000000000000"));
        QCOMPARE(badMagic.state(), LanProtocol::FrameParser::State::Error);

        // 超限长度拒绝
        LanProtocol::FrameParser badLen;
        QByteArray overLen;
        overLen.append("APIN", 4);
        overLen.append(char(1));
        overLen.append(char(0));
        overLen.append(QByteArray::fromHex("00000100")); // hdr=256
        overLen.append(QByteArray::fromHex("7FFFFFFF")); // payload=2GB
        badLen.append(overLen);
        QCOMPARE(badLen.state(), LanProtocol::FrameParser::State::Error);
    }

    void testLoopbackTextAndImageTransfer()
    {
        LanShareService senderSvc(nullptr, false);
        LanShareService receiverSvc(nullptr, false);
        senderSvc.setIsolatedProfileForTests(
          QStringLiteral("dev-a"),
          QStringLiteral("Sender-PC"),
          LanShareConfig::ReceivePolicy::ConfirmFirst);
        receiverSvc.setIsolatedProfileForTests(
          QStringLiteral("dev-b"),
          QStringLiteral("Receiver-PC"),
          LanShareConfig::ReceivePolicy::AutoAcceptAll);

        QVERIFY(senderSvc.start());
        QVERIFY(receiverSvc.start());
        QVERIFY(receiverSvc.tcpListenPort() > 0);

        LanProtocol::PeerInfo targetPeer;
        targetPeer.deviceId = QStringLiteral("dev-b");
        targetPeer.deviceName = QStringLiteral("Receiver-PC");
        targetPeer.address = QStringLiteral("127.0.0.1");
        targetPeer.tcpPort = receiverSvc.tcpListenPort();

        // 1. 端到端传文字
        QSignalSpy rxSpy(&receiverSvc, &LanShareService::payloadReceived);
        QSignalSpy txSpy(&senderSvc, &LanShareService::sendFinished);

        const QString msg = QStringLiteral("跨电脑测试文本：Line1\nLine2 ✨ AuraPin v3.0.0");
        senderSvc.sendText(targetPeer, msg);

        QTRY_COMPARE_WITH_TIMEOUT(rxSpy.count(), 1, 5000);
        QTRY_COMPARE_WITH_TIMEOUT(txSpy.count(), 1, 5000);
        QCOMPARE(txSpy.at(0).at(0).toBool(), true);
        const auto rxTextPayload =
          rxSpy.at(0).at(0).value<LanProtocol::Payload>();
        QCOMPARE(rxTextPayload.type, LanProtocol::PayloadType::Text);
        QCOMPARE(rxTextPayload.text, msg);

        // 2. 端到端传图片
        rxSpy.clear();
        txSpy.clear();
        QImage img(64, 48, QImage::Format_ARGB32);
        img.fill(QColor(18, 128, 255));
        img.setPixelColor(10, 10, QColor(255, 64, 120));

        senderSvc.sendImage(targetPeer, img);
        QTRY_COMPARE_WITH_TIMEOUT(rxSpy.count(), 1, 5000);
        QTRY_COMPARE_WITH_TIMEOUT(txSpy.count(), 1, 5000);
        QCOMPARE(txSpy.at(0).at(0).toBool(), true);
        const auto rxImgPayload =
          rxSpy.at(0).at(0).value<LanProtocol::Payload>();
        QCOMPARE(rxImgPayload.type, LanProtocol::PayloadType::Image);
        QCOMPARE(rxImgPayload.image.size(), QSize(64, 48));
        QCOMPARE(rxImgPayload.image.pixelColor(10, 10), QColor(255, 64, 120));
    }

    void testTrustBindingAndRoomPassphraseSecurity()
    {
        LanShareService senderSvc(nullptr, false);
        LanShareService receiverSvc(nullptr, false);
        senderSvc.setIsolatedProfileForTests(
          QStringLiteral("dev-a"),
          QStringLiteral("Alice-PC"),
          LanShareConfig::ReceivePolicy::ConfirmFirst);
        receiverSvc.setIsolatedProfileForTests(
          QStringLiteral("dev-b"),
          QStringLiteral("Bob-PC"),
          LanShareConfig::ReceivePolicy::ConfirmFirst);

        QVERIFY(senderSvc.start());
        QVERIFY(receiverSvc.start());

        LanProtocol::PeerInfo bobPeer;
        bobPeer.deviceId = QStringLiteral("dev-b");
        bobPeer.deviceName = QStringLiteral("Bob-PC");
        bobPeer.address = QStringLiteral("127.0.0.1");
        bobPeer.tcpPort = receiverSvc.tcpListenPort();

        // 1. 陌生设备首次发送触发确认，点击「始终信任并接收」完成双向 256-bit 密钥绑定
        QSignalSpy promptSpy(
          &receiverSvc, &LanShareService::incomingConfirmationRequired);
        QSignalSpy rxSpy(&receiverSvc, &LanShareService::payloadReceived);
        QSignalSpy txSpy(&senderSvc, &LanShareService::sendFinished);

        senderSvc.sendText(bobPeer, QStringLiteral("First pairing message"));
        QTRY_COMPARE_WITH_TIMEOUT(promptSpy.count(), 1, 5000);
        const quint64 transferId = promptSpy.at(0).at(0).toULongLong();
        receiverSvc.respondToIncoming(transferId, true, true);

        QTRY_COMPARE_WITH_TIMEOUT(rxSpy.count(), 1, 5000);
        QTRY_COMPARE_WITH_TIMEOUT(txSpy.count(), 1, 5000);
        QCOMPARE(txSpy.at(0).at(0).toBool(), true);

        LanShareConfig::TrustedPeer senderStoredBob;
        LanShareConfig::TrustedPeer receiverStoredAlice;
        QVERIFY(senderSvc.findIsolatedTrustedPeerForTests(
          QStringLiteral("dev-b"), senderStoredBob));
        QVERIFY(receiverSvc.findIsolatedTrustedPeerForTests(
          QStringLiteral("dev-a"), receiverStoredAlice));
        QCOMPARE(senderStoredBob.sharedKey32.size(), 32);
        QCOMPARE(senderStoredBob.sharedKey32, receiverStoredAlice.sharedKey32);

        // 2. 第二次发送无需确认且自动走 AES-256-GCM 加密
        promptSpy.clear();
        rxSpy.clear();
        txSpy.clear();
        senderSvc.sendText(bobPeer, QStringLiteral("Second encrypted message"));
        QTRY_COMPARE_WITH_TIMEOUT(rxSpy.count(), 1, 5000);
        QTRY_COMPARE_WITH_TIMEOUT(txSpy.count(), 1, 5000);
        QCOMPARE(promptSpy.count(), 0);
        const auto secondRx = rxSpy.at(0).at(0).value<LanProtocol::Payload>();
        QVERIFY(secondRx.encrypted);
        QCOMPARE(secondRx.text, QStringLiteral("Second encrypted message"));

        // 3. 共享口令不匹配时自动拒绝并返回 auth_failed
        LanShareService roomSender(nullptr, false);
        LanShareService roomReceiver(nullptr, false);
        roomSender.setIsolatedProfileForTests(
          QStringLiteral("dev-c"),
          QStringLiteral("Carol-PC"),
          LanShareConfig::ReceivePolicy::ConfirmFirst,
          QStringLiteral("Wrong-Pass"));
        roomReceiver.setIsolatedProfileForTests(
          QStringLiteral("dev-d"),
          QStringLiteral("Dave-PC"),
          LanShareConfig::ReceivePolicy::ConfirmFirst,
          QStringLiteral("Right-Pass"));
        QVERIFY(roomSender.start());
        QVERIFY(roomReceiver.start());

        LanProtocol::PeerInfo davePeer;
        davePeer.deviceId = QStringLiteral("dev-d");
        davePeer.deviceName = QStringLiteral("Dave-PC");
        davePeer.address = QStringLiteral("127.0.0.1");
        davePeer.tcpPort = roomReceiver.tcpListenPort();

        QSignalSpy roomRxSpy(&roomReceiver, &LanShareService::payloadReceived);
        QSignalSpy roomTxSpy(&roomSender, &LanShareService::sendFinished);
        roomSender.sendText(davePeer, QStringLiteral("Should fail auth"));
        QTRY_COMPARE_WITH_TIMEOUT(roomTxSpy.count(), 1, 5000);
        QCOMPARE(roomTxSpy.at(0).at(0).toBool(), false);
        QCOMPARE(roomRxSpy.count(), 0);
    }

    void testOutboundFailureNoUseAfterFree()
    {
        // 向本地未监听端口快速并发发起发送，验证错误回调路径无 UAF 崩溃且正确发出 sendFinished(false)
        LanShareService sender(nullptr, false);
        sender.setIsolatedProfileForTests(
          QStringLiteral("dev-uaf"),
          QStringLiteral("UAF-Test-PC"),
          LanShareConfig::ReceivePolicy::ConfirmFirst);
        QVERIFY(sender.start());

        QTcpServer tmpServer;
        QVERIFY(tmpServer.listen(QHostAddress::LocalHost, 0));
        const quint16 deadPort = tmpServer.serverPort();
        tmpServer.close();

        LanProtocol::PeerInfo deadPeer;
        deadPeer.deviceId = QStringLiteral("dev-dead");
        deadPeer.deviceName = QStringLiteral("DeadPeer");
        deadPeer.address = QStringLiteral("127.0.0.1");
        deadPeer.tcpPort = deadPort;

        QSignalSpy txSpy(&sender, &LanShareService::sendFinished);
        sender.sendText(deadPeer, QStringLiteral("msg-1"));
        sender.sendText(deadPeer, QStringLiteral("msg-2"));
        QTRY_COMPARE_WITH_TIMEOUT(txSpy.count(), 2, 8000);
        QCOMPARE(txSpy.at(0).at(0).toBool(), false);
        QCOMPARE(txSpy.at(1).at(0).toBool(), false);
    }

    void testPendingInboundPeerDisconnectCancelsPrompt()
    {
        // 陌生设备发送后挂起等待确认，若发送端中途主动断开，应触发 incomingConfirmationCancelled 并释放槽位
        LanShareService receiver(nullptr, false);
        receiver.setIsolatedProfileForTests(
          QStringLiteral("dev-recv"),
          QStringLiteral("Recv-PC"),
          LanShareConfig::ReceivePolicy::ConfirmFirst);
        QVERIFY(receiver.start());

        QSignalSpy promptSpy(&receiver,
                             &LanShareService::incomingConfirmationRequired);
        QSignalSpy cancelSpy(&receiver,
                             &LanShareService::incomingConfirmationCancelled);

        LanProtocol::Payload payload;
        payload.type = LanProtocol::PayloadType::Text;
        payload.senderId = QStringLiteral("dev-drop");
        payload.senderName = QStringLiteral("Drop-PC");
        payload.charCount = 5;
        const QByteArray frame = LanProtocol::buildTransferFrame(
          payload, QByteArray("hello"), QString(), QByteArray(), QStringLiteral("none"));
        QVERIFY(!frame.isEmpty());

        QTcpSocket client;
        client.connectToHost(QHostAddress::LocalHost, receiver.tcpListenPort());
        QVERIFY(client.waitForConnected(2000));
        client.write(frame);
        client.flush();

        QTRY_COMPARE_WITH_TIMEOUT(promptSpy.count(), 1, 3000);
        const quint64 tid = promptSpy.at(0).at(0).toULongLong();

        client.disconnectFromHost();
        if (client.state() != QAbstractSocket::UnconnectedState) {
            client.waitForDisconnected(2000);
        }

        QTRY_COMPARE_WITH_TIMEOUT(cancelSpy.count(), 1, 3000);
        QCOMPARE(cancelSpy.at(0).at(0).toULongLong(), tid);
    }
};

QTEST_MAIN(TestLanTransfer)
#include "test_lan_transfer.moc"
