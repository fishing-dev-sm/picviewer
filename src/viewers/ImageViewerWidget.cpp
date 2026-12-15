#include "viewers/ImageViewerWidget.h"
#include "core/ImageLoader.h"

#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QTransform>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace pv {

ImageViewerWidget::ImageViewerWidget(QWidget* parent)
    : QWidget(parent) {
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
}

ImageViewerWidget::~ImageViewerWidget() {
    clear();
}

void ImageViewerWidget::clear() {
    if (m_movie) {
        m_movie->stop();
        m_movie.reset();
    }
    m_svgRenderer.reset();
    m_image = QImage();
    m_filePath.clear();
    m_formatName.clear();
    m_originalSize = QSize();
    m_rotation = 0;
    m_zoom = 1.0;
    m_panOffset = QPointF(0, 0);
    m_fitOnResize = true;
    update();
}

bool ImageViewerWidget::loadFile(const QString& filePath, FileKind kind, QString* errorOut) {
    clear();
    m_filePath = filePath;
    m_kind = kind;

    if (kind == FileKind::AnimatedImage) {
        auto movie = std::make_unique<QMovie>(filePath);
        if (!movie->isValid()) {
            // Fallback to static image loading
            m_kind = FileKind::Image;
        } else {
            movie->setCacheMode(QMovie::CacheAll);
            connect(movie.get(), &QMovie::frameChanged, this, [this]() {
                update();
            });
            movie->start();
            m_image = movie->currentImage();
            m_originalSize = m_image.size();
            m_formatName = QString::fromLatin1(movie->format()).toUpper();
            if (m_formatName.isEmpty()) m_formatName = QStringLiteral("GIF");
            m_movie = std::move(movie);
            m_fitOnResize = true;
            zoomFit();
            emit playbackStateChanged(true);
            emit statusInfoChanged(infoSummary());
            return true;
        }
    }

    if (m_kind == FileKind::Svg) {
        auto renderer = std::make_unique<QSvgRenderer>(filePath);
        if (!renderer->isValid()) {
            if (errorOut) *errorOut = QStringLiteral("无法解析 SVG 文件");
            return false;
        }
        LoadedImage loaded = loadSvgFile(filePath, 1800);
        if (!loaded.isValid()) {
            if (errorOut) *errorOut = loaded.errorMessage;
            return false;
        }
        m_svgRenderer = std::move(renderer);
        m_image = loaded.image;
        m_originalSize = loaded.originalSize;
        m_formatName = QStringLiteral("SVG");
        m_fitOnResize = true;
        zoomFit();
        emit statusInfoChanged(infoSummary());
        return true;
    }

    LoadedImage loaded = loadImageFile(filePath);
    if (!loaded.isValid()) {
        if (errorOut) *errorOut = loaded.errorMessage;
        return false;
    }
    m_image = loaded.image;
    m_originalSize = loaded.originalSize;
    m_formatName = loaded.formatName;
    m_fitOnResize = true;
    zoomFit();
    emit statusInfoChanged(infoSummary());
    return true;
}

QImage ImageViewerWidget::currentRawImage() const {
    if (m_movie) {
        QImage frame = m_movie->currentImage();
        if (!frame.isNull()) {
            return frame.format() == QImage::Format_ARGB32_Premultiplied
                ? frame
                : frame.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        }
    }
    return m_image;
}

QImage ImageViewerWidget::transformedImage() const {
    QImage raw = currentRawImage();
    if (raw.isNull() || m_rotation == 0) {
        return raw;
    }
    QTransform tr;
    tr.rotate(m_rotation);
    return raw.transformed(tr, Qt::SmoothTransformation);
}

QImage ImageViewerWidget::captureForAnnotation() const {
    return transformedImage();
}

void ImageViewerWidget::zoomIn() {
    m_zoom = std::clamp(m_zoom * 1.2, 0.05, 20.0);
    m_fitOnResize = false;
    clampOffset();
    update();
    emit zoomChanged(m_zoom);
}

void ImageViewerWidget::zoomOut() {
    m_zoom = std::clamp(m_zoom / 1.2, 0.05, 20.0);
    m_fitOnResize = false;
    clampOffset();
    update();
    emit zoomChanged(m_zoom);
}

