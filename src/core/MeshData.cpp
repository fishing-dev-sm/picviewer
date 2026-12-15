#include "core/MeshData.h"

#include <QByteArray>
#include <QColor>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMatrix4x4>
#include <QStringList>
#include <QTextStream>
#include <QXmlStreamReader>
#include <zip.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>

namespace pv {

namespace {

constexpr float kDefaultR = 0.28f;
constexpr float kDefaultG = 0.52f;
constexpr float kDefaultB = 0.85f;

QVector3D computeNormal(const QVector3D& a, const QVector3D& b, const QVector3D& c) {
    QVector3D n = QVector3D::crossProduct(b - a, c - a);
    const float len = n.length();
    if (len > 1e-8f) {
        return n / len;
    }
    return QVector3D(0.0f, 0.0f, 1.0f);
}

void finalizeMeshBounds(MeshData& mesh) {
    if (mesh.vertices.empty()) {
        return;
    }
    QVector3D mn(std::numeric_limits<float>::max(),
                 std::numeric_limits<float>::max(),
                 std::numeric_limits<float>::max());
    QVector3D mx(std::numeric_limits<float>::lowest(),
                 std::numeric_limits<float>::lowest(),
                 std::numeric_limits<float>::lowest());

    for (const MeshVertex& v : mesh.vertices) {
        mn.setX(std::min(mn.x(), v.px));
        mn.setY(std::min(mn.y(), v.py));
        mn.setZ(std::min(mn.z(), v.pz));
        mx.setX(std::max(mx.x(), v.px));
        mx.setY(std::max(mx.y(), v.py));
        mx.setZ(std::max(mx.z(), v.pz));
    }

    mesh.originalSize = mx - mn;

    // Center X and Y around 0, sit bottom Z on 0 for intuitive CAD/3D-print inspection
    const QVector3D offset((mn.x() + mx.x()) * 0.5f,
                           (mn.y() + mx.y()) * 0.5f,
                           mn.z());
    for (MeshVertex& v : mesh.vertices) {
        v.px -= offset.x();
        v.py -= offset.y();
        v.pz -= offset.z();
    }

    mesh.minBound = mn - offset;
    mesh.maxBound = mx - offset;
}

MeshData loadStlFile(const QString& filePath) {
    MeshData mesh;
    mesh.formatName = QStringLiteral("STL");

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        mesh.errorMessage = QStringLiteral("无法打开 STL 文件");
        return mesh;
    }

    const QByteArray raw = file.readAll();
    if (raw.size() < 15) {
        mesh.errorMessage = QStringLiteral("STL 文件内容过短");
        return mesh;
    }

    bool isBinary = false;
    uint32_t triCount = 0;
    if (raw.size() >= 84) {
        std::memcpy(&triCount, raw.constData() + 80, sizeof(uint32_t));
        const qint64 expectedSize = 84 + static_cast<qint64>(triCount) * 50;
        if (triCount > 0 && expectedSize == raw.size()) {
            isBinary = true;
        }
    }

