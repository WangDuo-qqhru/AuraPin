// SPDX-License-Identifier: GPL-3.0-or-later

#include "smartregiondetector.h"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QMutexLocker>
#include <QQueue>
#include <QScreen>
#include <algorithm>
#include <cmath>
#include <deque>
#include <thread>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <initguid.h>
#include <UIAutomation.h>
#include <dwmapi.h>
#include <windows.h>
#endif

namespace {

std::atomic<bool> s_appShuttingDown{ false };
std::atomic<int> s_activeUiaWorkers{ 0 };
constexpr int kMaxConcurrentUiaWorkers = 2;

inline int maxRgbDiff(QRgb a, QRgb b)
{
    int dr = std::abs(qRed(a) - qRed(b));
    int dg = std::abs(qGreen(a) - qGreen(b));
    int db = std::abs(qBlue(a) - qBlue(b));
    return std::max({ dr, dg, db });
}

inline QRgb quantizeColor(QRgb c)
{
    int r = (qRed(c) >> 3) << 3;
    int g = (qGreen(c) >> 3) << 3;
    int b = (qBlue(c) >> 3) << 3;
    return qRgb(r, g, b);
}

QImage ensureRgb32(const QImage& src)
{
    if (src.isNull()) {
        return {};
    }
    if (src.format() == QImage::Format_RGB32 ||
        src.format() == QImage::Format_ARGB32) {
        return src;
    }
    return src.convertToFormat(QImage::Format_RGB32);
}

QRgb estimateBorderDominantColor(const QImage& img, const QRect& rect)
{
    QVector<QRgb> samples;
    samples.reserve(256);

    const int x0 = rect.left();
    const int x1 = rect.right();
    const int y0 = rect.top();
    const int y1 = rect.bottom();
    const int stepX = std::max(1, rect.width() / 48);
    const int stepY = std::max(1, rect.height() / 48);

    const QRgb* topLine = reinterpret_cast<const QRgb*>(img.constScanLine(y0));
    const QRgb* botLine = reinterpret_cast<const QRgb*>(img.constScanLine(y1));
    for (int x = x0; x <= x1; x += stepX) {
        samples.append(topLine[x]);
        samples.append(botLine[x]);
    }
    for (int y = y0; y <= y1; y += stepY) {
        const QRgb* line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        samples.append(line[x0]);
        samples.append(line[x1]);
    }

    if (samples.isEmpty()) {
        return img.pixel(rect.center());
    }

    struct Bucket
    {
        QRgb qcolor;
        QRgb firstRaw;
        int count;
    };
    QVector<Bucket> buckets;
    for (QRgb s : samples) {
        QRgb qc = quantizeColor(s);
        bool found = false;
        for (auto& b : buckets) {
            if (b.qcolor == qc) {
                ++b.count;
                found = true;
                break;
            }
        }
        if (!found) {
            buckets.append({ qc, s, 1 });
        }
    }
    auto best = std::max_element(
      buckets.begin(), buckets.end(), [](const Bucket& a, const Bucket& b) {
          return a.count < b.count;
      });
    return best->firstRaw;
}

bool isSimilarRect(const QRect& a, const QRect& b, int tol = 4)
{
    return std::abs(a.left() - b.left()) <= tol &&
           std::abs(a.top() - b.top()) <= tol &&
           std::abs(a.right() - b.right()) <= tol &&
           std::abs(a.bottom() - b.bottom()) <= tol;
}

bool isDistinctSubRegion(const QRect& ctrl, const QRect& winRect)
{
    // 块级区域门槛：过滤文件管理器 29px 单行列表项、小按钮、文字行等细碎元素
    if (ctrl.width() < 96 || ctrl.height() < 64) {
        return false;
    }
    const int dL = ctrl.left() - winRect.left();
    const int dT = ctrl.top() - winRect.top();
    const int dR = winRect.right() - ctrl.right();
    const int dB = winRect.bottom() - ctrl.bottom();
    const int maxInset = std::max({ dL, dT, dR, dB });
    const int sumInset = std::max(0, dL) + std::max(0, dT) + std::max(0, dR) +
                         std::max(0, dB);
    return maxInset >= 16 || sumInset >= 24;
}

#ifdef Q_OS_WIN
bool isBlockContainerControlType(CONTROLTYPEID ct, const QRect& rect)
{
    switch (ct) {
        case UIA_WindowControlTypeId:
        case UIA_DocumentControlTypeId:
        case UIA_PaneControlTypeId:
        case UIA_GroupControlTypeId:
        case UIA_ListControlTypeId:
        case UIA_TableControlTypeId:
        case UIA_TreeControlTypeId:
        case UIA_DataGridControlTypeId:
        case UIA_ToolBarControlTypeId:
        case UIA_TabControlTypeId:
        case UIA_CustomControlTypeId:
        case UIA_CalendarControlTypeId:
            return true;
        case UIA_EditControlTypeId:
            // 仅大段多行文本框作为块级区域保留，过滤单行地址栏/搜索框
            return rect.width() >= 200 && rect.height() >= 100;
        default:
            return false;
    }
}

bool isLeafContainerStopType(CONTROLTYPEID ct)
{
    switch (ct) {
        case UIA_ListControlTypeId:
        case UIA_TableControlTypeId:
        case UIA_TreeControlTypeId:
        case UIA_DataGridControlTypeId:
        case UIA_ToolBarControlTypeId:
        case UIA_TabControlTypeId:
            return true;
        default:
            return false;
    }
}
#endif

#ifdef Q_OS_WIN
struct PhysicalMonitorInfo
{
    QRect rect;
    QString deviceName;
};

struct MonitorEnumCtx
{
    QVector<PhysicalMonitorInfo> physMonitors;
};

BOOL CALLBACK
enumMonitorProc(HMONITOR hMon, HDC, LPRECT lprcMonitor, LPARAM dwData)
{
    auto* ctx = reinterpret_cast<MonitorEnumCtx*>(dwData);
    QRect r(lprcMonitor->left,
            lprcMonitor->top,
            lprcMonitor->right - lprcMonitor->left,
            lprcMonitor->bottom - lprcMonitor->top);
    QString devName;
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(hMon, &mi)) {
        devName = QString::fromWCharArray(mi.szDevice);
    }
    ctx->physMonitors.append({ r, devName });
    return TRUE;
}

struct WindowEnumCtx
{
    QVector<QPair<HWND, QRect>> windows;
};

