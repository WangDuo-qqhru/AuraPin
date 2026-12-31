// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

class LanShareConfig
{
public:
    enum class ReceivePolicy
    {
        ConfirmFirst = 0,
        TrustedOnly = 1,
        AutoAcceptAll = 2
    };

    struct TrustedPeer
    {
        QString deviceId;
        QString deviceName;
        QString lastIp;
        QByteArray sharedKey32;
        qint64 trustedAtSec{ 0 };
    };

    struct ManualPeer
    {
        QString label;
        QString address;
        quint16 port{ 0 };
    };

    static void setCustomConfigPathForTests(const QString& path);
    static QString configFilePath();

    static bool isEnabled();
    static void setEnabled(bool enabled);

    static QString deviceId();
    static QString deviceName();
    static void setDeviceName(const QString& name);

    static quint16 preferredPort();
    static void setPreferredPort(quint16 port);

    static ReceivePolicy receivePolicy();
    static void setReceivePolicy(ReceivePolicy policy);

    static QString roomPassphrase();
    static void setRoomPassphrase(const QString& passphrase);

    static QVector<TrustedPeer> trustedPeers();
    static bool findTrustedPeer(const QString& deviceId, TrustedPeer& outPeer);
    static void addOrUpdateTrustedPeer(const TrustedPeer& peer);
    static void removeTrustedPeer(const QString& deviceId);
    static void clearTrustedPeers();

    static QString recentPeerId();
    static void setRecentPeerId(const QString& deviceId);

    static QVector<ManualPeer> manualPeers();
    static void addManualPeer(const ManualPeer& peer);
    static void removeManualPeer(const QString& address, quint16 port);
};
