#include "core/FileType.h"

#include <QCollator>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QSet>
#include <algorithm>

namespace pv {

namespace {

const QSet<QString>& imageExtensions() {
    static const QSet<QString> exts = {
        "png", "jpg", "jpeg", "jpe", "webp", "bmp", "tif", "tiff",
        "ico", "tga", "avif", "icns", "ppm", "pgm", "pbm", "xbm", "xpm", "wbmp"
    };
    return exts;
}

const QSet<QString>& svgExtensions() {
    static const QSet<QString> exts = {"svg", "svgz"};
    return exts;
}

const QSet<QString>& model3dExtensions() {
    static const QSet<QString> exts = {"stl", "3mf"};
    return exts;
}

const QSet<QString>& markdownExtensions() {
    static const QSet<QString> exts = {"md", "markdown", "mdown", "mkd", "mkdn"};
    return exts;
}

const QSet<QString>& textExtensions() {
    static const QSet<QString> exts = {
        "txt", "text", "log", "json", "jsonl", "yaml", "yml", "toml",
        "ini", "cfg", "conf", "xml", "csv", "tsv", "env", "gitignore",
        "c", "h", "cc", "cpp", "cxx", "hpp", "hh", "rs", "py", "js",
        "jsx", "ts", "tsx", "go", "java", "kt", "sh", "bash", "zsh",
        "fish", "css", "scss", "html", "htm", "sql", "cmake", "lua",
        "diff", "patch", "rst", "tex", "org"
    };
    return exts;
}

bool looksLikeBinary(const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray sample = file.read(4096);
    if (sample.isEmpty()) {
        return false;
    }
    int suspicious = 0;
    for (unsigned char c : sample) {
        if (c == 0) {
            return true;
        }
        if (c < 0x09 || (c > 0x0D && c < 0x20)) {
            ++suspicious;
        }
    }
    return suspicious > sample.size() / 10;
}

} // namespace

FileKind detectFileKind(const QString& filePath) {
    if (filePath.isEmpty()) {
        return FileKind::Whiteboard;
    }

    const QFileInfo fi(filePath);
    const QString ext = fi.suffix().toLower();

    if (ext == "gif") {
        QImageReader reader(filePath);
        if (reader.supportsAnimation() && reader.imageCount() > 1) {
            return FileKind::AnimatedImage;
        }
        return FileKind::Image;
    }

    if (ext == "webp") {
        QImageReader reader(filePath);
        if (reader.supportsAnimation() && reader.imageCount() > 1) {
            return FileKind::AnimatedImage;
        }
        return FileKind::Image;
    }

    if (svgExtensions().contains(ext)) {
        return FileKind::Svg;
    }

    if (imageExtensions().contains(ext)) {
        return FileKind::Image;
    }

    if (model3dExtensions().contains(ext)) {
        return FileKind::Model3D;
    }

    if (ext == "pdf") {
        return FileKind::Pdf;
    }

    if (markdownExtensions().contains(ext)) {
        return FileKind::Markdown;
    }

    if (textExtensions().contains(ext)) {
        return FileKind::Text;
    }

    // Fallback: check file magic bytes
    QFile file(filePath);
    if (file.open(QIODevice::ReadOnly)) {
        const QByteArray head = file.read(16);
        if (head.startsWith("%PDF-")) {
            return FileKind::Pdf;
        }
        if (head.startsWith("\x89PNG\r\n\x1a\n") ||
            head.startsWith("\xff\xd8\xff") ||
            head.startsWith("BM")) {
            return FileKind::Image;
        }
        if (head.startsWith("GIF87a") || head.startsWith("GIF89a")) {
            QImageReader reader(filePath);
            return (reader.supportsAnimation() && reader.imageCount() > 1)
                ? FileKind::AnimatedImage
                : FileKind::Image;
        }
        if (head.size() >= 12 && head.mid(4, 4) == "ftyp" &&
            (head.mid(8, 4) == "avif" || head.mid(8, 4) == "avis")) {
            return FileKind::Image;
        }
        const QByteArray trimmed = head.trimmed();
        if (trimmed.startsWith("<svg") || trimmed.startsWith("<?xml")) {
            const QByteArray more = head + file.read(256);
            if (more.contains("<svg")) {
                return FileKind::Svg;
            }
        }
    }

    if (!looksLikeBinary(filePath)) {
        return FileKind::Text;
    }

    // Last attempt: Qt image reader sniff
    QImageReader reader(filePath);
    if (reader.canRead()) {
        return FileKind::Image;
    }

    return FileKind::Text;
}

QString fileKindLabel(FileKind kind) {
    switch (kind) {
    case FileKind::Whiteboard:    return QStringLiteral("白板");
    case FileKind::Image:         return QStringLiteral("图片");
    case FileKind::AnimatedImage: return QStringLiteral("动图");
    case FileKind::Svg:           return QStringLiteral("SVG");
    case FileKind::Model3D:       return QStringLiteral("3D 模型");
    case FileKind::Pdf:           return QStringLiteral("PDF");
    case FileKind::Markdown:      return QStringLiteral("Markdown");
    case FileKind::Text:          return QStringLiteral("文本");
    }
    return QStringLiteral("文件");
}

bool isSupportedNavigableFile(const QString& filePath) {
    const QString ext = QFileInfo(filePath).suffix().toLower();
    return ext == "gif" ||
           imageExtensions().contains(ext) ||
           svgExtensions().contains(ext) ||
           model3dExtensions().contains(ext) ||
           ext == "pdf" ||
           markdownExtensions().contains(ext) ||
           textExtensions().contains(ext);
}

QStringList listSiblingFiles(const QString& filePath) {
    const QFileInfo fi(filePath);
    if (!fi.exists()) {
        return {};
    }
    const QDir dir = fi.absoluteDir();
    const QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::Readable, QDir::NoSort);

    QStringList files;
    files.reserve(entries.size());
    for (const QFileInfo& entry : entries) {
        if (isSupportedNavigableFile(entry.absoluteFilePath())) {
            files.append(entry.absoluteFilePath());
        }
    }

    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(files.begin(), files.end(), [&](const QString& a, const QString& b) {
        return collator.compare(QFileInfo(a).fileName(), QFileInfo(b).fileName()) < 0;
    });

    if (!files.contains(fi.absoluteFilePath())) {
        files.prepend(fi.absoluteFilePath());
    }
    return files;
}

QString openFileFilter() {
    return QStringLiteral(
        "所有支持的文件 (*.png *.jpg *.jpeg *.webp *.gif *.svg *.svgz *.bmp *.tif *.tiff *.ico *.tga *.avif *.stl *.3mf *.pdf *.md *.markdown *.txt *.log *.json *.yaml *.yml *.toml *.ini *.conf *.xml *.csv *.c *.h *.cpp *.hpp *.rs *.py *.js *.ts *.sh *.html *.css);;"
        "图片 (*.png *.jpg *.jpeg *.webp *.gif *.svg *.svgz *.bmp *.tif *.tiff *.ico *.tga *.avif);;"
        "3D 模型 (*.stl *.3mf);;"
        "PDF 文档 (*.pdf);;"
        "Markdown (*.md *.markdown *.mdown *.mkd);;"
        "文本与代码 (*.txt *.log *.json *.yaml *.yml *.toml *.ini *.conf *.xml *.csv *.c *.h *.cpp *.hpp *.rs *.py *.js *.ts *.sh);;"
        "所有文件 (*)"
    );
}

} // namespace pv
