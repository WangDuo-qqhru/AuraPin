// SPDX-License-Identifier: GPL-3.0-or-later

#include "utils/smartregiondetector.h"

#include <QPainter>
#include <QtTest/QtTest>
#include <cmath>

class TestSmartRegionDetector : public QObject
{
    Q_OBJECT

private slots:
    void testShrinkWhiteBorderCard()
    {
        QImage img(400, 300, QImage::Format_RGB32);
        img.fill(Qt::white);
        QPainter p(&img);
        p.fillRect(QRect(140, 110, 120, 80), QColor(43, 125, 233));
        p.end();

        // Loose selection with wide white margins around the 120x80 card
        QRect loose(80, 60, 240, 180);
        QRect shrunk = SmartRegionDetector::shrinkRectToContent(img, loose);

        QVERIFY(std::abs(shrunk.left() - 140) <= 3);
        QVERIFY(std::abs(shrunk.top() - 110) <= 3);
        QVERIFY(std::abs(shrunk.right() - 259) <= 3);
        QVERIFY(std::abs(shrunk.bottom() - 189) <= 3);
    }

    void testDetectVisualRegionCard()
    {
        QImage img(400, 300, QImage::Format_RGB32);
        img.fill(Qt::white);
        QPainter p(&img);
        p.fillRect(QRect(140, 110, 120, 80), QColor(232, 238, 246));
        p.setPen(QPen(QColor(180, 190, 205), 2));
        p.drawRect(QRect(140, 110, 119, 79));
        p.end();

        // Center point
        QRect rCenter =
          SmartRegionDetector::detectVisualRegionAt(img, QPoint(200, 150));
        QVERIFY(rCenter.isValid());
        QVERIFY(std::abs(rCenter.left() - 140) <= 4);
        QVERIFY(std::abs(rCenter.top() - 110) <= 4);
        QVERIFY(std::abs(rCenter.width() - 120) <= 8);
        QVERIFY(std::abs(rCenter.height() - 80) <= 8);

        // Off-center point inside the card
        QRect rOff =
          SmartRegionDetector::detectVisualRegionAt(img, QPoint(155, 170));
        QVERIFY(rOff.isValid());
        QVERIFY(rOff.contains(QPoint(155, 170)));
        QVERIFY(std::abs(rOff.width() - 120) <= 8);
        QVERIFY(std::abs(rOff.height() - 80) <= 8);
    }

    void testDetectVisualRegionGrid()
    {
        QImage img(500, 400, QImage::Format_RGB32);
        img.fill(QColor(246, 247, 249));
        QPainter p(&img);
        // 2x2 dashboard card grid
        const QRect cards[4] = {
            QRect(30, 30, 200, 150),
            QRect(260, 30, 200, 150),
            QRect(30, 210, 200, 150),
            QRect(260, 210, 200, 150),
        };
        for (const QRect& c : cards) {
            p.fillRect(c, Qt::white);
            p.setPen(QPen(QColor(200, 206, 216), 2));
            p.drawRect(c.adjusted(0, 0, -1, -1));
        }
        p.end();

        // Cursor inside bottom-right card
        QPoint pt(350, 285);
        QRect detected = SmartRegionDetector::detectVisualRegionAt(img, pt);
        QVERIFY(detected.isValid());
        QVERIFY(detected.contains(pt));
        QVERIFY(std::abs(detected.left() - 260) <= 6);
        QVERIFY(std::abs(detected.top() - 210) <= 6);
        QVERIFY(std::abs(detected.width() - 200) <= 10);
        QVERIFY(std::abs(detected.height() - 150) <= 10);
    }

    void testExpandRectToBorder()
    {
        QImage img(400, 300, QImage::Format_RGB32);
        img.fill(Qt::white);
        QPainter p(&img);
        p.fillRect(QRect(100, 80, 180, 120), QColor(235, 242, 252));
        p.setPen(QPen(QColor(43, 125, 233), 2));
        p.drawRect(QRect(100, 80, 179, 119));
        p.end();

        // Sub-rect strictly inside the card
        QRect inner(140, 110, 80, 50);
        QRect expanded = SmartRegionDetector::expandRectToBorder(img, inner);

        QVERIFY(std::abs(expanded.left() - 100) <= 4);
        QVERIFY(std::abs(expanded.top() - 80) <= 4);
        QVERIFY(std::abs(expanded.right() - 279) <= 4);
        QVERIFY(std::abs(expanded.bottom() - 199) <= 4);
    }

    void testOpenBackgroundReturnsEmpty()
    {
        QImage img(800, 600, QImage::Format_RGB32);
        img.fill(QColor(248, 249, 251));

        const QRect detected =
          SmartRegionDetector::detectVisualRegionAt(img, QPoint(400, 300));
        QVERIFY(detected.isEmpty());
    }

