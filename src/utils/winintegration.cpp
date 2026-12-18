// SPDX-License-Identifier: GPL-3.0-or-later

#include "winintegration.h"

#include <QCoreApplication>
#include <QDir>
#include <QSettings>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace WinIntegration {

#ifdef Q_OS_WIN
namespace {

const QString kKeyboardRegPath =
  QStringLiteral("HKEY_CURRENT_USER\\Control Panel\\Keyboard");
const QString kPrintScreenKey =
  QStringLiteral("PrintScreenKeyForSnippingEnabled");

const QString kCapabilitiesKey =
  QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\AuraPin\\Capabilities");
const QString kUrlAssocKey = QStringLiteral(
  "HKEY_LOCAL_MACHINE\\SOFTWARE\\AuraPin\\Capabilities\\URLAssociations");
const QString kRegAppsKey =
  QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\RegisteredApplications");
const QString kClassesRoot =
  QStringLiteral("HKEY_CURRENT_USER\\Software\\Classes");
const QString kShellCmdKey = QStringLiteral(
  "HKEY_CURRENT_USER\\Software\\Classes\\AuraPin\\Shell\\Open\\command");

QString expectedCommandLine()
{
    return QStringLiteral("\"%1\" gui")
      .arg(QDir::toNativeSeparators(QCoreApplication::applicationFilePath()));
}

} // namespace
#endif

bool isRunningAsAdmin()
{
#ifdef Q_OS_WIN
    BOOL isAdmin = FALSE;
    SID_IDENTIFIER_AUTHORITY ntAuthority = SECURITY_NT_AUTHORITY;
    PSID adminGroup = nullptr;
    if (AllocateAndInitializeSid(&ntAuthority,
                                 2,
                                 SECURITY_BUILTIN_DOMAIN_RID,
                                 DOMAIN_ALIAS_RID_ADMINS,
                                 0,
                                 0,
                                 0,
                                 0,
                                 0,
                                 0,
                                 &adminGroup)) {
        CheckTokenMembership(nullptr, adminGroup, &isAdmin);
        FreeSid(adminGroup);
    }
    return isAdmin == TRUE;
#else
    return false;
#endif
}

bool isPrintScreenSnippingDisabled()
{
#ifdef Q_OS_WIN
    QSettings reg(kKeyboardRegPath, QSettings::NativeFormat);
    return reg.value(kPrintScreenKey, 1).toInt() == 0;
#else
    return false;
#endif
}

bool setPrintScreenSnippingDisabled(bool disable)
{
#ifdef Q_OS_WIN
    QSettings reg(kKeyboardRegPath, QSettings::NativeFormat);
    reg.setValue(kPrintScreenKey, disable ? 0 : 1);
    reg.sync();
    if (reg.status() != QSettings::NoError) {
        return false;
    }
    return isPrintScreenSnippingDisabled() == disable;
#else
    Q_UNUSED(disable)
    return false;
#endif
}

bool isMsScreenclipRegistered()
{
#ifdef Q_OS_WIN
    QSettings urlAssoc(kUrlAssocKey, QSettings::NativeFormat);
    if (urlAssoc.value(QStringLiteral("ms-screenclip")).toString().compare(
          QStringLiteral("AuraPin"), Qt::CaseInsensitive) != 0) {
        return false;
    }

    QSettings regApps(kRegAppsKey, QSettings::NativeFormat);
    if (regApps.value(QStringLiteral("AuraPin")).toString().compare(
          QStringLiteral("SOFTWARE\\AuraPin\\Capabilities"),
          Qt::CaseInsensitive) != 0) {
        return false;
    }

    QSettings shellCmd(kShellCmdKey, QSettings::NativeFormat);
    const QString actual = shellCmd.value(QStringLiteral(".")).toString();
    return actual.compare(expectedCommandLine(), Qt::CaseInsensitive) == 0;
#else
    return false;
#endif
}

