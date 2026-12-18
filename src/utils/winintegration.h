// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

/**
 * @brief Windows 桌面集成工具：管理 PrintScreen 键系统强占解除与 ms-screenclip 默认截图协议注册
 */
namespace WinIntegration {

bool isRunningAsAdmin();

bool isPrintScreenSnippingDisabled();
bool setPrintScreenSnippingDisabled(bool disable);

bool isMsScreenclipRegistered();
bool registerMsScreenclip(QString* errorOut = nullptr);
bool unregisterMsScreenclip(QString* errorOut = nullptr);

} // namespace WinIntegration
