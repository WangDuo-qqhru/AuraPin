// SPDX-License-Identifier: GPL-3.0-or-later

#include "smartregiondetector.h"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QQueue>
#include <QScreen>
#include <algorithm>
#include <cmath>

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
        wcscmp(className, L"EdgeUiInputTopWndClass") == 0) {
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
        if (r.width() >= 12 && r.height() >= 12) {
            ctx->outRects->append(r);
        }
    }
    return TRUE;
}
#endif

} // namespace

SmartRegionDetector::SmartRegionDetector()
{
#ifdef Q_OS_WIN
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    m_comInitialized = (hr == S_OK || hr == S_FALSE);
    IUIAutomation* uia = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_CUIAutomation,
                                   nullptr,
                                   CLSCTX_INPROC_SERVER,
                                   IID_IUIAutomation,
                                   reinterpret_cast<void**>(&uia)))) {
        m_uia = uia;
    }
#endif
}

SmartRegionDetector::~SmartRegionDetector()
{
#ifdef Q_OS_WIN
    if (m_uia) {
        static_cast<IUIAutomation*>(m_uia)->Release();
        m_uia = nullptr;
    }
    if (m_comInitialized) {
        CoUninitialize();
        m_comInitialized = false;
    }
#endif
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

void SmartRegionDetector::cacheWindowControls(WindowInfo& win,
                                              void* cacheReqPtr,
                                              void* trueCondPtr,
                                              qint64 deadlineMs)
{
#ifdef Q_OS_WIN
    HWND hwnd = reinterpret_cast<HWND>(win.hwnd);
    ChildWinEnumCtx childCtx{ win.physicalRect, &win.cachedPhysicalControls };
    EnumChildWindows(hwnd, enumChildWinProc, reinterpret_cast<LPARAM>(&childCtx));

    if (!m_uia || !cacheReqPtr || !trueCondPtr) {
        return;
    }
    auto* uia = static_cast<IUIAutomation*>(m_uia);
    auto* cacheReq = static_cast<IUIAutomationCacheRequest*>(cacheReqPtr);
    auto* trueCond = static_cast<IUIAutomationCondition*>(trueCondPtr);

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
    QQueue<Node> queue;
    queue.enqueue({ rootElem, 0 });

    QElapsedTimer timer;
    timer.start();
    int visited = 0;
    constexpr int kMaxNodesPerWin = 350;
    constexpr int kMaxDepth = 8;

    while (!queue.isEmpty()) {
        Node cur = queue.dequeue();
        if (timer.elapsed() >= deadlineMs || visited >= kMaxNodesPerWin) {
            cur.elem->Release();
            continue;
        }
        ++visited;

        if (cur.depth < kMaxDepth) {
            IUIAutomationElementArray* children = nullptr;
            if (SUCCEEDED(cur.elem->FindAllBuildCache(
                  TreeScope_Children, trueCond, cacheReq, &children)) &&
                children) {
                int len = 0;
                children->get_Length(&len);
                const int cap = std::min(len, 120);
                for (int i = 0; i < cap; ++i) {
                    IUIAutomationElement* ch = nullptr;
                    if (FAILED(children->GetElement(i, &ch)) || !ch) {
                        continue;
                    }
                    BOOL isOff = FALSE;
                    ch->get_CachedIsOffscreen(&isOff);
                    RECT br{};
                    HRESULT hrBr = ch->get_CachedBoundingRectangle(&br);
                    QRect childPhys(
                      br.left, br.top, br.right - br.left, br.bottom - br.top);
                    QRect clipped = childPhys.intersected(win.physicalRect);
                    if (!isOff && SUCCEEDED(hrBr) && clipped.width() >= 12 &&
                        clipped.height() >= 12) {
                        win.cachedPhysicalControls.append(clipped);
                        if (visited + queue.size() < kMaxNodesPerWin) {
                            queue.enqueue({ ch, cur.depth + 1 });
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
#else
    Q_UNUSED(win)
    Q_UNUSED(cacheReqPtr)
    Q_UNUSED(trueCondPtr)
    Q_UNUSED(deadlineMs)
#endif
}

void SmartRegionDetector::captureDesktopWindows()
{
    m_windows.clear();
    refreshMonitorMappings();
#ifdef Q_OS_WIN
    WindowEnumCtx ctx;
    EnumWindows(enumWindowProc, reinterpret_cast<LPARAM>(&ctx));

    IUIAutomationCacheRequest* cacheReq = nullptr;
    IUIAutomationCondition* trueCond = nullptr;
    if (m_uia) {
        auto* uia = static_cast<IUIAutomation*>(m_uia);
        if (SUCCEEDED(uia->CreateCacheRequest(&cacheReq)) && cacheReq) {
            cacheReq->AddProperty(UIA_BoundingRectanglePropertyId);
            cacheReq->AddProperty(UIA_IsOffscreenPropertyId);
            cacheReq->put_TreeScope(TreeScope_Element);
        }
        uia->CreateTrueCondition(&trueCond);
    }

    QElapsedTimer totalBudget;
    totalBudget.start();
    int cachedWinCount = 0;

    for (const auto& pair : ctx.windows) {
        WindowInfo info;
        info.hwnd = reinterpret_cast<quintptr>(pair.first);
        info.physicalRect = pair.second;

        // Pre-cache controls for the top 8 visible desktop windows within 160ms budget
        if (cachedWinCount < 8 && totalBudget.elapsed() < 160) {
            qint64 remaining = std::max<qint64>(10, 160 - totalBudget.elapsed());
            cacheWindowControls(info, cacheReq, trueCond, remaining);
            ++cachedWinCount;
        }
        m_windows.append(std::move(info));
    }

    if (cacheReq) {
        cacheReq->Release();
    }
    if (trueCond) {
        trueCond->Release();
    }
#endif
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
        w.logicalRect =
          physicalToLogical(w.physicalRect).intersected(boundsLogical);
        w.cachedLogicalControls.clear();
        if (w.logicalRect.width() < 12 || w.logicalRect.height() < 12) {
            continue;
        }
        w.cachedLogicalControls.reserve(w.cachedPhysicalControls.size());
        for (const QRect& cr : w.cachedPhysicalControls) {
            QRect cl = physicalToLogical(cr).intersected(w.logicalRect);
            if (cl.width() >= 12 && cl.height() >= 12) {
                w.cachedLogicalControls.append(cl);
            }
        }
    }
}

QVector<QRect> SmartRegionDetector::detectRegionsAt(const QPoint& logicalPos,
                                                    bool forceVisualOnly)
{
    QVector<QRect> candidates;
    if (m_image.isNull()) {
        return candidates;
    }

    const QRect boundsLogical(0,
                              0,
                              qRound(m_image.width() / m_dpr),
                              qRound(m_image.height() / m_dpr));

    if (!forceVisualOnly) {
        // Pure in-memory Z-order lookup: first visible window containing logicalPos
        const WindowInfo* hitWin = nullptr;
        for (const auto& win : m_windows) {
            if (win.logicalRect.contains(logicalPos)) {
                hitWin = &win;
                break;
            }
        }

        if (hitWin) {
            const qint64 winArea =
              qint64(hitWin->logicalRect.width()) * hitWin->logicalRect.height();
            candidates.append(hitWin->logicalRect);
            for (const QRect& ctrl : hitWin->cachedLogicalControls) {
                if (ctrl.width() >= 20 && ctrl.height() >= 16 &&
                    ctrl.contains(logicalPos)) {
                    const qint64 ctrlArea = qint64(ctrl.width()) * ctrl.height();
                    if (ctrlArea * 10 < winArea * 9) {
                        candidates.append(ctrl);
                    }
                }
            }
        }
    }

    // Visual engine runs ONLY when forced (Alt) OR no structural window/control matched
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
    constexpr int kRadius = 600;
    constexpr int kEdgeDiff = 18;
    constexpr int kBgDiff = 16;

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
            if (maxRgbDiff(cur, seedColor) > kBgDiff &&
                maxRgbDiff(cur, prev) > kEdgeDiff) {
                return step - 1;
            }
        }
        return maxDist;
    };

    if (localMaxVar <= 22) {
        auto scanSide = [&](bool horizontal, int dir) -> int {
            QVector<int> stops;
            for (int off : { -24, -12, -4, 0, 4, 12, 24 }) {
                int sx =
                  horizontal ? cx : qBound(roi.left(), cx + off, roi.right());
                int sy =
                  horizontal ? qBound(roi.top(), cy + off, roi.bottom()) : cy;
                const QRgb* sline =
                  reinterpret_cast<const QRgb*>(img.constScanLine(sy));
                if (maxRgbDiff(sline[sx], seedColor) > kBgDiff) {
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
                    if (maxRgbDiff(cur, seedColor) > kBgDiff &&
                        maxRgbDiff(cur, prev) > kEdgeDiff) {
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

        int dLeft = scanSide(true, -1);
        int dRight = scanSide(true, 1);
        int dTop = scanSide(false, -1);
        int dBottom = scanSide(false, 1);

        // Require all 4 sides to hit a genuine visual boundary inside ROI
        if (dLeft < kRadius - 2 && dRight < kRadius - 2 &&
            dTop < kRadius - 2 && dBottom < kRadius - 2) {
            QRect candidate(QPoint(cx - dLeft, cy - dTop),
                            QPoint(cx + dRight, cy + dBottom));
            candidate = candidate.intersected(img.rect());
            if (candidate.width() >= 20 && candidate.height() >= 20 &&
                candidate.width() < W * 92 / 100 &&
                candidate.height() < H * 92 / 100) {
                return candidate;
            }
        }
    }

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
