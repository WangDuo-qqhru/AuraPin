// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QString>

class LanCrypto
{
public:
    static QByteArray generateRandomBytes(int len);

    static QByteArray deriveKeyFromPassphrase(const QString& passphrase,
                                              const QByteArray& salt);

    static bool encryptAesGcm(const QByteArray& key32,
                              const QByteArray& plaintext,
                              const QByteArray& aad,
                              QByteArray& outNonce12,
                              QByteArray& outCiphertext,
                              QByteArray& outTag16);

    static bool decryptAesGcm(const QByteArray& key32,
                              const QByteArray& nonce12,
                              const QByteArray& ciphertext,
                              const QByteArray& tag16,
                              const QByteArray& aad,
                              QByteArray& outPlaintext);

    static QString computeSafetyCode(const QString& senderId,
                                     const QString& receiverId,
                                     const QString& sha256Hex);
};
