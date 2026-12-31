// SPDX-License-Identifier: GPL-3.0-or-later

#include "lanshareconfig.h"
#include "utils/liquidglasstheme.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QSettings>
#include <QSysInfo>
#include <QUuid>

namespace {

struct LanConfigCache
{
    QMutex mutex;
    QString customPath;
    bool loaded{ false };

    bool enabled{ true };
    QString deviceId;
    QString deviceName;
    quint16 preferredPort{ 0 };
    LanShareConfig::ReceivePolicy policy{
        LanShareConfig::ReceivePolicy::ConfirmFirst
    };
    QString roomPassphrase;
    QString recentPeerId;
    QVector<LanShareConfig::TrustedPeer> trusted;
    QVector<LanShareConfig::ManualPeer> manual;

    QString effectivePath() const
    {
        if (!customPath.isEmpty()) {
            return customPath;
        }
        const QFileInfo fi(LiquidGlass::uiConfigFilePath());
        return fi.dir().filePath(QStringLiteral("lanshare-config.ini"));
    }

    void ensureLoaded()
    {
        if (loaded) {
            return;
        }
        QSettings s(effectivePath(), QSettings::IniFormat);
        s.beginGroup(QStringLiteral("General"));
        enabled = s.value(QStringLiteral("enabled"), true).toBool();
        deviceId = s.value(QStringLiteral("deviceId")).toString().trimmed();
        if (deviceId.isEmpty()) {
            deviceId = QUuid::createUuid().toString(QUuid::WithoutBraces);
            s.setValue(QStringLiteral("deviceId"), deviceId);
        }
        deviceName = s.value(QStringLiteral("deviceName")).toString().trimmed();
        if (deviceName.isEmpty()) {
            deviceName = QSysInfo::machineHostName().trimmed();
            if (deviceName.isEmpty()) {
                deviceName = QStringLiteral("AuraPin-PC");
            }
        }
        preferredPort =
          static_cast<quint16>(s.value(QStringLiteral("preferredPort"), 0).toUInt());
        const int pol = s.value(QStringLiteral("receivePolicy"), 0).toInt();
        policy = static_cast<LanShareConfig::ReceivePolicy>(qBound(0, pol, 2));
        roomPassphrase = s.value(QStringLiteral("roomPassphrase")).toString();
        recentPeerId = s.value(QStringLiteral("recentPeerId")).toString();
        s.endGroup();

        trusted.clear();
        const int tCount = s.beginReadArray(QStringLiteral("TrustedPeers"));
        for (int i = 0; i < tCount; ++i) {
            s.setArrayIndex(i);
            LanShareConfig::TrustedPeer tp;
            tp.deviceId = s.value(QStringLiteral("id")).toString();
            tp.deviceName = s.value(QStringLiteral("name")).toString();
            tp.lastIp = s.value(QStringLiteral("ip")).toString();
            tp.sharedKey32 = QByteArray::fromBase64(
              s.value(QStringLiteral("key")).toString().toLatin1());
            tp.trustedAtSec = s.value(QStringLiteral("ts")).toLongLong();
            if (!tp.deviceId.isEmpty()) {
                trusted.append(tp);
            }
        }
        s.endArray();

        manual.clear();
        const int mCount = s.beginReadArray(QStringLiteral("ManualPeers"));
        for (int i = 0; i < mCount; ++i) {
            s.setArrayIndex(i);
            LanShareConfig::ManualPeer mp;
            mp.label = s.value(QStringLiteral("label")).toString();
            mp.address = s.value(QStringLiteral("address")).toString();
            mp.port = static_cast<quint16>(
              s.value(QStringLiteral("port"), 0).toUInt());
            if (!mp.address.isEmpty() && mp.port > 0) {
                manual.append(mp);
            }
        }
        s.endArray();

        loaded = true;
    }

    void saveTrusted() const
    {
        QSettings s(effectivePath(), QSettings::IniFormat);
        s.beginWriteArray(QStringLiteral("TrustedPeers"), trusted.size());
        for (int i = 0; i < trusted.size(); ++i) {
            s.setArrayIndex(i);
            const auto& tp = trusted.at(i);
            s.setValue(QStringLiteral("id"), tp.deviceId);
            s.setValue(QStringLiteral("name"), tp.deviceName);
            s.setValue(QStringLiteral("ip"), tp.lastIp);
            s.setValue(QStringLiteral("key"),
                       QString::fromLatin1(tp.sharedKey32.toBase64()));
            s.setValue(QStringLiteral("ts"), tp.trustedAtSec);
        }
        s.endArray();
    }