BOOL CALLBACK enumWindowProc(HWND hwnd, LPARAM lParam)
{
    if (!IsWindowVisible(hwnd) || IsIconic(hwnd)) {
        return TRUE;
    }

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == GetCurrentProcessId()) {
        return TRUE;
    }

    LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if ((exStyle & WS_EX_LAYERED) && (exStyle & WS_EX_TRANSPARENT)) {
        return TRUE;
    }
    if (exStyle & WS_EX_LAYERED) {
        BYTE alpha = 255;
        DWORD flags = 0;
        if (GetLayeredWindowAttributes(hwnd, nullptr, &alpha, &flags) &&
            (flags & LWA_ALPHA) && alpha == 0) {
            return TRUE;
        }
    }

    DWORD cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(
          hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) &&
        cloaked != 0) {
        return TRUE;
    }

    wchar_t className[128] = { 0 };
    GetClassNameW(hwnd, className, 127);
    if (wcscmp(className, L"Progman") == 0 ||
        wcscmp(className, L"WorkerW") == 0 ||
        wcscmp(className, L"EdgeUiInputTopWndClass") == 0 ||
        wcscmp(className, L"Shell_TrayWnd") == 0 ||
        wcscmp(className, L"Shell_SecondaryTrayWnd") == 0 ||
        wcscmp(className, L"TopLevelWindowForOverflowXamlIsland") == 0 ||
        wcscmp(className, L"NotifyIconOverflowWindow") == 0 ||
        wcscmp(className, L"Xaml_WindowedPopupClass") == 0 ||
        wcscmp(className, L"Windows.UI.Core.CoreWindow") == 0) {
        return TRUE;
    }

    RECT rc{};
    HRESULT hrBounds = DwmGetWindowAttribute(
      hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &rc, sizeof(rc));
    if (FAILED(hrBounds) || (rc.right - rc.left) <= 4 ||
        (rc.bottom - rc.top) <= 4) {
        if (!GetWindowRect(hwnd, &rc)) {
            return TRUE;
        }
    }

    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w < 16 || h < 16) {
        return TRUE;
    }

    auto* ctx = reinterpret_cast<WindowEnumCtx*>(lParam);
    ctx->windows.append(qMakePair(hwnd, QRect(rc.left, rc.top, w, h)));
    return TRUE;
}

struct ChildWinEnumCtx
{
    QRect winPhys;
    QVector<QRect>* outRects;
};

BOOL CALLBACK enumChildWinProc(HWND hwnd, LPARAM lParam)
{
    if (!IsWindowVisible(hwnd)) {
        return TRUE;
    }
    auto* ctx = reinterpret_cast<ChildWinEnumCtx*>(lParam);
    RECT rc{};
    if (GetWindowRect(hwnd, &rc)) {
        QRect r(rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top);
        r = r.intersected(ctx->winPhys);
        if (r.width() >= 96 && r.height() >= 64) {
            ctx->outRects->append(r);
        }
    }
    return TRUE;
}

void collectWindowUiaControlsBg(
  HWND hwnd,
  const QRect& winPhysicalRect,
  IUIAutomation* uia,
  IUIAutomationCacheRequest* cacheReq,
  IUIAutomationCondition* trueCond,
  const std::atomic<bool>& cancelled,
  qint64 deadlineMs,
  int maxNodes,
  int maxDepth,
  QVector<QRect>& outControls)
{
    if (!uia || !cacheReq || !trueCond || cancelled.load()) {
        return;
    }
    IUIAutomationElement* rootElem = nullptr;
    if (FAILED(uia->ElementFromHandleBuildCache(hwnd, cacheReq, &rootElem)) ||
        !rootElem) {
        return;
    }

    struct Node
    {
        IUIAutomationElement* elem;
        int depth;
    };
    std::deque<Node> queue;
    queue.push_back({ rootElem, 0 });

    QElapsedTimer timer;
    timer.start();
    int visited = 0;

    while (!queue.empty()) {
        Node cur = queue.front();
        queue.pop_front();
        if (cancelled.load() || timer.elapsed() >= deadlineMs ||
            visited >= maxNodes) {
            cur.elem->Release();
            continue;
        }
        ++visited;

        if (cur.depth < maxDepth) {
            IUIAutomationElementArray* children = nullptr;
            if (SUCCEEDED(cur.elem->FindAllBuildCache(
                  TreeScope_Children, trueCond, cacheReq, &children)) &&
                children) {
                int len = 0;
                children->get_Length(&len);
                const int cap = std::min(len, 120);
                for (int i = 0; i < cap; ++i) {
                    if (cancelled.load() || timer.elapsed() >= deadlineMs) {
                        break;
                    }
                    IUIAutomationElement* ch = nullptr;
                    if (FAILED(children->GetElement(i, &ch)) || !ch) {
                        continue;
                    }
                    BOOL isOff = FALSE;
                    ch->get_CachedIsOffscreen(&isOff);
                    RECT br{};
                    HRESULT hrBr = ch->get_CachedBoundingRectangle(&br);
                    CONTROLTYPEID ct = 0;
                    ch->get_CachedControlType(&ct);
                    QRect childPhys(
                      br.left, br.top, br.right - br.left, br.bottom - br.top);
                    QRect clipped = childPhys.intersected(winPhysicalRect);
                    if (!isOff && SUCCEEDED(hrBr) && clipped.width() >= 96 &&
                        clipped.height() >= 64 &&
                        isBlockContainerControlType(ct, clipped)) {
                        outControls.append(clipped);
                        if (!isLeafContainerStopType(ct) &&
                            visited + static_cast<int>(queue.size()) <
                              maxNodes) {
                            queue.push_front({ ch, cur.depth + 1 });
                            continue;
                        }
                    }
                    ch->Release();
                }
                children->Release();
            }
        }
        cur.elem->Release();
    }
}
#endif

} // namespace

SmartRegionDetector::SmartRegionDetector() = default;

SmartRegionDetector::~SmartRegionDetector()
{
    if (m_asyncState) {
        m_asyncState->cancelled.store(true);
    }
}

void SmartRegionDetector::markApplicationShuttingDown()
{
    s_appShuttingDown.store(true);
}

void SmartRegionDetector::setAsyncUpdateCallback(std::function<void()> cb)
{
    m_asyncUpdateCallback = std::move(cb);
}

