// SPDX-License-Identifier: GPL-3.0-or-later

#include "lancrypto.h"

#include <QCryptographicHash>
#include <QMessageAuthenticationCode>
#include <QRandomGenerator>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#endif

namespace {

QByteArray pbkdf2Fallback(const QByteArray& password,
                          const QByteArray& salt,
                          int iterations,
                          int keyLen)
{
    QByteArray dk;
    dk.reserve(keyLen);
    int blockIndex = 1;
    while (dk.size() < keyLen) {
        QByteArray intBe(4, 0);
        intBe[0] = static_cast<char>((blockIndex >> 24) & 0xFF);
        intBe[1] = static_cast<char>((blockIndex >> 16) & 0xFF);
        intBe[2] = static_cast<char>((blockIndex >> 8) & 0xFF);
        intBe[3] = static_cast<char>(blockIndex & 0xFF);

        QByteArray u = QMessageAuthenticationCode::hash(
          salt + intBe, password, QCryptographicHash::Sha256);
        QByteArray t = u;
        for (int i = 1; i < iterations; ++i) {
            u = QMessageAuthenticationCode::hash(
              u, password, QCryptographicHash::Sha256);
            for (int j = 0; j < t.size(); ++j) {
                t[j] = static_cast<char>(t[j] ^ u[j]);
            }
        }
        dk.append(t);
        ++blockIndex;
    }
    dk.truncate(keyLen);
    return dk;
}

} // namespace

QByteArray LanCrypto::generateRandomBytes(int len)
{
    if (len <= 0) {
        return {};
    }
    QByteArray out(len, Qt::Uninitialized);
#ifdef Q_OS_WIN
    if (BCRYPT_SUCCESS(BCryptGenRandom(
          nullptr,
          reinterpret_cast<PUCHAR>(out.data()),
          static_cast<ULONG>(out.size()),
          BCRYPT_USE_SYSTEM_PREFERRED_RNG))) {
        return out;
    }
#endif
    auto* rng = QRandomGenerator::system();
    for (int i = 0; i < len; i += 4) {
        const quint32 v = rng->generate();
        const int rem = qMin(4, len - i);
        for (int b = 0; b < rem; ++b) {
            out[i + b] = static_cast<char>((v >> (b * 8)) & 0xFF);
        }
    }
    return out;
}

QByteArray LanCrypto::deriveKeyFromPassphrase(const QString& passphrase,
                                              const QByteArray& salt)
{
    const QByteArray pw = passphrase.toUtf8();
    if (pw.isEmpty()) {
        return {};
    }
    const QByteArray actualSalt =
      salt.isEmpty() ? QByteArrayLiteral("AuraPin-LAN-v3-Salt") : salt;
    constexpr int kIterations = 60000;
    constexpr int kKeyLen = 32;

#ifdef Q_OS_WIN
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    if (BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&hAlg,
                                                   BCRYPT_SHA256_ALGORITHM,
                                                   nullptr,
                                                   BCRYPT_ALG_HANDLE_HMAC_FLAG))) {
        QByteArray key(kKeyLen, 0);
        const NTSTATUS st = BCryptDeriveKeyPBKDF2(
          hAlg,
          reinterpret_cast<PUCHAR>(const_cast<char*>(pw.constData())),
          static_cast<ULONG>(pw.size()),
          reinterpret_cast<PUCHAR>(const_cast<char*>(actualSalt.constData())),
          static_cast<ULONG>(actualSalt.size()),
          static_cast<ULONGLONG>(kIterations),
          reinterpret_cast<PUCHAR>(key.data()),
          static_cast<ULONG>(key.size()),
          0);
        BCryptCloseAlgorithmProvider(hAlg, 0);
        if (BCRYPT_SUCCESS(st)) {
            return key;
        }
    }
#endif
    return pbkdf2Fallback(pw, actualSalt, kIterations, kKeyLen);
}

bool LanCrypto::encryptAesGcm(const QByteArray& key32,
                              const QByteArray& plaintext,
                              const QByteArray& aad,
                              QByteArray& outNonce12,
                              QByteArray& outCiphertext,
                              QByteArray& outTag16)
{
    if (key32.size() != 32) {
        return false;
    }
#ifdef Q_OS_WIN
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_KEY_HANDLE hKey = nullptr;
    bool ok = false;

    do {
        if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(
              &hAlg, BCRYPT_AES_ALGORITHM, nullptr, 0))) {
            break;
        }
        if (!BCRYPT_SUCCESS(BCryptSetProperty(
              hAlg,
              BCRYPT_CHAINING_MODE,
              reinterpret_cast<PUCHAR>(
                const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_GCM)),
              static_cast<ULONG>(sizeof(BCRYPT_CHAIN_MODE_GCM)),
              0))) {
            break;
        }
        if (!BCRYPT_SUCCESS(BCryptGenerateSymmetricKey(
              hAlg,
              &hKey,
              nullptr,
              0,
              reinterpret_cast<PUCHAR>(const_cast<char*>(key32.constData())),
              static_cast<ULONG>(key32.size()),
              0))) {
            break;
        }

        outNonce12 = generateRandomBytes(12);
        outTag16 = QByteArray(16, 0);
        outCiphertext = QByteArray(plaintext.size(), 0);

        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO authInfo;
        BCRYPT_INIT_AUTH_MODE_INFO(authInfo);
        authInfo.pbNonce = reinterpret_cast<PUCHAR>(outNonce12.data());
        authInfo.cbNonce = static_cast<ULONG>(outNonce12.size());
        authInfo.pbAuthData =
          aad.isEmpty()
            ? nullptr
            : reinterpret_cast<PUCHAR>(const_cast<char*>(aad.constData()));
        authInfo.cbAuthData = static_cast<ULONG>(aad.size());
        authInfo.pbTag = reinterpret_cast<PUCHAR>(outTag16.data());
        authInfo.cbTag = static_cast<ULONG>(outTag16.size());

        unsigned char dummy = 0;
        PUCHAR ptPtr = plaintext.isEmpty()
                         ? &dummy
                         : reinterpret_cast<PUCHAR>(
                             const_cast<char*>(plaintext.constData()));
        PUCHAR ctPtr = outCiphertext.isEmpty()
                         ? &dummy
                         : reinterpret_cast<PUCHAR>(outCiphertext.data());

        ULONG bytesDone = 0;
        const NTSTATUS st = BCryptEncrypt(hKey,
                                          ptPtr,
                                          static_cast<ULONG>(plaintext.size()),
                                          &authInfo,
                                          nullptr,
                                          0,
                                          ctPtr,
                                          static_cast<ULONG>(outCiphertext.size()),
                                          &bytesDone,
                                          0);
        if (BCRYPT_SUCCESS(st)) {
            outCiphertext.truncate(static_cast<int>(bytesDone));
            ok = true;
        }
    } while (false);

    if (hKey) {
        BCryptDestroyKey(hKey);
    }
    if (hAlg) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
    }
    return ok;
