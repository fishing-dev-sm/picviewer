#pragma once

#include "core/FileType.h"

#include <QImage>
#include <QMovie>
#include <QPointF>
#include <QSvgRenderer>
#include <QWidget>
#include <memory>

namespace pv {

class ImageViewerWidget : public QWidget {
    Q_OBJECT
public:
    explicit ImageViewerWidget(QWidget* parent = nullptr);
    ~ImageViewerWidget() override;

    bool loadFile(const QString& filePath, FileKind kind, QString* errorOut = nullptr);
    void clear();

    void zoomIn();
    void zoomOut();
    void zoomActual();
    void zoomFit();
    void rotateClockwise();
    void rotateCounterClockwise();

    bool isAnimated() const { return m_kind == FileKind::AnimatedImage && m_movie != nullptr; }
    bool isPlaying() const;
    void togglePlayPause();
    void stepNextFrame();

    void setDarkTheme(bool dark);

    QImage captureForAnnotation() const;
    QString infoSummary() const;
    qreal zoomFactor() const { return m_zoom; }

signals:
    void zoomChanged(qreal zoom);
    void playbackStateChanged(bool playing);
    void statusInfoChanged(const QString& info);
    void requestAnnotate();

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    QImage currentRawImage() const;
    QImage transformedImage() const;
    QRectF imageRectInWidget() const;
    void clampOffset();

    FileKind m_kind = FileKind::Image;
    QString m_filePath;
    QString m_formatName;
    QSize m_originalSize;
    QImage m_image;
    std::unique_ptr<QMovie> m_movie;
    std::unique_ptr<QSvgRenderer> m_svgRenderer;

    int m_rotation = 0; // 0, 90, 180, 270
    qreal m_zoom = 1.0;
    QPointF m_panOffset{0, 0};
    bool m_fitOnResize = true;
    bool m_isPanning = false;
    QPointF m_lastMousePos;
    bool m_darkTheme = false;
};

} // namespace pv