void SmartRegionDetector::refreshMonitorMappings()
{
    m_monitors.clear();
    const QList<QScreen*> screens = QGuiApplication::screens();
#ifdef Q_OS_WIN
    MonitorEnumCtx ctx;
    EnumDisplayMonitors(
      nullptr, nullptr, enumMonitorProc, reinterpret_cast<LPARAM>(&ctx));
    for (QScreen* s : screens) {
        QRect lg = s->geometry();
        qreal dpr = s->devicePixelRatio();
        QSize expectedPhys(qRound(lg.width() * dpr), qRound(lg.height() * dpr));
        QPoint expectedOrigin(qRound(lg.x() * dpr), qRound(lg.y() * dpr));
        QRect bestPhys;
        for (const auto& pm : ctx.physMonitors) {
            if (!s->name().isEmpty() && pm.deviceName == s->name()) {
                bestPhys = pm.rect;
                break;
            }
        }
        if (bestPhys.isEmpty()) {
            int bestDiff = INT_MAX;
            for (const auto& pm : ctx.physMonitors) {
                int diff = std::abs(pm.rect.width() - expectedPhys.width()) +
                           std::abs(pm.rect.height() - expectedPhys.height()) +
                           std::abs(pm.rect.x() - expectedOrigin.x()) +
                           std::abs(pm.rect.y() - expectedOrigin.y());
                if (diff < bestDiff) {
                    bestDiff = diff;
                    bestPhys = pm.rect;
                }
            }
        }
        if (bestPhys.isEmpty()) {
            bestPhys = QRect(expectedOrigin.x(),
                             expectedOrigin.y(),
                             expectedPhys.width(),
                             expectedPhys.height());
        }
        m_monitors.append({ bestPhys, lg, dpr });
    }
#else
    for (QScreen* s : screens) {
        QRect lg = s->geometry();
        qreal dpr = s->devicePixelRatio();
        QRect phys(qRound(lg.x() * dpr),
                   qRound(lg.y() * dpr),
                   qRound(lg.width() * dpr),
                   qRound(lg.height() * dpr));
        m_monitors.append({ phys, lg, dpr });
    }
#endif
}

QPoint SmartRegionDetector::logicalToPhysical(
  const QPoint& widgetLogicalPos) const
{
    QPoint globalLogical = widgetLogicalPos + m_widgetTopLeft;
    for (const MonitorMapping& m : m_monitors) {
        if (m.logicalRect.contains(globalLogical)) {
            double sx =
              double(m.physicalRect.width()) / std::max(1, m.logicalRect.width());
            double sy = double(m.physicalRect.height()) /
                        std::max(1, m.logicalRect.height());
            int px = m.physicalRect.x() +
                     qRound((globalLogical.x() - m.logicalRect.x()) * sx);
            int py = m.physicalRect.y() +
                     qRound((globalLogical.y() - m.logicalRect.y()) * sy);
            return { px, py };
        }
    }
    return { qRound(globalLogical.x() * m_dpr),
             qRound(globalLogical.y() * m_dpr) };
}

QRect SmartRegionDetector::physicalToLogical(const QRect& physicalRect) const
{
    if (physicalRect.isEmpty()) {
        return {};
    }
    QPoint center = physicalRect.center();
    for (const MonitorMapping& m : m_monitors) {
        if (m.physicalRect.contains(center)) {
            double sx =
              double(m.logicalRect.width()) / std::max(1, m.physicalRect.width());
            double sy = double(m.logicalRect.height()) /
                        std::max(1, m.physicalRect.height());
            int x1 = m.logicalRect.x() +
                     qRound((physicalRect.left() - m.physicalRect.x()) * sx) -
                     m_widgetTopLeft.x();
            int y1 = m.logicalRect.y() +
                     qRound((physicalRect.top() - m.physicalRect.y()) * sy) -
                     m_widgetTopLeft.y();
            int x2 =
              m.logicalRect.x() +
              qRound((physicalRect.right() + 1 - m.physicalRect.x()) * sx) -
              m_widgetTopLeft.x() - 1;
            int y2 =
              m.logicalRect.y() +
              qRound((physicalRect.bottom() + 1 - m.physicalRect.y()) * sy) -
              m_widgetTopLeft.y() - 1;
            return QRect(QPoint(x1, y1), QPoint(x2, y2)).normalized();
        }
    }
    return { qRound(physicalRect.x() / m_dpr) - m_widgetTopLeft.x(),
             qRound(physicalRect.y() / m_dpr) - m_widgetTopLeft.y(),
             std::max(1, qRound(physicalRect.width() / m_dpr)),
             std::max(1, qRound(physicalRect.height() / m_dpr)) };
}