    void saveManual() const
    {
        QSettings s(effectivePath(), QSettings::IniFormat);
        s.beginWriteArray(QStringLiteral("ManualPeers"), manual.size());
        for (int i = 0; i < manual.size(); ++i) {
            s.setArrayIndex(i);
            const auto& mp = manual.at(i);
            s.setValue(QStringLiteral("label"), mp.label);
            s.setValue(QStringLiteral("address"), mp.address);
            s.setValue(QStringLiteral("port"), static_cast<int>(mp.port));
        }
        s.endArray();
    }
};

LanConfigCache& cache()
{
    static LanConfigCache c;
    return c;
}

} // namespace

void LanShareConfig::setCustomConfigPathForTests(const QString& path)
{
    auto& c = cache();
    QMutexLocker lock(&c.mutex);
    c.customPath = path;
    c.loaded = false;
}

QString LanShareConfig::configFilePath()
{
    auto& c = cache();
    QMutexLocker lock(&c.mutex);
    return c.effectivePath();
}

bool LanShareConfig::isEnabled()
{
    auto& c = cache();
    QMutexLocker lock(&c.mutex);
    c.ensureLoaded();
    return c.enabled;
}

void LanShareConfig::setEnabled(bool enabled)
{
    auto& c = cache();
    QMutexLocker lock(&c.mutex);
    c.ensureLoaded();
    c.enabled = enabled;
    QSettings s(c.effectivePath(), QSettings::IniFormat);
    s.beginGroup(QStringLiteral("General"));
    s.setValue(QStringLiteral("enabled"), enabled);
    s.endGroup();
}

QString LanShareConfig::deviceId()
{
    auto& c = cache();
    QMutexLocker lock(&c.mutex);
    c.ensureLoaded();
    return c.deviceId;
}

QString LanShareConfig::deviceName()
{
    auto& c = cache();
    QMutexLocker lock(&c.mutex);
    c.ensureLoaded();
    return c.deviceName;
}

void LanShareConfig::setDeviceName(const QString& name)
{
    const QString cleaned = name.trimmed().left(48);
    auto& c = cache();
    QMutexLocker lock(&c.mutex);
    c.ensureLoaded();
    c.deviceName = cleaned.isEmpty() ? QSysInfo::machineHostName() : cleaned;
    QSettings s(c.effectivePath(), QSettings::IniFormat);
    s.beginGroup(QStringLiteral("General"));
    s.setValue(QStringLiteral("deviceName"), c.deviceName);
    s.endGroup();
}

quint16 LanShareConfig::preferredPort()
{
    auto& c = cache();
    QMutexLocker lock(&c.mutex);
    c.ensureLoaded();
    return c.preferredPort;
}

void LanShareConfig::setPreferredPort(quint16 port)
{
    auto& c = cache();
    QMutexLocker lock(&c.mutex);
    c.ensureLoaded();
    c.preferredPort = port;
    QSettings s(c.effectivePath(), QSettings::IniFormat);
    s.beginGroup(QStringLiteral("General"));
    s.setValue(QStringLiteral("preferredPort"), static_cast<int>(port));
    s.endGroup();
}

LanShareConfig::ReceivePolicy LanShareConfig::receivePolicy()
{
    auto& c = cache();
    QMutexLocker lock(&c.mutex);
    c.ensureLoaded();
    return c.policy;
}

void LanShareConfig::setReceivePolicy(ReceivePolicy policy)
{
    auto& c = cache();
    QMutexLocker lock(&c.mutex);
    c.ensureLoaded();
    c.policy = policy;
    QSettings s(c.effectivePath(), QSettings::IniFormat);
    s.beginGroup(QStringLiteral("General"));
    s.setValue(QStringLiteral("receivePolicy"), static_cast<int>(policy));
    s.endGroup();
}

QString LanShareConfig::roomPassphrase()
{
    auto& c = cache();
    QMutexLocker lock(&c.mutex);
    c.ensureLoaded();
    return c.roomPassphrase;
}

void LanShareConfig::setRoomPassphrase(const QString& passphrase)
{
    auto& c = cache();
    QMutexLocker lock(&c.mutex);
    c.ensureLoaded();
    c.roomPassphrase = passphrase;
    QSettings s(c.effectivePath(), QSettings::IniFormat);
    s.beginGroup(QStringLiteral("General"));
    s.setValue(QStringLiteral("roomPassphrase"), passphrase);
    s.endGroup();
}

