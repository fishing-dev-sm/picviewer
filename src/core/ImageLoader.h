#pragma once

#include <QImage>
#include <QSize>
#include <QString>

namespace pv {

struct LoadedImage {
    QImage image;
    QSize originalSize;
    QString formatName;
    QString errorMessage;

    bool isValid() const { return !image.isNull() && errorMessage.isEmpty(); }
};

LoadedImage loadImageFile(const QString& filePath);
LoadedImage loadSvgFile(const QString& filePath, int targetMaxEdge = 1600);

} // namespace pv
