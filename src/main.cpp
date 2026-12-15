#include "ui/MainWindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QFileInfo>
#include <QSurfaceFormat>
#include <QUrl>

int main(int argc, char* argv[]) {
    // Request OpenGL 3.3 Core for crisp, fast 3D STL/3MF rendering
    QSurfaceFormat glFmt;
    glFmt.setRenderableType(QSurfaceFormat::OpenGL);
    glFmt.setProfile(QSurfaceFormat::CoreProfile);
    glFmt.setVersion(3, 3);
    glFmt.setDepthBufferSize(24);
    glFmt.setSamples(4);
    QSurfaceFormat::setDefaultFormat(glFmt);

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("picviewer"));
    app.setApplicationDisplayName(QStringLiteral("picviewer"));
    app.setApplicationVersion(QStringLiteral("1.0.0"));
    app.setDesktopFileName(QStringLiteral("picviewer"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("极简原生多格式查看器（图片 / STL / 3MF / PDF / Markdown / 文本 / 标注 / 白板）"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("file"), QStringLiteral("要打开的文件路径（留空则进入白板画图）"));
    parser.process(app);

    pv::MainWindow win;
    win.show();

    const QStringList args = parser.positionalArguments();
    if (!args.isEmpty()) {
        QString target = args.first();
        if (target.startsWith(QLatin1String("file://"))) {
            target = QUrl(target).toLocalFile();
        }
        win.openFile(QFileInfo(target).absoluteFilePath());
    }

    return app.exec();
}