QVector<LanShareConfig::TrustedPeer> LanShareConfig::trustedPeers()
{
    auto& c = cache();
    QMutexLocker lock(&c.mutex);
    c.ensureLoaded();
    return c.trusted;
}

bool LanShareConfig::findTrustedPeer(const QString& deviceId,
                                     TrustedPeer& outPeer)
{
    auto& c = cache();
    QMutexLocker lock(&c.mutex);
    c.ensureLoaded();
    for (const auto& tp : c.trusted) {
        if (tp.deviceId == deviceId) {
            outPeer = tp;
            return true;
        }
    }
    return false;
}

void LanShareConfig::addOrUpdateTrustedPeer(const TrustedPeer& peer)
{
    if (peer.deviceId.isEmpty()) {
        return;
    }
    auto& c = cache();
    QMutexLocker lock(&c.mutex);
    c.ensureLoaded();
    bool updated = false;
    for (auto& tp : c.trusted) {
        if (tp.deviceId == peer.deviceId) {
            if (!peer.deviceName.isEmpty()) {
                tp.deviceName = peer.deviceName;
            }
            if (!peer.lastIp.isEmpty()) {
                tp.lastIp = peer.lastIp;
            }
            if (peer.sharedKey32.size() == 32) {
                tp.sharedKey32 = peer.sharedKey32;
            }
            tp.trustedAtSec = peer.trustedAtSec > 0
                                ? peer.trustedAtSec
                                : QDateTime::currentSecsSinceEpoch();
            updated = true;
            break;
        }
    }
    if (!updated) {
        TrustedPeer copy = peer;
        if (copy.trustedAtSec <= 0) {
            copy.trustedAtSec = QDateTime::currentSecsSinceEpoch();
        }
        c.trusted.append(copy);
    }
    c.saveTrusted();
}

void LanShareConfig::removeTrustedPeer(const QString& deviceId)
{
    auto& c = cache();
    QMutexLocker lock(&c.mutex);
    c.ensureLoaded();
    for (int i = c.trusted.size() - 1; i >= 0; --i) {
        if (c.trusted.at(i).deviceId == deviceId) {
            c.trusted.removeAt(i);
        }
    }
    c.saveTrusted();
}

void LanShareConfig::clearTrustedPeers()
{
    auto& c = cache();
    QMutexLocker lock(&c.mutex);
    c.ensureLoaded();
    c.trusted.clear();
    c.saveTrusted();
}

QString LanShareConfig::recentPeerId()
{
    auto& c = cache();
    QMutexLocker lock(&c.mutex);
    c.ensureLoaded();
    return c.recentPeerId;
}

void LanShareConfig::setRecentPeerId(const QString& deviceId)
{
    auto& c = cache();
    QMutexLocker lock(&c.mutex);
    c.ensureLoaded();
    c.recentPeerId = deviceId;
    QSettings s(c.effectivePath(), QSettings::IniFormat);
    s.beginGroup(QStringLiteral("General"));
    s.setValue(QStringLiteral("recentPeerId"), deviceId);
    s.endGroup();
}

QVector<LanShareConfig::ManualPeer> LanShareConfig::manualPeers()
{
    auto& c = cache();
    QMutexLocker lock(&c.mutex);
    c.ensureLoaded();
    return c.manual;
}

void LanShareConfig::addManualPeer(const ManualPeer& peer)
{
    if (peer.address.trimmed().isEmpty() || peer.port == 0) {
        return;
    }
    auto& c = cache();
    QMutexLocker lock(&c.mutex);
    c.ensureLoaded();
    for (auto& mp : c.manual) {
        if (mp.address == peer.address && mp.port == peer.port) {
            mp.label = peer.label;
            c.saveManual();
            return;
        }
    }
    c.manual.append(peer);
    c.saveManual();
}

void LanShareConfig::removeManualPeer(const QString& address, quint16 port)
{
    auto& c = cache();
    QMutexLocker lock(&c.mutex);
    c.ensureLoaded();
    for (int i = c.manual.size() - 1; i >= 0; --i) {
        if (c.manual.at(i).address == address && c.manual.at(i).port == port) {
            c.manual.removeAt(i);
        }
    }
    c.saveManual();
}