void SmartRegionDetector::captureDesktopWindows()
{
    if (m_asyncState) {
        m_asyncState->cancelled.store(true);
    }
    m_asyncState = std::make_shared<AsyncUiaState>();
    m_windows.clear();
    refreshMonitorMappings();
#ifdef Q_OS_WIN
    WindowEnumCtx ctx;
    EnumWindows(enumWindowProc, reinterpret_cast<LPARAM>(&ctx));

    QVector<QPair<quintptr, QRect>> uiaTargets;
    for (int idx = 0; idx < ctx.windows.size(); ++idx) {
        const auto& pair = ctx.windows.at(idx);
        WindowInfo info;
        info.hwnd = reinterpret_cast<quintptr>(pair.first);
        info.physicalRect = pair.second;

        // 主线程仅做纯 Win32 快速枚举（< 5ms，绝不调用 UIA COM）
        HWND hwnd = pair.first;
        RECT clientRc{};
        if (GetClientRect(hwnd, &clientRc)) {
            POINT tl{ clientRc.left, clientRc.top };
            POINT br{ clientRc.right, clientRc.bottom };
            if (ClientToScreen(hwnd, &tl) && ClientToScreen(hwnd, &br)) {
                QRect clientPhys(tl.x, tl.y, br.x - tl.x, br.y - tl.y);
                clientPhys = clientPhys.intersected(info.physicalRect);
                if (clientPhys.width() >= 20 && clientPhys.height() >= 16 &&
                    isDistinctSubRegion(clientPhys, info.physicalRect)) {
                    info.cachedPhysicalControls.append(clientPhys);
                }
            }
        }
        if (idx < 8) {
            ChildWinEnumCtx childCtx{ info.physicalRect,
                                      &info.cachedPhysicalControls };
            EnumChildWindows(
              hwnd, enumChildWinProc, reinterpret_cast<LPARAM>(&childCtx));
        }

        if (uiaTargets.size() < 3) {
            uiaTargets.append(qMakePair(info.hwnd, info.physicalRect));
        }
        m_windows.append(std::move(info));
    }

    if (!uiaTargets.isEmpty() && !s_appShuttingDown.load() &&
        s_activeUiaWorkers.load() < kMaxConcurrentUiaWorkers) {
        POINT cursorPt{};
        const bool hasCursor = GetCursorPos(&cursorPt) != FALSE;
        auto state = m_asyncState;
        auto cb = m_asyncUpdateCallback;
        s_activeUiaWorkers.fetch_add(1);

        std::thread([state, uiaTargets, cursorPt, hasCursor, cb]() {
            struct WorkerGuard
            {
                ~WorkerGuard() { s_activeUiaWorkers.fetch_sub(1); }
            } workerGuard;

            if (s_appShuttingDown.load() || state->cancelled.load()) {
                return;
            }
            const HRESULT hrCom =
              CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            const bool comOwned = (hrCom == S_OK || hrCom == S_FALSE);

            IUIAutomation* uia = nullptr;
            if (!s_appShuttingDown.load() && !state->cancelled.load() &&
                SUCCEEDED(CoCreateInstance(CLSID_CUIAutomation,
                                           nullptr,
                                           CLSCTX_INPROC_SERVER,
                                           IID_IUIAutomation,
                                           reinterpret_cast<void**>(&uia))) &&
                uia) {
                IUIAutomation2* uia2 = nullptr;
                if (SUCCEEDED(uia->QueryInterface(
                      __uuidof(IUIAutomation2),
                      reinterpret_cast<void**>(&uia2))) &&
                    uia2) {
                    uia2->put_TransactionTimeout(150);
                    uia2->put_ConnectionTimeout(150);
                    uia2->Release();
                }

                IUIAutomationCacheRequest* cacheReq = nullptr;
                IUIAutomationCondition* trueCond = nullptr;
                if (SUCCEEDED(uia->CreateCacheRequest(&cacheReq)) && cacheReq) {
                    cacheReq->AddProperty(UIA_BoundingRectanglePropertyId);
                    cacheReq->AddProperty(UIA_IsOffscreenPropertyId);
                    cacheReq->AddProperty(UIA_ControlTypePropertyId);
                    cacheReq->put_TreeScope(TreeScope_Element);
                }
                uia->CreateTrueCondition(&trueCond);

                QElapsedTimer totalBudget;
                totalBudget.start();

                QVector<QPair<quintptr, QVector<QRect>>> collected;
                for (int i = 0; i < uiaTargets.size(); ++i) {
                    if (state->cancelled.load() ||
                        totalBudget.elapsed() >= 180) {
                        break;
                    }
                    const quintptr hwndVal = uiaTargets.at(i).first;
                    const QRect& winRect = uiaTargets.at(i).second;
                    const int maxNodes = (i == 0) ? 220 : 100;
                    const int maxDepth = (i == 0) ? 8 : 6;
                    const qint64 winBudget =
                      std::min<qint64>(70, 180 - totalBudget.elapsed());
                    QVector<QRect> rects;
                    collectWindowUiaControlsBg(reinterpret_cast<HWND>(hwndVal),
                                               winRect,
                                               uia,
                                               cacheReq,
                                               trueCond,
                                               state->cancelled,
                                               winBudget,
                                               maxNodes,
                                               maxDepth,
                                               rects);
                    if (!rects.isEmpty()) {
                        collected.append(qMakePair(hwndVal, std::move(rects)));
                    }
                }

                if (hasCursor && !state->cancelled.load() &&
                    totalBudget.elapsed() < 180 && cacheReq) {
                    for (int i = 0; i < uiaTargets.size(); ++i) {
                        if (!uiaTargets.at(i).second.contains(cursorPt.x,
                                                              cursorPt.y)) {
                            continue;
                        }
                        const quintptr hitHwnd = uiaTargets.at(i).first;
                        const QRect& hitRect = uiaTargets.at(i).second;
                        IUIAutomationElement* ptElem = nullptr;
                        IUIAutomationTreeWalker* walker = nullptr;
                        if (SUCCEEDED(uia->ElementFromPointBuildCache(
                              cursorPt, cacheReq, &ptElem)) &&
                            ptElem &&
                            SUCCEEDED(uia->get_ControlViewWalker(&walker)) &&
                            walker) {
                            QVector<QRect> hitRects;
                            IUIAutomationElement* cur = ptElem;
                            for (int hop = 0;
                                 hop < 12 && cur && !state->cancelled.load() &&
                                 totalBudget.elapsed() < 180;
                                 ++hop) {
                                BOOL isOff = FALSE;
                                cur->get_CachedIsOffscreen(&isOff);
                                RECT br{};
                                CONTROLTYPEID ct = 0;
                                cur->get_CachedControlType(&ct);
                                if (!isOff &&
                                    SUCCEEDED(
                                      cur->get_CachedBoundingRectangle(&br))) {
                                    QRect r(br.left,
                                            br.top,
                                            br.right - br.left,
                                            br.bottom - br.top);
                                    r = r.intersected(hitRect);
                                    if (r.width() >= 96 && r.height() >= 64 &&
                                        isBlockContainerControlType(ct, r) &&
                                        isDistinctSubRegion(r, hitRect)) {
                                        hitRects.append(r);
                                    }
                                }
                                IUIAutomationElement* parent = nullptr;
                                if (FAILED(walker->GetParentElementBuildCache(
                                      cur, cacheReq, &parent)) ||
                                    !parent) {
                                    cur->Release();
                                    cur = nullptr;
                                    break;
                                }
                                cur->Release();
                                cur = parent;
                            }
                            if (cur) {
                                cur->Release();
                                cur = nullptr;
                            }
                            walker->Release();
                            if (!hitRects.isEmpty()) {
                                collected.append(
                                  qMakePair(hitHwnd, std::move(hitRects)));
                            }
                        } else {
                            if (ptElem) {
                                ptElem->Release();
                            }
                            if (walker) {
                                walker->Release();
                            }
                        }
                        break;
                    }
                }

                if (cacheReq) {
                    cacheReq->Release();
                }
                if (trueCond) {
                    trueCond->Release();
                }
                uia->Release();

                if (!s_appShuttingDown.load() && !state->cancelled.load() &&
                    !collected.isEmpty()) {
                    {
                        QMutexLocker lock(&state->mutex);
                        state->controlsByHwnd = std::move(collected);
                    }
                    state->ready.store(true);
                    if (cb && !s_appShuttingDown.load() &&
                        !state->cancelled.load()) {
                        cb();
                    }
                }
            }

            if (comOwned) {
                CoUninitialize();
            }
        }).detach();
    }
#endif
}

void SmartRegionDetector::mergeAsyncControlsIfReady()
{
    if (!m_asyncState || !m_asyncState->ready.load() || m_image.isNull()) {
        return;
    }
    QVector<QPair<quintptr, QVector<QRect>>> incoming;
    {
        QMutexLocker lock(&m_asyncState->mutex);
        if (!m_asyncState->ready.exchange(false)) {
            return;
        }
        incoming = std::move(m_asyncState->controlsByHwnd);
    }

    for (const auto& entry : incoming) {
        for (auto& w : m_windows) {
            if (w.hwnd != entry.first || w.logicalRect.isEmpty()) {
                continue;
            }
            for (const QRect& phys : entry.second) {
                w.cachedPhysicalControls.append(phys);
                if (!m_image.isNull()) {
                    const QRect log =
                      physicalToLogical(phys).intersected(w.logicalRect);
                    if (log.width() >= 96 && log.height() >= 64) {
                        bool dup = false;
                        for (const QRect& existing : w.cachedLogicalControls) {
                            if (isSimilarRect(existing, log, 4)) {
                                dup = true;
                                break;
                            }
                        }
                        if (!dup) {
                            w.cachedLogicalControls.append(log);
                        }
                    }
                }
            }
            break;
        }
    }
}