bool registerMsScreenclip(QString* errorOut)
{
#ifdef Q_OS_WIN
    QSettings caps(kCapabilitiesKey, QSettings::NativeFormat);
    caps.setValue(QStringLiteral("ApplicationName"),
                  QStringLiteral("AuraPin 极光贴图"));
    caps.setValue(
      QStringLiteral("ApplicationDescription"),
      QStringLiteral("轻量本地离线智能吸附截图、多类型桌面贴图、OCR 与录屏工具"));
    caps.sync();
    if (caps.status() == QSettings::AccessError) {
        if (errorOut) {
            *errorOut = QStringLiteral(
              "写入系统软件能力表需要管理员权限，请右键 AuraPin 主程序选择「以管理员身份运行」一次后再试。");
        }
        return false;
    }

    QSettings urlAssoc(kUrlAssocKey, QSettings::NativeFormat);
    urlAssoc.setValue(QStringLiteral("ms-screenclip"), QStringLiteral("AuraPin"));
    urlAssoc.sync();
    if (urlAssoc.status() == QSettings::AccessError) {
        if (errorOut) {
            *errorOut = QStringLiteral(
              "写入 ms-screenclip 关联需要管理员权限，请以管理员身份运行 AuraPin 一次后再勾选。");
        }
        return false;
    }

    QSettings regApps(kRegAppsKey, QSettings::NativeFormat);
    regApps.setValue(QStringLiteral("AuraPin"),
                     QStringLiteral("SOFTWARE\\AuraPin\\Capabilities"));
    regApps.sync();
    if (regApps.status() == QSettings::AccessError) {
        if (errorOut) {
            *errorOut = QStringLiteral(
              "写入 RegisteredApplications 需要管理员权限，请以管理员身份运行 AuraPin 一次后再勾选。");
        }
        return false;
    }

    QSettings shellCmd(kShellCmdKey, QSettings::NativeFormat);
    shellCmd.setValue(QStringLiteral("."), expectedCommandLine());
    shellCmd.sync();
    if (shellCmd.status() != QSettings::NoError) {
        if (errorOut) {
            *errorOut = QStringLiteral("无法写入当前用户的协议启动命令。");
        }
        return false;
    }

    const bool ok = isMsScreenclipRegistered();
    if (!ok && errorOut) {
        *errorOut = QStringLiteral("注册表写入完成但校验未通过，请以管理员身份运行后重试。");
    }
    return ok;
#else
    if (errorOut) {
        *errorOut = QStringLiteral("仅支持 Windows 系统。");
    }
    return false;
#endif
}

bool unregisterMsScreenclip(QString* errorOut)
{
#ifdef Q_OS_WIN
    QSettings classes(kClassesRoot, QSettings::NativeFormat);
    classes.remove(QStringLiteral("AuraPin"));
    classes.sync();

    QSettings regApps(kRegAppsKey, QSettings::NativeFormat);
    regApps.remove(QStringLiteral("AuraPin"));
    regApps.sync();
    if (regApps.status() == QSettings::AccessError) {
        if (errorOut) {
            *errorOut = QStringLiteral(
              "取消注册系统默认截图应用需要管理员权限，请以管理员身份运行一次后再取消勾选。");
        }
        return false;
    }

    QSettings lmSoftware(QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE"),
                         QSettings::NativeFormat);
    lmSoftware.remove(QStringLiteral("AuraPin"));
    lmSoftware.sync();
    if (lmSoftware.status() == QSettings::AccessError) {
        if (errorOut) {
            *errorOut = QStringLiteral(
              "清理 HKLM 注册表项需要管理员权限，请以管理员身份运行后重试。");
        }
        return false;
    }

    return !isMsScreenclipRegistered();
#else
    if (errorOut) {
        *errorOut = QStringLiteral("仅支持 Windows 系统。");
    }
    return false;
#endif
}

} // namespace WinIntegration