    if (isBinary) {
        mesh.formatName = QStringLiteral("STL (Binary)");
        mesh.vertices.reserve(static_cast<size_t>(triCount) * 3);
        const char* ptr = raw.constData() + 84;
        for (uint32_t i = 0; i < triCount; ++i) {
            float floats[12];
            std::memcpy(floats, ptr, 48);
            uint16_t attr = 0;
            std::memcpy(&attr, ptr + 48, 2);
            ptr += 50;

            QVector3D n(floats[0], floats[1], floats[2]);
            const QVector3D v0(floats[3], floats[4], floats[5]);
            const QVector3D v1(floats[6], floats[7], floats[8]);
            const QVector3D v2(floats[9], floats[10], floats[11]);

            if (n.lengthSquared() < 1e-8f) {
                n = computeNormal(v0, v1, v2);
            } else {
                n.normalize();
            }

            float r = kDefaultR, g = kDefaultG, b = kDefaultB;
            // Support VisCAM / SolidView 15-bit binary STL face color if valid bit is set
            if ((attr & 0x8000u) != 0) {
                r = static_cast<float>((attr >> 10) & 0x1Fu) / 31.0f;
                g = static_cast<float>((attr >> 5) & 0x1Fu) / 31.0f;
                b = static_cast<float>(attr & 0x1Fu) / 31.0f;
            }

            mesh.vertices.push_back({v0.x(), v0.y(), v0.z(), n.x(), n.y(), n.z(), r, g, b});
            mesh.vertices.push_back({v1.x(), v1.y(), v1.z(), n.x(), n.y(), n.z(), r, g, b});
            mesh.vertices.push_back({v2.x(), v2.y(), v2.z(), n.x(), n.y(), n.z(), r, g, b});
        }
    } else {
        mesh.formatName = QStringLiteral("STL (ASCII)");
        QTextStream ts(raw);
        QVector3D currentNormal(0, 0, 0);
        QVector3D triVerts[3];
        int vertIdx = 0;

        while (!ts.atEnd()) {
            const QString line = ts.readLine().trimmed();
            if (line.startsWith(QLatin1String("facet normal"), Qt::CaseInsensitive)) {
                const QStringList parts = line.split(' ', Qt::SkipEmptyParts);
                if (parts.size() >= 5) {
                    currentNormal = QVector3D(parts[2].toFloat(), parts[3].toFloat(), parts[4].toFloat());
                } else {
                    currentNormal = QVector3D(0, 0, 0);
                }
                vertIdx = 0;
            } else if (line.startsWith(QLatin1String("vertex"), Qt::CaseInsensitive)) {
                const QStringList parts = line.split(' ', Qt::SkipEmptyParts);
                if (parts.size() >= 4 && vertIdx < 3) {
                    triVerts[vertIdx++] = QVector3D(parts[1].toFloat(), parts[2].toFloat(), parts[3].toFloat());
                }
                if (vertIdx == 3) {
                    QVector3D n = currentNormal.lengthSquared() > 1e-8f
                        ? currentNormal.normalized()
                        : computeNormal(triVerts[0], triVerts[1], triVerts[2]);
                    for (int k = 0; k < 3; ++k) {
                        mesh.vertices.push_back({
                            triVerts[k].x(), triVerts[k].y(), triVerts[k].z(),
                            n.x(), n.y(), n.z(),
                            kDefaultR, kDefaultG, kDefaultB
                        });
                    }
                    vertIdx = 0;
                }
            }
        }
    }

    if (mesh.vertices.empty()) {
        mesh.errorMessage = QStringLiteral("STL 文件中未找到有效三角形网格");
        return mesh;
    }

