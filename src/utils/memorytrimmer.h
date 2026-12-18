// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

class MemoryTrimmer
{
public:
    // 启动期收紧 Qt 全局图像缓存上限，避免长驻后台不断累积
    static void configureStartupLimits();

    // 按需清理：清空 QPixmapCache，并在 Windows 下归还 CRT 堆及裁剪空闲工作集。
    // 带 15 秒冷却节流（force=true 时立即执行）。返回 true 表示实际执行了裁剪。
    static bool trimProcessMemory(bool force = false);

    // 查询当前进程物理内存工作集与专用提交内存（MB）
    static double currentWorkingSetMB();
    static double currentPrivateBytesMB();
};
