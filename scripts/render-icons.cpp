#include <QBuffer>
#include <QByteArray>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QSvgRenderer>
#include <QtEndian>
#include <QVector>

static bool renderSvgToImage(const QString& svgPath, int size, QImage& out)
{
    QSvgRenderer renderer(svgPath);
    if (!renderer.isValid()) {
        return false;
    }
    out = QImage(size, size, QImage::Format_ARGB32);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    renderer.render(&p, QRectF(0, 0, size, size));
    return true;
}

static bool writePngIco(const QString& svgPath, const QString& icoPath)
{
    const QVector<int> sizes = { 16, 24, 32, 48, 64, 128, 256 };
    QVector<QByteArray> pngChunks;
    pngChunks.reserve(sizes.size());

    for (int sz : sizes) {
        QImage img;
        if (!renderSvgToImage(svgPath, sz, img)) {
            return false;
        }
        QByteArray ba;
        QBuffer buf(&ba);
        buf.open(QIODevice::WriteOnly);
        if (!img.save(&buf, "PNG")) {
            return false;
        }
        pngChunks.append(ba);
    }

    QFile outFile(icoPath);
    if (!outFile.open(QIODevice::WriteOnly)) {
        return false;
    }

    QDataStream ds(&outFile);
    ds.setByteOrder(QDataStream::LittleEndian);

    // ICONDIR
    ds << quint16(0) << quint16(1) << quint16(sizes.size());

    quint32 offset = 6 + static_cast<quint32>(sizes.size()) * 16;
    for (int i = 0; i < sizes.size(); ++i) {
        const quint8 wh = (sizes[i] >= 256) ? 0 : static_cast<quint8>(sizes[i]);
        const quint32 chunkSize = static_cast<quint32>(pngChunks[i].size());
        ds << wh << wh << quint8(0) << quint8(0);
        ds << quint16(1) << quint16(32);
        ds << chunkSize << offset;
        offset += chunkSize;
    }
    for (const QByteArray& chunk : pngChunks) {
        outFile.write(chunk);
    }
    return true;
}

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    const QString repoRoot =
      (argc > 1) ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath();
    const QString appDir = repoRoot + QStringLiteral("/data/img/app");
    const QString mainSvg = appDir + QStringLiteral("/flameshot.svg");
    const QString monoSvg = appDir + QStringLiteral("/flameshot.monochrome.svg");

    QFile::remove(appDir + QStringLiteral("/org.flameshot.Flameshot.svg"));
    QFile::copy(mainSvg, appDir + QStringLiteral("/org.flameshot.Flameshot.svg"));

    QImage img;
    if (!renderSvgToImage(mainSvg, 256, img)) return 2;
    img.save(appDir + QStringLiteral("/flameshot.png"), "PNG");
    img.save(appDir + QStringLiteral("/org.flameshot.Flameshot.png"), "PNG");

    if (!renderSvgToImage(mainSvg, 1024, img)) return 3;
    img.save(appDir + QStringLiteral("/org.flameshot.Flameshot-1024.png"), "PNG");

    if (!renderSvgToImage(monoSvg, 256, img)) return 4;
    img.save(appDir + QStringLiteral("/flameshot.monochrome.png"), "PNG");

    if (!renderSvgToImage(monoSvg, 1024, img)) return 5;
    img.save(appDir + QStringLiteral("/flameshot.monochrome-1024.png"), "PNG");

    if (!writePngIco(mainSvg, appDir + QStringLiteral("/flameshot.ico"))) return 6;
    return 0;
}