    finalizeMeshBounds(mesh);
    return mesh;
}

// --- 3MF Support ---

struct ThreeMfColor {
    float r = kDefaultR;
    float g = kDefaultG;
    float b = kDefaultB;
};

struct ThreeMfTriangle {
    int v1 = 0, v2 = 0, v3 = 0;
    int pid = -1;
    int p1 = -1;
};

struct ThreeMfComponent {
    int objectId = -1;
    QString externalPath;
    QMatrix4x4 transform;
};

struct ThreeMfObject {
    int id = -1;
    int defaultPid = -1;
    int defaultPindex = -1;
    std::vector<QVector3D> vertices;
    std::vector<ThreeMfTriangle> triangles;
    std::vector<ThreeMfComponent> components;
};

struct ThreeMfModelDoc {
    QString unit = QStringLiteral("mm");
    QHash<int, std::vector<ThreeMfColor>> palettes;
    QHash<int, ThreeMfObject> objects;
    std::vector<ThreeMfComponent> buildItems;
};

ThreeMfColor parseHexColor(const QString& hex) {
    QString s = hex.trimmed();
    if (!s.startsWith('#')) {
        return {};
    }
    // 3MF uses #RRGGBB or #RRGGBBAA (unlike Qt's #AARRGGBB)
    if (s.size() == 7 || s.size() == 9) {
        bool okR = false, okG = false, okB = false;
        const int r = s.mid(1, 2).toInt(&okR, 16);
        const int g = s.mid(3, 2).toInt(&okG, 16);
        const int b = s.mid(5, 2).toInt(&okB, 16);
        if (okR && okG && okB) {
            return {r / 255.0f, g / 255.0f, b / 255.0f};
        }
    }
    return {};
}

QMatrix4x4 parse3mfTransform(const QString& str) {
    QMatrix4x4 mat;
    mat.setToIdentity();
    if (str.trimmed().isEmpty()) {
        return mat;
    }
    const QStringList parts = str.split(' ', Qt::SkipEmptyParts);
    if (parts.size() != 12) {
        return mat;
    }
    float m[12];
    for (int i = 0; i < 12; ++i) {
        bool ok = false;
        m[i] = parts[i].toFloat(&ok);
        if (!ok) {
            return mat;
        }
    }
    // 3MF row-vector affine matrix:
    // x' = x*m0 + y*m3 + z*m6 + m9
    // y' = x*m1 + y*m4 + z*m7 + m10
    // z' = x*m2 + y*m5 + z*m8 + m11
    mat(0, 0) = m[0]; mat(0, 1) = m[3]; mat(0, 2) = m[6]; mat(0, 3) = m[9];
    mat(1, 0) = m[1]; mat(1, 1) = m[4]; mat(1, 2) = m[7]; mat(1, 3) = m[10];
    mat(2, 0) = m[2]; mat(2, 1) = m[5]; mat(2, 2) = m[8]; mat(2, 3) = m[11];
    mat(3, 0) = 0.0f; mat(3, 1) = 0.0f; mat(3, 2) = 0.0f; mat(3, 3) = 1.0f;
    return mat;
}

QString normalizeZipPath(QString p) {
    p.replace('\\', '/');
    while (p.startsWith('/')) {
        p.remove(0, 1);
    }
    return p;
}

QByteArray readZipEntry(zip_t* archive, const QString& targetPath) {
    const QString norm = normalizeZipPath(targetPath);
    zip_int64_t idx = zip_name_locate(archive, norm.toUtf8().constData(), ZIP_FL_NOCASE);
    if (idx < 0) {
        return {};
    }
    zip_stat_t st;
    if (zip_stat_index(archive, static_cast<zip_uint64_t>(idx), 0, &st) != 0) {
        return {};
    }
    zip_file_t* zf = zip_fopen_index(archive, static_cast<zip_uint64_t>(idx), 0);
    if (!zf) {
        return {};
    }
    QByteArray data;
    data.resize(static_cast<qsizetype>(st.size));
    zip_int64_t totalRead = 0;
    while (totalRead < static_cast<zip_int64_t>(st.size)) {
        const zip_int64_t n = zip_fread(zf, data.data() + totalRead,
                                        static_cast<zip_uint64_t>(st.size - totalRead));
        if (n <= 0) {
            break;
        }
        totalRead += n;
    }
    zip_fclose(zf);
    data.resize(static_cast<qsizetype>(totalRead));
    return data;
}

ThreeMfModelDoc parse3mfModelXml(const QByteArray& xmlBytes) {
    ThreeMfModelDoc doc;
    QXmlStreamReader xml(xmlBytes);

    int currentPaletteId = -1;
    ThreeMfObject currentObj;
    bool inObject = false;

    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (token == QXmlStreamReader::StartElement) {
            const QString name = xml.name().toString().toLower();
            const auto attrs = xml.attributes();

            if (name == "model") {
                const QString u = attrs.value("unit").toString().toLower();
                if (u == "millimeter" || u == "mm") doc.unit = QStringLiteral("mm");
                else if (u == "centimeter") doc.unit = QStringLiteral("cm");
                else if (u == "meter") doc.unit = QStringLiteral("m");
                else if (u == "inch") doc.unit = QStringLiteral("in");
                else if (u == "micron") doc.unit = QStringLiteral("µm");
                else if (!u.isEmpty()) doc.unit = u;
            } else if (name == "basematerials" || name == "colorgroup") {
                currentPaletteId = attrs.value("id").toInt();
                doc.palettes[currentPaletteId] = {};
            } else if (name == "base" && currentPaletteId >= 0) {
                doc.palettes[currentPaletteId].push_back(parseHexColor(attrs.value("displaycolor").toString()));
            } else if (name == "color" && currentPaletteId >= 0) {
                doc.palettes[currentPaletteId].push_back(parseHexColor(attrs.value("color").toString()));
            } else if (name == "object") {
                inObject = true;
                currentObj = ThreeMfObject{};
                currentObj.id = attrs.value("id").toInt();
                if (attrs.hasAttribute("pid")) {
                    currentObj.defaultPid = attrs.value("pid").toInt();
                }
                if (attrs.hasAttribute("pindex")) {
                    currentObj.defaultPindex = attrs.value("pindex").toInt();
                }
            } else if (inObject && name == "vertex") {
                currentObj.vertices.emplace_back(
                    attrs.value("x").toFloat(),
                    attrs.value("y").toFloat(),
                    attrs.value("z").toFloat());
            } else if (inObject && name == "triangle") {
                ThreeMfTriangle tri;
                tri.v1 = attrs.value("v1").toInt();
                tri.v2 = attrs.value("v2").toInt();
                tri.v3 = attrs.value("v3").toInt();
                if (attrs.hasAttribute("pid")) {
                    tri.pid = attrs.value("pid").toInt();
                }
                if (attrs.hasAttribute("p1")) {
                    tri.p1 = attrs.value("p1").toInt();
                }
                currentObj.triangles.push_back(tri);
            } else if (inObject && name == "component") {
                ThreeMfComponent comp;
                comp.objectId = attrs.value("objectid").toInt();
                comp.transform = parse3mfTransform(attrs.value("transform").toString());
                for (const auto& a : attrs) {
                    if (a.name().compare(QLatin1String("path"), Qt::CaseInsensitive) == 0) {
                        comp.externalPath = normalizeZipPath(a.value().toString());
                    }
                }
                currentObj.components.push_back(comp);
            } else if (name == "item") {
                ThreeMfComponent item;
                item.objectId = attrs.value("objectid").toInt();
                item.transform = parse3mfTransform(attrs.value("transform").toString());
                for (const auto& a : attrs) {
                    if (a.name().compare(QLatin1String("path"), Qt::CaseInsensitive) == 0) {
                        item.externalPath = normalizeZipPath(a.value().toString());
                    }
                }
                doc.buildItems.push_back(item);
            }
        } else if (token == QXmlStreamReader::EndElement) {
            const QString name = xml.name().toString().toLower();
            if (name == "basematerials" || name == "colorgroup") {
                currentPaletteId = -1;
            } else if (name == "object" && inObject) {
                doc.objects.insert(currentObj.id, std::move(currentObj));
                inObject = false;
            }
        }
    }
    return doc;
}