void ImageViewerWidget::zoomActual() {
    m_zoom = 1.0;
    m_panOffset = QPointF(0, 0);
    m_fitOnResize = false;
    update();
    emit zoomChanged(m_zoom);
}

void ImageViewerWidget::zoomFit() {
    const QImage img = transformedImage();
    if (img.isNull() || width() <= 20 || height() <= 20) {
        m_zoom = 1.0;
        m_panOffset = QPointF(0, 0);
        return;
    }
    const qreal margin = 28.0;
    const qreal availW = std::max(40.0, static_cast<qreal>(width()) - margin * 2.0);
    const qreal availH = std::max(40.0, static_cast<qreal>(height()) - margin * 2.0);
    const qreal sx = availW / static_cast<qreal>(img.width());
    const qreal sy = availH / static_cast<qreal>(img.height());
    m_zoom = std::clamp(std::min(sx, sy), 0.05, 1.0);
    if (m_kind == FileKind::Svg && std::min(sx, sy) > 1.0) {
        m_zoom = std::min(sx, sy);
    }
    m_panOffset = QPointF(0, 0);
    m_fitOnResize = true;
    update();
    emit zoomChanged(m_zoom);
}

void ImageViewerWidget::rotateClockwise() {
    m_rotation = (m_rotation + 90) % 360;
    zoomFit();
    emit statusInfoChanged(infoSummary());
}

void ImageViewerWidget::rotateCounterClockwise() {
    m_rotation = (m_rotation + 270) % 360;
    zoomFit();
    emit statusInfoChanged(infoSummary());
}

bool ImageViewerWidget::isPlaying() const {
    return m_movie && m_movie->state() == QMovie::Running;
}

void ImageViewerWidget::togglePlayPause() {
    if (!m_movie) return;
    if (m_movie->state() == QMovie::Running) {
        m_movie->setPaused(true);
        emit playbackStateChanged(false);
    } else {
        m_movie->setPaused(false);
        emit playbackStateChanged(true);
    }
    emit statusInfoChanged(infoSummary());
}

void ImageViewerWidget::stepNextFrame() {
    if (!m_movie) return;
    m_movie->setPaused(true);
    m_movie->jumpToNextFrame();
    update();
    emit playbackStateChanged(false);
    emit statusInfoChanged(infoSummary());
}

void ImageViewerWidget::setDarkTheme(bool dark) {
    m_darkTheme = dark;
    update();
}

QString ImageViewerWidget::infoSummary() const {
    if (m_originalSize.isEmpty()) {
        return {};
    }
    QString info = QStringLiteral("%1  ·  %2 × %3")
        .arg(m_formatName)
        .arg(m_originalSize.width())
        .arg(m_originalSize.height());
    if (m_movie && m_movie->frameCount() > 0) {
        info += QStringLiteral("  ·  帧 %1/%2 (%3)")
            .arg(m_movie->currentFrameNumber() + 1)
            .arg(m_movie->frameCount())
            .arg(isPlaying() ? QStringLiteral("播放中") : QStringLiteral("已暂停"));
    }
    if (m_rotation != 0) {
        info += QStringLiteral("  ·  %1°").arg(m_rotation);
    }
    return info;
}

QRectF ImageViewerWidget::imageRectInWidget() const {
    const QImage img = transformedImage();
    if (img.isNull()) return {};
    const qreal w = img.width() * m_zoom;
    const qreal h = img.height() * m_zoom;
    const qreal x = (width() - w) * 0.5 + m_panOffset.x();
    const qreal y = (height() - h) * 0.5 + m_panOffset.y();
    return QRectF(x, y, w, h);
}

void ImageViewerWidget::clampOffset() {
    const QImage img = transformedImage();
    if (img.isNull()) return;
    const qreal maxX = std::max(120.0, img.width() * m_zoom * 0.8);
    const qreal maxY = std::max(120.0, img.height() * m_zoom * 0.8);
    m_panOffset.setX(std::clamp(m_panOffset.x(), -maxX, maxX));
    m_panOffset.setY(std::clamp(m_panOffset.y(), -maxY, maxY));
}

void ImageViewerWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    p.fillRect(rect(), m_darkTheme ? QColor(24, 25, 29) : QColor(245, 247, 250));

    const QImage img = transformedImage();
    if (img.isNull()) {
        p.setPen(m_darkTheme ? QColor(156, 163, 175) : QColor(100, 116, 139));
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("无图像内容"));
        return;
    }

    const QRectF target = imageRectInWidget();

    // Subtle elevation frame
    p.setPen(Qt::NoPen);
    p.setBrush(m_darkTheme ? QColor(0, 0, 0, 80) : QColor(15, 23, 42, 18));
    p.drawRoundedRect(target.adjusted(-1, 2, 2, 4), 4, 4);

    // Checkerboard under transparent images
    if (img.hasAlphaChannel()) {
        p.save();
        p.setClipRect(target);
        const int cell = 12;
        const QColor c1 = m_darkTheme ? QColor(42, 45, 52) : QColor(255, 255, 255);
        const QColor c2 = m_darkTheme ? QColor(52, 56, 65) : QColor(232, 236, 242);
        const int x0 = static_cast<int>(std::floor(target.left()));
        const int y0 = static_cast<int>(std::floor(target.top()));
        const int x1 = static_cast<int>(std::ceil(target.right()));
        const int y1 = static_cast<int>(std::ceil(target.bottom()));
        for (int y = y0; y < y1; y += cell) {
            for (int x = x0; x < x1; x += cell) {
                const bool alt = (((x - x0) / cell) + ((y - y0) / cell)) % 2 == 0;
                p.fillRect(QRect(x, y, cell, cell), alt ? c1 : c2);
            }
        }
        p.restore();
    }

    // Vector-crisp SVG rendering when rotated 0°
    if (m_kind == FileKind::Svg && m_svgRenderer && m_rotation == 0) {
        m_svgRenderer->render(&p, target);
    } else {
        p.drawImage(target, img);
    }

    p.setPen(QPen(m_darkTheme ? QColor(63, 68, 81) : QColor(214, 221, 230), 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawRect(target);
}

void ImageViewerWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (m_fitOnResize) {
        zoomFit();
    }
}

void ImageViewerWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton || event->button() == Qt::MiddleButton) {
        m_isPanning = true;
        m_lastMousePos = event->position();
        setCursor(Qt::ClosedHandCursor);
    }
}

void ImageViewerWidget::mouseMoveEvent(QMouseEvent* event) {
    if (m_isPanning) {
        const QPointF pos = event->position();
        m_panOffset += (pos - m_lastMousePos);
        m_lastMousePos = pos;
        m_fitOnResize = false;
        clampOffset();
        update();
    }
}

void ImageViewerWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (m_isPanning && (event->button() == Qt::LeftButton || event->button() == Qt::MiddleButton)) {
        m_isPanning = false;
        setCursor(Qt::ArrowCursor);
    }
}

void ImageViewerWidget::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        if (std::abs(m_zoom - 1.0) < 0.02) {
            zoomFit();
        } else {
            zoomActual();
        }
    }
}

void ImageViewerWidget::wheelEvent(QWheelEvent* event) {
    const int delta = event->angleDelta().y();
    if (delta == 0) return;

    const QRectF beforeRect = imageRectInWidget();
    const QPointF mousePos = event->position();
    const QPointF rel((mousePos.x() - beforeRect.left()) / m_zoom,
                      (mousePos.y() - beforeRect.top()) / m_zoom);

    const qreal factor = delta > 0 ? 1.15 : (1.0 / 1.15);
    m_zoom = std::clamp(m_zoom * factor, 0.05, 20.0);
    m_fitOnResize = false;

    const QRectF afterRect = imageRectInWidget();
    const QPointF afterPt(afterRect.left() + rel.x() * m_zoom,
                          afterRect.top() + rel.y() * m_zoom);
    m_panOffset += (mousePos - afterPt);
    clampOffset();
    update();
    emit zoomChanged(m_zoom);
}

} // namespace pv