#else
    Q_UNUSED(key32)
    Q_UNUSED(plaintext)
    Q_UNUSED(aad)
    Q_UNUSED(outNonce12)
    Q_UNUSED(outCiphertext)
    Q_UNUSED(outTag16)
    return false;
#endif
}

bool LanCrypto::decryptAesGcm(const QByteArray& key32,
                              const QByteArray& nonce12,
                              const QByteArray& ciphertext,
                              const QByteArray& tag16,
                              const QByteArray& aad,
                              QByteArray& outPlaintext)
{
    if (key32.size() != 32 || nonce12.size() != 12 || tag16.size() != 16) {
        return false;
    }
#ifdef Q_OS_WIN
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_KEY_HANDLE hKey = nullptr;
    bool ok = false;

    do {
        if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(
              &hAlg, BCRYPT_AES_ALGORITHM, nullptr, 0))) {
            break;
        }
        if (!BCRYPT_SUCCESS(BCryptSetProperty(
              hAlg,
              BCRYPT_CHAINING_MODE,
              reinterpret_cast<PUCHAR>(
                const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_GCM)),
              static_cast<ULONG>(sizeof(BCRYPT_CHAIN_MODE_GCM)),
              0))) {
            break;
        }
        if (!BCRYPT_SUCCESS(BCryptGenerateSymmetricKey(
              hAlg,
              &hKey,
              nullptr,
              0,
              reinterpret_cast<PUCHAR>(const_cast<char*>(key32.constData())),
              static_cast<ULONG>(key32.size()),
              0))) {
            break;
        }

        outPlaintext = QByteArray(ciphertext.size(), 0);
        QByteArray tagCopy = tag16;
        QByteArray nonceCopy = nonce12;

        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO authInfo;
        BCRYPT_INIT_AUTH_MODE_INFO(authInfo);
        authInfo.pbNonce = reinterpret_cast<PUCHAR>(nonceCopy.data());
        authInfo.cbNonce = static_cast<ULONG>(nonceCopy.size());
        authInfo.pbAuthData =
          aad.isEmpty()
            ? nullptr
            : reinterpret_cast<PUCHAR>(const_cast<char*>(aad.constData()));
        authInfo.cbAuthData = static_cast<ULONG>(aad.size());
        authInfo.pbTag = reinterpret_cast<PUCHAR>(tagCopy.data());
        authInfo.cbTag = static_cast<ULONG>(tagCopy.size());

        unsigned char dummy = 0;
        PUCHAR ctPtr = ciphertext.isEmpty()
                         ? &dummy
                         : reinterpret_cast<PUCHAR>(
                             const_cast<char*>(ciphertext.constData()));
        PUCHAR ptPtr = outPlaintext.isEmpty()
                         ? &dummy
                         : reinterpret_cast<PUCHAR>(outPlaintext.data());

        ULONG bytesDone = 0;
        const NTSTATUS st = BCryptDecrypt(hKey,
                                          ctPtr,
                                          static_cast<ULONG>(ciphertext.size()),
                                          &authInfo,
                                          nullptr,
                                          0,
                                          ptPtr,
                                          static_cast<ULONG>(outPlaintext.size()),
                                          &bytesDone,
                                          0);
        if (BCRYPT_SUCCESS(st)) {
            outPlaintext.truncate(static_cast<int>(bytesDone));
            ok = true;
        }
    } while (false);

    if (hKey) {
        BCryptDestroyKey(hKey);
    }
    if (hAlg) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
    }
    return ok;
#else
    Q_UNUSED(key32)
    Q_UNUSED(nonce12)
    Q_UNUSED(ciphertext)
    Q_UNUSED(tag16)
    Q_UNUSED(aad)
    Q_UNUSED(outPlaintext)
    return false;
#endif
}

QString LanCrypto::computeSafetyCode(const QString& senderId,
                                     const QString& receiverId,
                                     const QString& sha256Hex)
{
    const QByteArray digest = QCryptographicHash::hash(
      (senderId + QLatin1Char('|') + receiverId + QLatin1Char('|') + sha256Hex)
        .toUtf8(),
      QCryptographicHash::Sha256);
    const quint16 num =
      (static_cast<quint8>(digest.at(0)) << 8) | static_cast<quint8>(digest.at(1));
    return QStringLiteral("%1").arg(num % 10000, 4, 10, QLatin1Char('0'));
}