void emit3mfObject(zip_t* archive,
                   QHash<QString, ThreeMfModelDoc>& docCache,
                   const QString& docPath,
                   int objectId,
                   const QMatrix4x4& parentTransform,
                   MeshData& outMesh,
                   int depth) {
    if (depth > 16) {
        return;
    }
    if (!docCache.contains(docPath)) {
        const QByteArray xmlBytes = readZipEntry(archive, docPath);
        if (xmlBytes.isEmpty()) {
            return;
        }
        docCache.insert(docPath, parse3mfModelXml(xmlBytes));
    }
    const ThreeMfModelDoc& doc = docCache[docPath];
    auto it = doc.objects.constFind(objectId);
    if (it == doc.objects.constEnd()) {
        return;
    }
    const ThreeMfObject& obj = it.value();

    // Detect negative determinant (mirrored transform) to preserve outward winding
    const bool flipWinding = parentTransform.determinant() < 0.0f;

    if (!obj.triangles.empty() && !obj.vertices.empty()) {
        const size_t vCount = obj.vertices.size();
        for (const ThreeMfTriangle& tri : obj.triangles) {
            if (tri.v1 < 0 || tri.v2 < 0 || tri.v3 < 0 ||
                static_cast<size_t>(tri.v1) >= vCount ||
                static_cast<size_t>(tri.v2) >= vCount ||
                static_cast<size_t>(tri.v3) >= vCount) {
                continue;
            }
            QVector3D a = parentTransform.map(obj.vertices[static_cast<size_t>(tri.v1)]);
            QVector3D b = parentTransform.map(obj.vertices[static_cast<size_t>(tri.v2)]);
            QVector3D c = parentTransform.map(obj.vertices[static_cast<size_t>(tri.v3)]);
            if (flipWinding) {
                std::swap(b, c);
            }
            const QVector3D n = computeNormal(a, b, c);

            ThreeMfColor color;
            const int pid = (tri.pid >= 0) ? tri.pid : obj.defaultPid;
            const int pIdx = (tri.p1 >= 0) ? tri.p1 : obj.defaultPindex;
            if (pid >= 0 && pIdx >= 0 && doc.palettes.contains(pid)) {
                const auto& pal = doc.palettes[pid];
                if (static_cast<size_t>(pIdx) < pal.size()) {
                    color = pal[static_cast<size_t>(pIdx)];
                }
            }

            outMesh.vertices.push_back({a.x(), a.y(), a.z(), n.x(), n.y(), n.z(), color.r, color.g, color.b});
            outMesh.vertices.push_back({b.x(), b.y(), b.z(), n.x(), n.y(), n.z(), color.r, color.g, color.b});
            outMesh.vertices.push_back({c.x(), c.y(), c.z(), n.x(), n.y(), n.z(), color.r, color.g, color.b});
        }
    }

    for (const ThreeMfComponent& comp : obj.components) {
        const QString nextPath = comp.externalPath.isEmpty() ? docPath : comp.externalPath;
        const QMatrix4x4 nextTransform = parentTransform * comp.transform;
        emit3mfObject(archive, docCache, nextPath, comp.objectId, nextTransform, outMesh, depth + 1);
    }
}

