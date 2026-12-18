#include <QColor>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QGuiApplication>
#include <QImage>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QRectF>
#include <QSvgRenderer>

namespace {

void drawWelcomeBitmap(const QString& svgPath, const QString& outPath)
{
    constexpr int W = 328;
    constexpr int H = 628;
    QImage img(W, H, QImage::Format_RGB888);
    img.fill(QColor(11, 18, 38));

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    // 1. 深海暗夜极光底色渐变
    QLinearGradient bgGrad(0, 0, W, H);
    bgGrad.setColorAt(0.0, QColor(11, 18, 38));
    bgGrad.setColorAt(0.55, QColor(22, 35, 72));
    bgGrad.setColorAt(1.0, QColor(12, 24, 52));
    p.fillRect(0, 0, W, H, bgGrad);

    // 2. 柔青蓝与靛蓝极光光晕
    {
        QRadialGradient aura1(QPointF(W * 0.25, H * 0.24), W * 0.85);
        aura1.setColorAt(0.0, QColor(6, 182, 212, 108));
        aura1.setColorAt(0.5, QColor(29, 78, 216, 56));
        aura1.setColorAt(1.0, QColor(11, 18, 38, 0));
        p.fillRect(0, 0, W, H, aura1);

        QRadialGradient aura2(QPointF(W * 0.85, H * 0.82), W * 0.9);
        aura2.setColorAt(0.0, QColor(59, 130, 246, 92));
        aura2.setColorAt(0.55, QColor(99, 102, 241, 44));
        aura2.setColorAt(1.0, QColor(11, 18, 38, 0));
        p.fillRect(0, 0, W, H, aura2);
    }

    // 3. 液态玻璃弧形折射波带
    {
        QPainterPath wave1;
        wave1.moveTo(-40, H * 0.34);
        wave1.cubicTo(W * 0.28, H * 0.22, W * 0.68, H * 0.44, W + 40, H * 0.30);
        wave1.lineTo(W + 40, H * 0.56);
        wave1.cubicTo(W * 0.65, H * 0.66, W * 0.25, H * 0.46, -40, H * 0.58);
        wave1.closeSubpath();

        QLinearGradient wg1(0, H * 0.22, W, H * 0.62);
        wg1.setColorAt(0.0, QColor(255, 255, 255, 28));
        wg1.setColorAt(0.5, QColor(125, 211, 252, 24));
        wg1.setColorAt(1.0, QColor(255, 255, 255, 8));
        p.fillPath(wave1, wg1);

        QPainterPath rimArc;
        rimArc.moveTo(-20, H * 0.34);
        rimArc.cubicTo(W * 0.28, H * 0.22, W * 0.68, H * 0.44, W + 20, H * 0.30);
        p.setPen(QPen(QColor(224, 247, 255, 78), 1.4));
        p.setBrush(Qt::NoBrush);
        p.drawPath(rimArc);
    }

    // 4. 上中部：半透明圆角液态玻璃徽章卡片 + 晶透快门图标
    const QRectF badgeCard(W * 0.5 - 82, 54, 164, 164);
    {
        QRadialGradient iconGlow(badgeCard.center(), 118);
        iconGlow.setColorAt(0.0, QColor(165, 243, 252, 95));
        iconGlow.setColorAt(0.6, QColor(56, 189, 248, 35));
        iconGlow.setColorAt(1.0, QColor(0, 0, 0, 0));
        p.fillRect(QRectF(badgeCard.center().x() - 125,
                          badgeCard.center().y() - 125,
                          250,
                          250),
                   iconGlow);

        QPainterPath cardPath;
        cardPath.addRoundedRect(badgeCard, 34, 34);
        QLinearGradient cardFill(badgeCard.topLeft(), badgeCard.bottomRight());
        cardFill.setColorAt(0.0, QColor(255, 255, 255, 42));
        cardFill.setColorAt(1.0, QColor(148, 197, 255, 16));
        p.fillPath(cardPath, cardFill);

        // 顶部弧形高光
        p.save();
        p.setClipPath(cardPath);
        QLinearGradient spec(badgeCard.left(), badgeCard.top(), badgeCard.left(), badgeCard.top() + 56);
        spec.setColorAt(0.0, QColor(255, 255, 255, 72));
        spec.setColorAt(1.0, QColor(255, 255, 255, 0));
        p.fillRect(QRectF(badgeCard.left(), badgeCard.top(), badgeCard.width(), 56), spec);
        p.restore();

        QLinearGradient borderGrad(badgeCard.topLeft(), badgeCard.bottomRight());
        borderGrad.setColorAt(0.0, QColor(255, 255, 255, 130));
        borderGrad.setColorAt(0.5, QColor(125, 211, 252, 65));
        borderGrad.setColorAt(1.0, QColor(255, 255, 255, 40));
        p.setPen(QPen(borderGrad, 1.5));
        p.drawPath(cardPath);

        QSvgRenderer svg(svgPath);
        if (svg.isValid()) {
            const QRectF iconRect(W * 0.5 - 62, badgeCard.center().y() - 62, 124, 124);
            svg.render(&p, iconRect);
        }
    }

    // 5. 品牌标题排版
    {
        QFont titleFont(QStringLiteral("Microsoft YaHei UI"));
        titleFont.setPixelSize(30);
        titleFont.setWeight(QFont::Bold);
        p.setFont(titleFont);
        p.setPen(QColor(248, 250, 252));
        p.drawText(QRectF(24, 240, W - 48, 40), Qt::AlignCenter, QStringLiteral("AuraPin"));

        QFont subFont(QStringLiteral("Microsoft YaHei UI"));
        subFont.setPixelSize(16);
        subFont.setWeight(QFont::DemiBold);
        p.setFont(subFont);
        p.setPen(QColor(165, 243, 252));
        p.drawText(QRectF(24, 282, W - 48, 28), Qt::AlignCenter, QStringLiteral("极光贴图 · 本地离线工作台"));
    }

    // 6. 底部半透明玻璃特性清单卡片
    {
        const QRectF listCard(24, 344, W - 48, 246);
        QPainterPath listPath;
        listPath.addRoundedRect(listCard, 18, 18);

        QLinearGradient listFill(listCard.topLeft(), listCard.bottomLeft());
        listFill.setColorAt(0.0, QColor(255, 255, 255, 26));
        listFill.setColorAt(1.0, QColor(15, 23, 42, 70));
        p.fillPath(listPath, listFill);

        p.setPen(QPen(QColor(224, 247, 255, 68), 1.2));
        p.drawPath(listPath);

        const QStringList items = {
            QStringLiteral("智能吸附窗口与控件截图"),
            QStringLiteral("剪贴板多类型悬浮贴图"),
            QStringLiteral("本地离线 RapidOCR 识别"),
            QStringLiteral("滚动长截图与录屏 GIF"),
            QStringLiteral("100% 本地离线 · 零广告打扰")
        };

        QFont itemFont(QStringLiteral("Microsoft YaHei UI"));
        itemFont.setPixelSize(14);
        itemFont.setWeight(QFont::Normal);
        p.setFont(itemFont);

        qreal y = listCard.top() + 26;
        for (const QString& text : items) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(56, 189, 248));
            p.drawEllipse(QPointF(listCard.left() + 24, y + 11), 3.6, 3.6);

            p.setPen(QColor(241, 245, 249));
            p.drawText(QRectF(listCard.left() + 38, y, listCard.width() - 52, 24),
                       Qt::AlignVCenter | Qt::AlignLeft,
                       text);
            y += 41;
        }
    }

    p.end();
    QDir().mkpath(QFileInfo(outPath).absolutePath());
    img.save(outPath, "BMP");
}

