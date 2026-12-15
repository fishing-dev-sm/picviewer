#pragma once

#include <QString>
#include <QVector3D>
#include <vector>

namespace pv {

struct MeshVertex {
    float px, py, pz;
    float nx, ny, nz;
    float r, g, b;
};

struct MeshData {
    std::vector<MeshVertex> vertices; // Non-indexed triangle list (3 vertices per triangle)
    QVector3D minBound{0, 0, 0};
    QVector3D maxBound{0, 0, 0};
    QVector3D originalSize{0, 0, 0};
    QString unit = QStringLiteral("mm");
    QString formatName;
    int objectCount = 1;
    QString errorMessage;

    bool isValid() const { return !vertices.empty() && errorMessage.isEmpty(); }
    int triangleCount() const { return static_cast<int>(vertices.size() / 3); }
};

MeshData loadMeshFile(const QString& filePath);

} // namespace pv