MeshData load3mfFile(const QString& filePath) {
    MeshData mesh;
    mesh.formatName = QStringLiteral("3MF");

    int err = 0;
    zip_t* archive = zip_open(filePath.toUtf8().constData(), ZIP_RDONLY, &err);
    if (!archive) {
        mesh.errorMessage = QStringLiteral("无法解压 3MF 文件（ZIP 错误码 %1）").arg(err);
        return mesh;
    }

    // Locate main 3dmodel path via _rels/.rels or fallback search
    QString mainModelPath;
    const QByteArray relsBytes = readZipEntry(archive, QStringLiteral("_rels/.rels"));
    if (!relsBytes.isEmpty()) {
        QXmlStreamReader relXml(relsBytes);
        while (!relXml.atEnd()) {
            if (relXml.readNext() == QXmlStreamReader::StartElement &&
                relXml.name().compare(QLatin1String("Relationship"), Qt::CaseInsensitive) == 0) {
                const QString type = relXml.attributes().value("Type").toString();
                if (type.contains(QLatin1String("3dmodel"), Qt::CaseInsensitive)) {
                    mainModelPath = normalizeZipPath(relXml.attributes().value("Target").toString());
                    break;
                }
            }
        }
    }

    if (mainModelPath.isEmpty()) {
        if (zip_name_locate(archive, "3D/3dmodel.model", ZIP_FL_NOCASE) >= 0) {
            mainModelPath = QStringLiteral("3D/3dmodel.model");
        } else {
            const zip_int64_t count = zip_get_num_entries(archive, 0);
            for (zip_int64_t i = 0; i < count; ++i) {
                const char* entryName = zip_get_name(archive, static_cast<zip_uint64_t>(i), 0);
                if (entryName && QString::fromUtf8(entryName).endsWith(QLatin1String(".model"), Qt::CaseInsensitive)) {
                    mainModelPath = normalizeZipPath(QString::fromUtf8(entryName));
                    break;
                }
            }
        }
    }

    if (mainModelPath.isEmpty()) {
        zip_close(archive);
        mesh.errorMessage = QStringLiteral("3MF 文件中未找到 3D 模型定义 (.model)");
        return mesh;
    }

    const QByteArray mainXml = readZipEntry(archive, mainModelPath);
    if (mainXml.isEmpty()) {
        zip_close(archive);
        mesh.errorMessage = QStringLiteral("无法读取 3MF 模型文件: %1").arg(mainModelPath);
        return mesh;
    }

    QHash<QString, ThreeMfModelDoc> docCache;
    docCache.insert(mainModelPath, parse3mfModelXml(mainXml));
    const ThreeMfModelDoc& mainDoc = docCache[mainModelPath];
    mesh.unit = mainDoc.unit;

    if (!mainDoc.buildItems.empty()) {
        mesh.objectCount = static_cast<int>(mainDoc.buildItems.size());
        for (const ThreeMfComponent& item : mainDoc.buildItems) {
            const QString targetPath = item.externalPath.isEmpty() ? mainModelPath : item.externalPath;
            emit3mfObject(archive, docCache, targetPath, item.objectId, item.transform, mesh, 0);
        }
    } else {
        // Fallback: emit all mesh objects directly
        mesh.objectCount = mainDoc.objects.size();
        QMatrix4x4 identity;
        identity.setToIdentity();
        for (auto it = mainDoc.objects.constBegin(); it != mainDoc.objects.constEnd(); ++it) {
            emit3mfObject(archive, docCache, mainModelPath, it.key(), identity, mesh, 0);
        }
    }

    zip_close(archive);

    if (mesh.vertices.empty()) {
        mesh.errorMessage = QStringLiteral("3MF 文件中未找到可渲染的三角形网格");
        return mesh;
    }

    finalizeMeshBounds(mesh);
    return mesh;
}

} // namespace

MeshData loadMeshFile(const QString& filePath) {
    const QString ext = QFileInfo(filePath).suffix().toLower();
    if (ext == "3mf") {
        return load3mfFile(filePath);
    }
    return loadStlFile(filePath);
}

} // namespace pv