    void testBrowserViewportPreservedOverNinetyPercent()
    {
        QImage img(2560, 1550, QImage::Format_RGB32);
        img.fill(Qt::white);

        SmartRegionDetector detector;
        detector.setScreenshotImage(img, 1.0, QPoint(0, 0));

        const QRect fullWin(0, 0, 2560, 1550);
        // 占整窗 94.8% 面积的纯网页视口（仅顶部扣除 81px 标签/地址栏）
        const QRect viewport(0, 81, 2560, 1469);
        detector.setTestWindowRegions(fullWin, { viewport });

        // 光标位于网页区域内：首位应精准吸附纯网页视口，次位为整窗
        const QVector<QRect> inPage =
          detector.detectRegionsAt(QPoint(800, 264), false);
        QVERIFY(inPage.size() >= 2);
        QCOMPARE(inPage.at(0), viewport);
        QCOMPARE(inPage.at(1), fullWin);

        // 光标位于顶栏标题/标签区：首位应直接吸附整窗
        const QVector<QRect> inTitle =
          detector.detectRegionsAt(QPoint(800, 20), false);
        QVERIFY(!inTitle.isEmpty());
        QCOMPARE(inTitle.at(0), fullWin);
    }

    void testDetectTopChromeViewportVisual()
    {
        QImage img(1200, 800, QImage::Format_RGB32);
        img.fill(Qt::white);
        QPainter p(&img);
        // 顶部 80px 浏览器标签/地址栏灰底 + 1px 深色分割线
        p.fillRect(QRect(0, 0, 1200, 80), QColor(232, 236, 241));
        p.fillRect(QRect(0, 80, 1200, 1), QColor(205, 212, 222));
        p.end();

        const QRect vp = SmartRegionDetector::detectContentViewport(
          img, QRect(0, 0, 1200, 800));
        QVERIFY(vp.isValid());
        QCOMPARE(vp.left(), 0);
        QCOMPARE(vp.width(), 1200);
        QVERIFY(std::abs(vp.top() - 80) <= 2);
        QVERIFY(vp.height() >= 718);
    }

    void testVisualCardFallbackInsideWindow()
    {
        QImage img(1200, 800, QImage::Format_RGB32);
        img.fill(Qt::white);
        QPainter p(&img);
        // 网页内绘制一个 360x200 表单卡片（无任何 UIA 子节点）
        p.fillRect(QRect(300, 220, 360, 200), QColor(244, 247, 252));
        p.setPen(QPen(QColor(195, 205, 220), 2));
        p.drawRect(QRect(300, 220, 359, 199));
        p.end();

        SmartRegionDetector detector;
        detector.setScreenshotImage(img, 1.0, QPoint(0, 0));
        const QRect fullWin(0, 0, 1200, 800);
        const QRect viewport(0, 80, 1200, 720);
        detector.setTestWindowRegions(fullWin, { viewport });

        // 默认悬停模式（forceVisualOnly = false）：稳稳锁定在纯网页视口，不因正文或内部自绘引发频闪
        const QVector<QRect> hoverStable =
          detector.detectRegionsAt(QPoint(460, 310), false);
        QVERIFY(!hoverStable.isEmpty());
        QCOMPARE(hoverStable.at(0), viewport);

        // 按住 Alt 主动触发视觉射线（forceVisualOnly = true）：精准吸附 360x200 卡片
        const QVector<QRect> onCardAlt =
          detector.detectRegionsAt(QPoint(460, 310), true);
        QVERIFY(!onCardAlt.isEmpty());
        QVERIFY(std::abs(onCardAlt.at(0).left() - 300) <= 6);
        QVERIFY(std::abs(onCardAlt.at(0).top() - 220) <= 6);
        QVERIFY(std::abs(onCardAlt.at(0).width() - 360) <= 10);

        // 悬停空白处：首位稳稳落在纯网页视口上
        const QVector<QRect> onBlank =
          detector.detectRegionsAt(QPoint(950, 500), false);
        QVERIFY(!onBlank.isEmpty());
        QCOMPARE(onBlank.at(0), viewport);
    }

