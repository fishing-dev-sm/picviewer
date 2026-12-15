#pragma once

#include <QString>
#include <QStringList>

namespace pv {

enum class FileKind {
    Whiteboard,
    Image,
    AnimatedImage,
    Svg,
    Model3D,
    Pdf,
    Markdown,
    Text
};

FileKind detectFileKind(const QString& filePath);
QString fileKindLabel(FileKind kind);
bool isSupportedNavigableFile(const QString& filePath);
QStringList listSiblingFiles(const QString& filePath);
QString openFileFilter();

} // namespace pv