void drawHeaderBitmap(const QString& svgPath, const QString& outPath)
{
    constexpr int W = 300;
    constexpr int H = 114;
    QImage img(W, H, QImage::Format_RGB888);
    img.fill(Qt::white);

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    // 与 NSIS 顶栏白底自然融合的柔光极光淡蓝过渡
    QLinearGradient bg(0, 0, W, H);
    bg.setColorAt(0.0, QColor(255, 255, 255));
    bg.setColorAt(0.35, QColor(246, 250, 255));
    bg.setColorAt(0.75, QColor(229, 241, 255));
    bg.setColorAt(1.0, QColor(214, 234, 255));
    p.fillRect(0, 0, W, H, bg);

    // 柔光极光弧线
    QPainterPath arc;
    arc.moveTo(40, H);
    arc.cubicTo(130, 62, 210, 88, W, 18);
    arc.lineTo(W, H);
    arc.closeSubpath();
    QLinearGradient arcGrad(80, 20, W, H);
    arcGrad.setColorAt(0.0, QColor(56, 189, 248, 26));
    arcGrad.setColorAt(1.0, QColor(59, 130, 246, 52));
    p.fillPath(arc, arcGrad);

    QPainterPath rim;
    rim.moveTo(40, H);
    rim.cubicTo(130, 62, 210, 88, W, 18);
    p.setPen(QPen(QColor(125, 211, 252, 110), 1.4));
    p.setBrush(Qt::NoBrush);
    p.drawPath(rim);

    // 晶透快门徽章 + 图标（居右显示，适配 MUI_HEADERIMAGE_RIGHT）
    const QRectF pill(W - 96, (H - 76) * 0.5, 76, 76);
    QPainterPath pillPath;
    pillPath.addRoundedRect(pill, 20, 20);
    QLinearGradient pillFill(pill.topLeft(), pill.bottomRight());
    pillFill.setColorAt(0.0, QColor(255, 255, 255, 225));
    pillFill.setColorAt(1.0, QColor(224, 242, 254, 195));
    p.fillPath(pillPath, pillFill);
    p.setPen(QPen(QColor(147, 197, 253, 185), 1.4));
    p.drawPath(pillPath);

    QSvgRenderer svg(svgPath);
    if (svg.isValid()) {
        const QRectF iconRect(pill.center().x() - 28, pill.center().y() - 28, 56, 56);
        svg.render(&p, iconRect);
    }

    p.end();
    QDir().mkpath(QFileInfo(outPath).absolutePath());
    img.save(outPath, "BMP");
}

} // namespace

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    const QString repoRoot =
      (argc > 1) ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath();
    const QString svgPath = repoRoot + QStringLiteral("/data/img/app/flameshot.svg");
    const QString assetDir = repoRoot + QStringLiteral("/packaging/windows/assets");

    drawWelcomeBitmap(svgPath, assetDir + QStringLiteral("/welcome.bmp"));
    drawHeaderBitmap(svgPath, assetDir + QStringLiteral("/header.bmp"));
    return 0;
}