    void testSmallListItemRowsFilteredOut()
    {
        QImage img(2400, 1440, QImage::Format_RGB32);
        img.fill(Qt::white);

        SmartRegionDetector detector;
        detector.setScreenshotImage(img, 1.0, QPoint(0, 0));

        const QRect fullWin(0, 0, 2400, 1440);
        const QRect fileListPane(120, 60, 2276, 1379);
        const QRect row1(124, 100, 1027, 29);
        const QRect row2(124, 131, 1027, 29);
        const QRect smallBtn(20, 16, 60, 28);
        detector.setTestWindowRegions(
          fullWin, { fileListPane, row1, row2, smallBtn });

        // 光标落在 29px 文件行内以及两行之间的 2px 缝隙：首位应始终稳定锁定为整个文件列表区
        const QVector<QRect> onRow =
          detector.detectRegionsAt(QPoint(400, 114), false);
        QVERIFY(!onRow.isEmpty());
        QCOMPARE(onRow.at(0), fileListPane);

        const QVector<QRect> onGap =
          detector.detectRegionsAt(QPoint(400, 130), false);
        QVERIFY(!onGap.isEmpty());
        QCOMPARE(onGap.at(0), fileListPane);

        // 光标落在 60x28 小按钮上：应回退整窗，不抖动吸附细碎小按钮
        const QVector<QRect> onBtn =
          detector.detectRegionsAt(QPoint(40, 28), false);
        QVERIFY(!onBtn.isEmpty());
        QCOMPARE(onBtn.at(0), fullWin);
    }

    void testDetectLightGrayGithubStyleInputBox()
    {
        // 模拟 1920x1080 纯白页面上的 GitHub 浅灰细边大文本框 (#F6F8FA + 1px #D0D7DE)
        QImage img(1920, 1080, QImage::Format_RGB32);
        img.fill(Qt::white);
        QPainter p(&img);
        const QRect box(420, 320, 900, 280);
        p.fillRect(box, QColor(0xF6, 0xF8, 0xFA));
        p.setPen(QPen(QColor(0xD0, 0xD7, 0xDE), 1));
        p.drawRect(box.adjusted(0, 0, -1, -1));
        p.end();

        const QRect detected =
          SmartRegionDetector::detectVisualRegionAt(img, QPoint(860, 450));
        QVERIFY(detected.isValid());
        QVERIFY(std::abs(detected.left() - box.left()) <= 6);
        QVERIFY(std::abs(detected.top() - box.top()) <= 6);
        QVERIFY(std::abs(detected.width() - box.width()) <= 10);
        QVERIFY(std::abs(detected.height() - box.height()) <= 10);
    }

    void testDetectSidebarAndContentSplit()
    {
        QImage img(1200, 800, QImage::Format_RGB32);
        img.fill(Qt::white);
        QPainter p(&img);
        // 顶部 64px 顶栏 + 左侧 240px 浅灰侧栏 + 分界线
        p.fillRect(QRect(0, 0, 1200, 64), QColor(232, 237, 244));
        p.fillRect(QRect(0, 64, 1200, 1), QColor(200, 208, 220));
        p.fillRect(QRect(0, 65, 240, 735), QColor(242, 245, 250));
        p.fillRect(QRect(240, 65, 1, 735), QColor(200, 208, 220));
        p.end();

        SmartRegionDetector detector;
        detector.setTestWindowRegions(QRect(0, 0, 1200, 800), {});
        detector.setScreenshotImage(img, 1.0, QPoint(0, 0));

        // 光标在左侧导航栏内：应优先命中左侧导航栏，其次纯内容视口、整窗
        const QVector<QRect> inSidebar =
          detector.detectRegionsAt(QPoint(120, 300), false);
        QVERIFY(inSidebar.size() >= 3);
        QVERIFY(std::abs(inSidebar.at(0).width() - 240) <= 6);

        // 光标在右侧主工作区：应优先命中右侧主工作区，其次纯内容视口、整窗
        const QVector<QRect> inMain =
          detector.detectRegionsAt(QPoint(700, 400), false);
        QVERIFY(inMain.size() >= 3);
        QVERIFY(std::abs(inMain.at(0).left() - 240) <= 6);
        QVERIFY(inMain.at(0).width() >= 950);
    }

    void testCaptureDesktopWindowsNonBlocking()
    {
        QElapsedTimer timer;
        timer.start();
        {
            SmartRegionDetector detector;
            detector.captureDesktopWindows();
            // 同步阶段纯 Win32 枚举必须在 150ms 内返回，绝不被跨进程 UIA COM 阻塞
            QVERIFY(timer.elapsed() < 150);
        }
    }

    void testAsyncMergeAfterSetScreenshot()
    {
        QImage img(1280, 720, QImage::Format_RGB32);
        img.fill(Qt::white);

        QElapsedTimer timer;
        timer.start();
        SmartRegionDetector detector;
        detector.captureDesktopWindows();
        detector.setScreenshotImage(img, 1.0, QPoint(0, 0));
        QVERIFY(timer.elapsed() < 250);
    }
};

QTEST_MAIN(TestSmartRegionDetector)
#include "test_smart_region_detector.moc"