void SmartRegionDetector::setScreenshot(const QPixmap& pixmap,
                                        const QPoint& widgetGlobalTopLeft)
{
    const qreal dpr =
      pixmap.devicePixelRatio() > 0.0 ? pixmap.devicePixelRatio() : 1.0;
    setScreenshotImage(
      ensureRgb32(pixmap.toImage()), dpr, widgetGlobalTopLeft);
}

void SmartRegionDetector::setScreenshotImage(const QImage& rgb32Image,
                                             qreal dpr,
                                             const QPoint& widgetGlobalTopLeft)
{
    m_widgetTopLeft = widgetGlobalTopLeft;
    m_dpr = dpr > 0.0 ? dpr : 1.0;
    m_image = ensureRgb32(rgb32Image);

    const QRect boundsLogical(0,
                              0,
                              qRound(m_image.width() / m_dpr),
                              qRound(m_image.height() / m_dpr));

    for (auto& w : m_windows) {
        if (!w.physicalRect.isEmpty()) {
            w.logicalRect =
              physicalToLogical(w.physicalRect).intersected(boundsLogical);
            w.cachedLogicalControls.clear();
        } else {
            w.logicalRect = w.logicalRect.intersected(boundsLogical);
            w.cachedLogicalControls.clear();
        }
        if (w.logicalRect.width() < 12 || w.logicalRect.height() < 12) {
            continue;
        }
        if (!w.cachedPhysicalControls.isEmpty()) {
            w.cachedLogicalControls.reserve(w.cachedPhysicalControls.size());
            for (const QRect& cr : w.cachedPhysicalControls) {
                QRect cl = physicalToLogical(cr).intersected(w.logicalRect);
                if (cl.width() >= 12 && cl.height() >= 12) {
                    w.cachedLogicalControls.append(cl);
                }
            }
        }

        // 一次性探测窗口顶部浏览器/工具栏分界线，补充纯内容视口候选（零悬停抖动）
        if (w.logicalRect.width() >= 360 && w.logicalRect.height() >= 240) {
            const QRect winImgRect(
              qRound(w.logicalRect.x() * m_dpr),
              qRound(w.logicalRect.y() * m_dpr),
              qRound(w.logicalRect.width() * m_dpr),
              qRound(w.logicalRect.height() * m_dpr));
            const QRect vpImg = detectContentViewport(m_image, winImgRect);
            if (!vpImg.isEmpty()) {
                QRect vpLog(qRound(vpImg.x() / m_dpr),
                            qRound(vpImg.y() / m_dpr),
                            std::max(1, qRound(vpImg.width() / m_dpr)),
                            std::max(1, qRound(vpImg.height() / m_dpr)));
                vpLog = vpLog.intersected(w.logicalRect);
                if (isDistinctSubRegion(vpLog, w.logicalRect)) {
                    bool dup = false;
                    for (const QRect& existing : w.cachedLogicalControls) {
                        if (isSimilarRect(existing, vpLog, 8)) {
                            dup = true;
                            break;
                        }
                    }
                    if (!dup) {
                        w.cachedLogicalControls.append(vpLog);
                    }
                }

                // 在纯内容视口内再检测一次左侧导航栏与右侧主工作区分界线（如 VS Code/微信/设置）
                if (vpImg.width() >= 560 && vpImg.height() >= 300) {
                    const int sX0 = vpImg.left() + 120;
                    const int sX1 = std::min(
                      vpImg.right() - 240,
                      vpImg.left() + std::min(380, vpImg.width() * 42 / 100));
                    if (sX1 > sX0) {
                        const int y0 = vpImg.top() + 8;
                        const int y1 = vpImg.bottom() - 8;
                        const int stepY = std::max(1, (y1 - y0) / 100);
                        int samples = 0;
                        for (int y = y0; y <= y1; y += stepY) {
                            ++samples;
                        }
                        const int minVH = std::max(10, qRound(samples * 0.78));
                        int bestSplitX = -1;
                        for (int x = sX0; x <= sX1; ++x) {
                            int hits = 0;
                            for (int y = y0; y <= y1; y += stepY) {
                                const QRgb* line = reinterpret_cast<const QRgb*>(
                                  m_image.constScanLine(y));
                                if (maxRgbDiff(line[x], line[x - 1]) >= 10) {
                                    ++hits;
                                }
                            }
                            if (hits >= minVH) {
                                bestSplitX = x;
                                break;
                            }
                        }
                        if (bestSplitX > 0) {
                            const QRect sideLog =
                              QRect(qRound(vpImg.left() / m_dpr),
                                    qRound(vpImg.top() / m_dpr),
                                    std::max(1, qRound((bestSplitX - vpImg.left()) / m_dpr)),
                                    std::max(1, qRound(vpImg.height() / m_dpr)))
                                .intersected(w.logicalRect);
                            const QRect mainLog =
                              QRect(qRound(bestSplitX / m_dpr),
                                    qRound(vpImg.top() / m_dpr),
                                    std::max(1, qRound((vpImg.right() - bestSplitX + 1) / m_dpr)),
                                    std::max(1, qRound(vpImg.height() / m_dpr)))
                                .intersected(w.logicalRect);
                            for (const QRect& splitRect : { sideLog, mainLog }) {
                                if (isDistinctSubRegion(splitRect, w.logicalRect)) {
                                    bool dupSplit = false;
                                    for (const QRect& ex : w.cachedLogicalControls) {
                                        if (isSimilarRect(ex, splitRect, 8)) {
                                            dupSplit = true;
                                            break;
                                        }
                                    }
                                    if (!dupSplit) {
                                        w.cachedLogicalControls.append(splitRect);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    mergeAsyncControlsIfReady();
}

void SmartRegionDetector::setTestWindowRegions(
  const QRect& winLogicalRect,
  const QVector<QRect>& controlLogicalRects)
{
    m_windows.clear();
    WindowInfo info;
    info.logicalRect = winLogicalRect;
    info.cachedLogicalControls = controlLogicalRects;
    m_windows.append(std::move(info));
}

QVector<QRect> SmartRegionDetector::detectRegionsAt(const QPoint& logicalPos,
                                                    bool forceVisualOnly)
{
    QVector<QRect> candidates;
    if (m_image.isNull()) {
        return candidates;
    }

    mergeAsyncControlsIfReady();

    const QRect boundsLogical(0,
                              0,
                              qRound(m_image.width() / m_dpr),
                              qRound(m_image.height() / m_dpr));

    const WindowInfo* hitWin = nullptr;

    if (!forceVisualOnly) {
        // Pure in-memory Z-order lookup: first visible window containing logicalPos
        for (const auto& win : m_windows) {
            if (win.logicalRect.contains(logicalPos)) {
                hitWin = &win;
                break;
            }
        }

        if (hitWin) {
            candidates.append(hitWin->logicalRect);
            for (const QRect& ctrl : hitWin->cachedLogicalControls) {
                if (ctrl.contains(logicalPos) &&
                    isDistinctSubRegion(ctrl, hitWin->logicalRect)) {
                    candidates.append(ctrl);
                }
            }
        }
    }

    // 仅在主动按住 Alt (forceVisualOnly) 或桌面无窗口命中时运行视觉射线，消除网页文字行导致的悬停频闪
    if (forceVisualOnly || candidates.isEmpty()) {
        QPoint imgPt(qRound(logicalPos.x() * m_dpr),
                     qRound(logicalPos.y() * m_dpr));
        QRect visImg = detectVisualRegionAt(m_image, imgPt);
        if (!visImg.isEmpty()) {
            QRect visLog(qRound(visImg.x() / m_dpr),
                         qRound(visImg.y() / m_dpr),
                         std::max(1, qRound(visImg.width() / m_dpr)),
                         std::max(1, qRound(visImg.height() / m_dpr)));
            visLog = visLog.intersected(boundsLogical);
            if (visLog.width() >= 16 && visLog.height() >= 16) {
                candidates.append(visLog);
            }
        }
    }

    // Sort smallest -> largest area and deduplicate similar rects
    std::sort(candidates.begin(),
              candidates.end(),
              [](const QRect& a, const QRect& b) {
                  return qint64(a.width()) * a.height() <
                         qint64(b.width()) * b.height();
              });

    QVector<QRect> deduped;
    for (const QRect& r : candidates) {
        bool dup = false;
        for (const QRect& existing : deduped) {
            if (isSimilarRect(r, existing, 4)) {
                dup = true;
                break;
            }
        }
        if (!dup) {
            deduped.append(r);
        }
    }

    // Promote whole window to index 0 when hovering title bar, window border, or compact popup
    if (!forceVisualOnly) {
        const WindowInfo* hitWin = nullptr;
        for (const auto& win : m_windows) {
            if (win.logicalRect.contains(logicalPos)) {
                hitWin = &win;
                break;
            }
        }
        if (hitWin && !deduped.isEmpty()) {
            const QRect& wr = hitWin->logicalRect;
            const qint64 winArea = qint64(wr.width()) * wr.height();
            const bool inTitleBar = (logicalPos.y() - wr.top()) <= 36;
            const bool nearBorder = (logicalPos.x() - wr.left()) <= 10 ||
                                    (wr.right() - logicalPos.x()) <= 10 ||
                                    (wr.bottom() - logicalPos.y()) <= 10;
            bool hasDistinctSmallerSubContainer = false;
            for (const QRect& c : deduped) {
                if (!isSimilarRect(c, wr, 8) &&
                    qint64(c.width()) * c.height() * 10 < winArea * 7 &&
                    c.width() >= 120 && c.height() >= 80) {
                    hasDistinctSmallerSubContainer = true;
                    break;
                }
            }
            const bool isCompactPopup =
              wr.width() <= 460 && wr.height() <= 360 &&
              !hasDistinctSmallerSubContainer;
            if (inTitleBar || nearBorder || isCompactPopup) {
                int winIdx = -1;
                for (int i = 0; i < deduped.size(); ++i) {
                    if (isSimilarRect(deduped.at(i), wr, 8)) {
                        winIdx = i;
                        break;
                    }
                }
                if (winIdx > 0) {
                    deduped.remove(winIdx);
                    deduped.prepend(wr);
                } else if (winIdx < 0) {
                    deduped.prepend(wr);
                }
            }
        }
    }
    return deduped;
}

QRect SmartRegionDetector::shrinkRectToContent(const QImage& rawImg,
                                               const QRect& rawRect)
{
    QImage img = ensureRgb32(rawImg);
    if (img.isNull()) {
        return rawRect;
    }
    QRect r = rawRect.normalized().intersected(img.rect());
    if (r.width() < 8 || r.height() < 8) {
        return r;
    }

    const QRgb bg = estimateBorderDominantColor(img, r);
    constexpr int kColorDiffThreshold = 16;

    auto rowHasContent = [&](int y, int xStart, int xEnd) -> bool {
        const QRgb* line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        int hits = 0;
        const int needed = std::max(2, (xEnd - xStart + 1) / 100);
        for (int x = xStart; x <= xEnd; ++x) {
            if (maxRgbDiff(line[x], bg) > kColorDiffThreshold) {
                if (++hits >= needed) {
                    return true;
                }
            }
        }
        return false;
    };

    auto colHasContent = [&](int x, int yStart, int yEnd) -> bool {
        int hits = 0;
        const int needed = std::max(2, (yEnd - yStart + 1) / 100);
        for (int y = yStart; y <= yEnd; ++y) {
            const QRgb* line =
              reinterpret_cast<const QRgb*>(img.constScanLine(y));
            if (maxRgbDiff(line[x], bg) > kColorDiffThreshold) {
                if (++hits >= needed) {
                    return true;
                }
            }
        }
        return false;
    };

    int top = r.top();
    int bottom = r.bottom();
    int left = r.left();
    int right = r.right();

    while (top < bottom && !rowHasContent(top, left, right)) {
        ++top;
    }
    while (bottom > top && !rowHasContent(bottom, left, right)) {
        --bottom;
    }
    while (left < right && !colHasContent(left, top, bottom)) {
        ++left;
    }
    while (right > left && !colHasContent(right, top, bottom)) {
        --right;
    }

    QRect content(QPoint(left, top), QPoint(right, bottom));
    if (content.width() < 8 || content.height() < 8) {
        return r;
    }
    return content.adjusted(-2, -2, 2, 2).intersected(r);
}

QRect SmartRegionDetector::expandRectToBorder(const QImage& rawImg,
                                              const QRect& rawRect)
{
    QImage img = ensureRgb32(rawImg);
    if (img.isNull()) {
        return rawRect;
    }
    QRect r = rawRect.normalized().intersected(img.rect());
    if (r.width() < 6 || r.height() < 6) {
        return r;
    }

    constexpr int kMaxExpand = 240;
    constexpr int kDiffThreshold = 20;

    auto findHorizontalBorder = [&](int startY, int dir, int x0, int x1) -> int {
        const int refY = qBound(0, startY + dir, img.height() - 1);
        const QRgb* refLine =
          reinterpret_cast<const QRgb*>(img.constScanLine(refY));
        const int span = std::max(1, x1 - x0 + 1);
        const int stepX = std::max(1, span / 60);
        int samples = 0;
        for (int x = x0; x <= x1; x += stepX) {
            ++samples;
        }
        const int minHits = std::max(3, qRound(samples * 0.40));

        for (int step = 2; step <= kMaxExpand; ++step) {
            int y = startY + dir * step;
            if (y <= 0 || y >= img.height() - 1) {
                return qBound(0, y, img.height() - 1);
            }
            const QRgb* line =
              reinterpret_cast<const QRgb*>(img.constScanLine(y));
            int hits = 0;
            for (int x = x0; x <= x1; x += stepX) {
                if (maxRgbDiff(line[x], refLine[x]) > kDiffThreshold) {
                    ++hits;
                }
            }
            if (hits >= minHits) {
                return y;
            }
        }
        return startY;
    };

    auto findVerticalBorder = [&](int startX, int dir, int y0, int y1) -> int {
        const int refX = qBound(0, startX + dir, img.width() - 1);
        const int span = std::max(1, y1 - y0 + 1);
        const int stepY = std::max(1, span / 60);
        int samples = 0;
        for (int y = y0; y <= y1; y += stepY) {
            ++samples;
        }
        const int minHits = std::max(3, qRound(samples * 0.40));

        for (int step = 2; step <= kMaxExpand; ++step) {
            int x = startX + dir * step;
            if (x <= 0 || x >= img.width() - 1) {
                return qBound(0, x, img.width() - 1);
            }
            int hits = 0;
            for (int y = y0; y <= y1; y += stepY) {
                const QRgb* line =
                  reinterpret_cast<const QRgb*>(img.constScanLine(y));
                if (maxRgbDiff(line[x], line[refX]) > kDiffThreshold) {
                    ++hits;
                }
            }
            if (hits >= minHits) {
                return x;
            }
        }
        return startX;
    };

    int newTop = findHorizontalBorder(r.top(), -1, r.left(), r.right());
    int newBottom = findHorizontalBorder(r.bottom(), 1, r.left(), r.right());
    int newLeft = findVerticalBorder(r.left(), -1, newTop, newBottom);
    int newRight = findVerticalBorder(r.right(), 1, newTop, newBottom);

    return QRect(QPoint(newLeft, newTop), QPoint(newRight, newBottom))
      .normalized()
      .intersected(img.rect());
}

QRect SmartRegionDetector::detectVisualRegionAt(const QImage& rawImg,
                                                const QPoint& imgPos)
{
    QImage img = ensureRgb32(rawImg);
    if (img.isNull() || !img.rect().contains(imgPos)) {
        return {};
    }

    const int W = img.width();
    const int H = img.height();
    const int cx = imgPos.x();
    const int cy = imgPos.y();
    // 动态射线半径适配 2K/4K 屏宽幅卡片与长文本框
    const int kRadius = std::clamp(std::max(W, H) * 3 / 4, 600, 1600);

    const QRect roi =
      QRect(cx - kRadius, cy - kRadius, kRadius * 2, kRadius * 2)
        .intersected(img.rect());

    const QRgb seedColor =
      reinterpret_cast<const QRgb*>(img.constScanLine(cy))[cx];

    int localMaxVar = 0;
    for (int dy = -2; dy <= 2; ++dy) {
        int yy = qBound(0, cy + dy, H - 1);
        const QRgb* line = reinterpret_cast<const QRgb*>(img.constScanLine(yy));
        for (int dx = -2; dx <= 2; ++dx) {
            int xx = qBound(0, cx + dx, W - 1);
            localMaxVar = std::max(localMaxVar, maxRgbDiff(line[xx], seedColor));
        }
    }

    auto hasContinuousBorders = [&](const QRect& c, int minEdgeDiff) -> bool {
        if (c.width() < 20 || c.height() < 20) {
            return false;
        }
        auto checkH = [&](int yIn, int yOut) -> bool {
            if (yIn < 0 || yIn >= H || yOut < 0 || yOut >= H) {
                return false;
            }
            const QRgb* inLine =
              reinterpret_cast<const QRgb*>(img.constScanLine(yIn));
            const QRgb* outLine =
              reinterpret_cast<const QRgb*>(img.constScanLine(yOut));
            const int step = std::max(1, c.width() / 40);
            int total = 0;
            int hits = 0;
            for (int x = c.left() + 2; x <= c.right() - 2; x += step) {
                ++total;
                if (maxRgbDiff(inLine[x], outLine[x]) >= minEdgeDiff) {
                    ++hits;
                }
            }
            return total > 0 && hits * 100 >= total * 55;
        };
        auto checkV = [&](int xIn, int xOut) -> bool {
            if (xIn < 0 || xIn >= W || xOut < 0 || xOut >= W) {
                return false;
            }
            const int step = std::max(1, c.height() / 40);
            int total = 0;
            int hits = 0;
            for (int y = c.top() + 2; y <= c.bottom() - 2; y += step) {
                const QRgb* line =
                  reinterpret_cast<const QRgb*>(img.constScanLine(y));
                ++total;
                if (maxRgbDiff(line[xIn], line[xOut]) >= minEdgeDiff) {
                    ++hits;
                }
            }
            return total > 0 && hits * 100 >= total * 55;
        };
        // 核验内侧与外侧（允许 1-2px 边框厚度）是否存在连续闭合色差
        const bool topOk =
          checkH(c.top(), c.top() - 2) || checkH(c.top() + 2, c.top() - 1);
        const bool botOk =
          checkH(c.bottom(), c.bottom() + 2) || checkH(c.bottom() - 2, c.bottom() + 1);
        const bool leftOk =
          checkV(c.left(), c.left() - 2) || checkV(c.left() + 2, c.left() - 1);
        const bool rightOk =
          checkV(c.right(), c.right() + 2) || checkV(c.right() - 2, c.right() + 1);
        return topOk && botOk && leftOk && rightOk;
    };

    auto runRayBox = [&](int bgDiff, int edgeDiff, bool verifyContinuity) -> QRect {
        auto rayStopDistance = [&](int dx, int dy, int maxDist) -> int {
            int x = cx;
            int y = cy;
            for (int step = 1; step <= maxDist; ++step) {
                x += dx;
                y += dy;
                if (x < roi.left() || x > roi.right() || y < roi.top() ||
                    y > roi.bottom()) {
                    return maxDist;
                }
                const QRgb* line =
                  reinterpret_cast<const QRgb*>(img.constScanLine(y));
                const QRgb* prevLine =
                  reinterpret_cast<const QRgb*>(img.constScanLine(y - dy));
                QRgb cur = line[x];
                QRgb prev = prevLine[x - dx];
                if (maxRgbDiff(cur, seedColor) > bgDiff &&
                    maxRgbDiff(cur, prev) > edgeDiff) {
                    return step - 1;
                }
            }
            return maxDist;
        };

        auto scanSide = [&](bool horizontal, int dir) -> int {
            QVector<int> stops;
            for (int off : { -24, -12, -4, 0, 4, 12, 24 }) {
                int sx =
                  horizontal ? cx : qBound(roi.left(), cx + off, roi.right());
                int sy =
                  horizontal ? qBound(roi.top(), cy + off, roi.bottom()) : cy;
                const QRgb* sline =
                  reinterpret_cast<const QRgb*>(img.constScanLine(sy));
                if (maxRgbDiff(sline[sx], seedColor) > bgDiff) {
                    continue;
                }
                int dist = kRadius;
                int x = sx;
                int y = sy;
                int dx = horizontal ? dir : 0;
                int dy = horizontal ? 0 : dir;
                for (int step = 1; step <= kRadius; ++step) {
                    x += dx;
                    y += dy;
                    if (x < roi.left() || x > roi.right() || y < roi.top() ||
                        y > roi.bottom()) {
                        dist = kRadius;
                        break;
                    }
                    const QRgb cur =
                      reinterpret_cast<const QRgb*>(img.constScanLine(y))[x];
                    const QRgb prev = reinterpret_cast<const QRgb*>(
                      img.constScanLine(y - dy))[x - dx];
                    if (maxRgbDiff(cur, seedColor) > bgDiff &&
                        maxRgbDiff(cur, prev) > edgeDiff) {
                        dist = step - 1;
                        break;
                    }
                }
                stops.append(dist);
            }
            if (stops.isEmpty()) {
                return rayStopDistance(
                  horizontal ? dir : 0, horizontal ? 0 : dir, kRadius);
            }
            std::sort(stops.begin(), stops.end());
            return stops[std::min<int>(stops.size() - 1, (stops.size() * 3) / 4)];
        };

        const int dLeft = scanSide(true, -1);
        const int dRight = scanSide(true, 1);
        const int dTop = scanSide(false, -1);
        const int dBottom = scanSide(false, 1);

        if (dLeft < kRadius - 2 && dRight < kRadius - 2 &&
            dTop < kRadius - 2 && dBottom < kRadius - 2) {
            QRect candidate(QPoint(cx - dLeft, cy - dTop),
                            QPoint(cx + dRight, cy + dBottom));
            candidate = candidate.intersected(img.rect());
            if (candidate.width() >= 20 && candidate.height() >= 20 &&
                candidate.width() < W * 92 / 100 &&
                candidate.height() < H * 92 / 100) {
                if (!verifyContinuity || hasContinuousBorders(candidate, bgDiff)) {
                    return candidate;
                }
            }
        }
        return {};
    };

    if (localMaxVar <= 22) {
        // 第 1 轮：标准对比度扫描
        const QRect stdRect = runRayBox(16, 18, false);
        if (!stdRect.isEmpty()) {
            return stdRect;
        }
        // 第 2 轮：光标周围颜色极均匀时，低对比度浅灰细边扫描 + 四边连续性核验
        if (localMaxVar <= 10) {
            const QRect subtleRect = runRayBox(7, 9, true);
            if (!subtleRect.isEmpty()) {
                return subtleRect;
            }
        }
    }

    constexpr int kEdgeDiff = 18;

    auto findStrongLine = [&](bool horizontal, int dir) -> int {
        int probeHalf = 80;
        int x0 = qBound(1, cx - probeHalf, W - 2);
        int x1 = qBound(1, cx + probeHalf, W - 2);
        int y0 = qBound(1, cy - probeHalf, H - 2);
        int y1 = qBound(1, cy + probeHalf, H - 2);

        if (horizontal) {
            int steps = std::max(1, (y1 - y0) / 3 + 1);
            int minHits = std::max(6, qRound(steps * 0.55));
            for (int d = 6; d <= kRadius; ++d) {
                int x = cx + dir * d;
                if (x <= 1 || x >= W - 2) {
                    return -1;
                }
                int hits = 0;
                for (int y = y0; y <= y1; y += 3) {
                    const QRgb* line =
                      reinterpret_cast<const QRgb*>(img.constScanLine(y));
                    if (maxRgbDiff(line[x], line[x - dir]) >= kEdgeDiff) {
                        ++hits;
                    }
                }
                if (hits >= minHits) {
                    return x;
                }
            }
        } else {
            int steps = std::max(1, (x1 - x0) / 3 + 1);
            int minHits = std::max(6, qRound(steps * 0.55));
            for (int d = 6; d <= kRadius; ++d) {
                int y = cy + dir * d;
                if (y <= 1 || y >= H - 2) {
                    return -1;
                }
                const QRgb* line =
                  reinterpret_cast<const QRgb*>(img.constScanLine(y));
                const QRgb* prev =
                  reinterpret_cast<const QRgb*>(img.constScanLine(y - dir));
                int hits = 0;
                for (int x = x0; x <= x1; x += 3) {
                    if (maxRgbDiff(line[x], prev[x]) >= kEdgeDiff) {
                        ++hits;
                    }
                }
                if (hits >= minHits) {
                    return y;
                }
            }
        }
        return -1;
    };

    int lx = findStrongLine(true, -1);
    int rx = findStrongLine(true, 1);
    int ty = findStrongLine(false, -1);
    int by = findStrongLine(false, 1);

    if (lx >= 0 && rx > lx && ty >= 0 && by > ty) {
        QRect frame(QPoint(lx, ty), QPoint(rx, by));
        frame = frame.intersected(img.rect());
        if (frame.contains(imgPos) && frame.width() >= 20 &&
            frame.height() >= 20 && frame.width() < W * 92 / 100 &&
            frame.height() < H * 92 / 100) {
            return frame;
        }
    }

    return {};
}

QRect SmartRegionDetector::detectContentViewport(const QImage& rawImg,
                                                 const QRect& winImgRect)
{
    QImage img = ensureRgb32(rawImg);
    if (img.isNull()) {
        return {};
    }
    const QRect wr = winImgRect.normalized().intersected(img.rect());
    if (wr.width() < 360 || wr.height() < 240) {
        return {};
    }

    const int x0 = wr.left() + 8;
    const int x1 = wr.right() - 8;
    if (x1 <= x0 + 100) {
        return {};
    }
    const int stepX = std::max(1, (x1 - x0) / 140);
    int sampleCount = 0;
    for (int x = x0; x <= x1; x += stepX) {
        ++sampleCount;
    }
    const int minStrongHits = std::max(10, qRound(sampleCount * 0.78));

    const int yMin = wr.top() + 28;
    const int yMax =
      std::min(wr.bottom() - 140, wr.top() + std::min(220, wr.height() / 3));
    if (yMax <= yMin) {
        return {};
    }

    int bestSplitY = -1;
    for (int y = yMin; y <= yMax; ++y) {
        const QRgb* cur = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        const QRgb* prev =
          reinterpret_cast<const QRgb*>(img.constScanLine(y - 1));
        int hits = 0;
        for (int x = x0; x <= x1; x += stepX) {
            if (maxRgbDiff(cur[x], prev[x]) >= 12) {
                ++hits;
            }
        }
        if (hits >= minStrongHits) {
            // 连续扫描取最下方一条贯穿分隔线（通常正对应地址栏/书签栏下沿与网页分界）
            bestSplitY = y;
        }
    }

    if (bestSplitY > 0 && (wr.bottom() - bestSplitY + 1) >= 140) {
        return QRect(
          wr.left(), bestSplitY, wr.width(), wr.bottom() - bestSplitY + 1);
    }
    return {};
}
