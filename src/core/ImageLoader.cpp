#include "core/ImageLoader.h"

#include <QFileInfo>
#include <QImageReader>
#include <QPainter>
#include <QSvgRenderer>
#include <avif/avif.h>
#include <algorithm>
#include <cstring>

namespace pv {

namespace {

LoadedImage loadAvifFile(const QString& filePath) {
    LoadedImage result;
    result.formatName = QStringLiteral("AVIF");

    avifImage* avifImg = avifImageCreateEmpty();
    avifDecoder* decoder = avifDecoderCreate();
    if (!avifImg || !decoder) {
        if (avifImg) avifImageDestroy(avifImg);
        if (decoder) avifDecoderDestroy(decoder);
        result.errorMessage = QStringLiteral("无法初始化 AVIF 解码器");
        return result;
    }

    const QByteArray pathUtf8 = filePath.toUtf8();
    avifResult res = avifDecoderReadFile(decoder, avifImg, pathUtf8.constData());
    if (res != AVIF_RESULT_OK) {
        result.errorMessage = QStringLiteral("AVIF 解码失败: %1")
            .arg(QString::fromUtf8(avifResultToString(res)));
        avifImageDestroy(avifImg);
        avifDecoderDestroy(decoder);
        return result;
    }

    avifRGBImage rgb;
    avifRGBImageSetDefaults(&rgb, avifImg);
    rgb.format = AVIF_RGB_FORMAT_RGBA;
    rgb.depth = 8;

    res = avifRGBImageAllocatePixels(&rgb);
    if (res != AVIF_RESULT_OK) {
        result.errorMessage = QStringLiteral("AVIF 像素缓冲分配失败");
        avifImageDestroy(avifImg);
        avifDecoderDestroy(decoder);
        return result;
    }

    res = avifImageYUVToRGB(avifImg, &rgb);
    if (res != AVIF_RESULT_OK) {
        result.errorMessage = QStringLiteral("AVIF 色彩空间转换失败: %1")
            .arg(QString::fromUtf8(avifResultToString(res)));
        avifRGBImageFreePixels(&rgb);
        avifImageDestroy(avifImg);
        avifDecoderDestroy(decoder);
        return result;
    }

    QImage img(static_cast<int>(rgb.width), static_cast<int>(rgb.height), QImage::Format_RGBA8888);
    for (uint32_t y = 0; y < rgb.height; ++y) {
        std::memcpy(img.scanLine(static_cast<int>(y)),
                    rgb.pixels + static_cast<size_t>(y) * rgb.rowBytes,
                    static_cast<size_t>(rgb.width) * 4);
    }

    result.originalSize = img.size();
    result.image = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);

    avifRGBImageFreePixels(&rgb);
    avifImageDestroy(avifImg);
    avifDecoderDestroy(decoder);
    return result;
}

} // namespace

LoadedImage loadSvgFile(const QString& filePath, int targetMaxEdge) {
    LoadedImage result;
    result.formatName = QStringLiteral("SVG");

    QSvgRenderer renderer(filePath);
    if (!renderer.isValid()) {
        result.errorMessage = QStringLiteral("无效的 SVG 文件");
        return result;
    }

    QSizeF defSize = renderer.defaultSize();
    if (!defSize.isValid() || defSize.width() <= 0 || defSize.height() <= 0) {
        defSize = QSizeF(1024, 1024);
    }
    result.originalSize = defSize.toSize();

    QSizeF renderSize = defSize;
    const qreal maxEdge = std::max(defSize.width(), defSize.height());
    if (targetMaxEdge > 0 && maxEdge > 0) {
        const qreal scale = static_cast<qreal>(targetMaxEdge) / maxEdge;
        renderSize = QSizeF(
            std::clamp(defSize.width() * scale, 1.0, 4096.0),
            std::clamp(defSize.height() * scale, 1.0, 4096.0));
    }

    QImage img(renderSize.toSize(), QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    renderer.render(&painter, QRectF(QPointF(0, 0), renderSize));
    painter.end();

    result.image = img;
    return result;
}

LoadedImage loadImageFile(const QString& filePath) {
    const QString ext = QFileInfo(filePath).suffix().toLower();
    if (ext == "avif") {
        return loadAvifFile(filePath);
    }
    if (ext == "svg" || ext == "svgz") {
        return loadSvgFile(filePath);
    }

    LoadedImage result;
    QImageReader::setAllocationLimit(1024);
    QImageReader reader(filePath);
    reader.setAutoTransform(true);

    const QByteArray fmt = reader.format();
    result.formatName = fmt.isEmpty() ? ext.toUpper() : QString::fromLatin1(fmt).toUpper();

    QImage img = reader.read();
    if (img.isNull()) {
        // Fallback: try libavif if extension was missing/wrong
        LoadedImage avifAttempt = loadAvifFile(filePath);
        if (avifAttempt.isValid()) {
            return avifAttempt;
        }
        result.errorMessage = reader.errorString().isEmpty()
            ? QStringLiteral("无法读取图像文件")
            : reader.errorString();
        return result;
    }

    result.originalSize = img.size();
    if (img.format() != QImage::Format_ARGB32_Premultiplied) {
        img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }
    result.image = img;
    return result;
}

} // namespace pv
