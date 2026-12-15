#include "annotation/AnnotationCanvas.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QResizeEvent>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace pv {

AnnotationCanvas::AnnotationCanvas(QWidget* parent)
    : QWidget(parent) {
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent, false);

    m_textEdit = new QLineEdit(this);
    m_textEdit->hide();
    m_textEdit->setPlaceholderText(QStringLiteral("输入文字后按 Enter..."));
    m_textEdit->setMinimumWidth(180);
    m_textEdit->setStyleSheet(QStringLiteral(
        "QLineEdit {"
        "  background: rgba(255, 255, 255, 235);"
        "  color: #111827;"
        "  border: 2px solid #2563eb;"
        "  border-radius: 6px;"
        "  padding: 4px 8px;"
        "  font-size: 15px;"
        "}"));
    connect(m_textEdit, &QLineEdit::returnPressed, this, &AnnotationCanvas::commitTextInput);

    initWhiteboard();
}

void AnnotationCanvas::setBaseImage(const QImage& image, bool whiteboardMode) {
    cancelTextInput();
    cancelCrop();

    if (image.isNull()) {
        initWhiteboard();
        return;
    }

    m_baseImage = image.format() == QImage::Format_ARGB32_Premultiplied
        ? image
        : image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    m_items.clear();
    m_undoStack.clear();
    m_redoStack.clear();
    m_nextStepNumber = 1;
    m_whiteboard = whiteboardMode;
    m_modified = false;
    m_fitOnNextResize = true;

    pushSnapshot();
    rebuildCompositeCache();
    zoomFit();
    updateCursorForTool();
    emit stateChanged();
}

void AnnotationCanvas::initWhiteboard(int width, int height, const QColor& bg) {
    QImage blank(width, height, QImage::Format_ARGB32_Premultiplied);
    blank.fill(bg);
    setBaseImage(blank, true);
    setTool(AnnotationTool::Pen);
}

void AnnotationCanvas::pasteImage(const QImage& image) {
    if (image.isNull()) {
        return;
    }
    commitTextInput();
    cancelCrop();

    QImage clean = image.format() == QImage::Format_ARGB32_Premultiplied
        ? image
        : image.convertToFormat(QImage::Format_ARGB32_Premultiplied);

    // If blank unmodified whiteboard, adopt the pasted image size directly for a crisp screenshot workflow
    if (m_whiteboard && m_items.isEmpty() && !m_modified) {
        m_baseImage = clean;
        m_undoStack.clear();
        m_redoStack.clear();
        m_modified = true;
        pushSnapshot();
        rebuildCompositeCache();
        zoomFit();
        emit stateChanged();
        emit statusMessage(QStringLiteral("已粘贴剪贴板图片 (%1 × %2)").arg(clean.width()).arg(clean.height()));
        return;
    }

    // Otherwise paste centered onto current canvas (scaled to fit if larger)
    const QSizeF canvasSz = m_baseImage.size();
    QSizeF targetSz = clean.size();
    if (targetSz.width() > canvasSz.width() * 0.9 || targetSz.height() > canvasSz.height() * 0.9) {
        targetSz.scale(canvasSz * 0.9, Qt::KeepAspectRatio);
    }
    const QPointF topLeft((canvasSz.width() - targetSz.width()) * 0.5,
                          (canvasSz.height() - targetSz.height()) * 0.5);

    AnnotationItem item;
    item.type = AnnotationItemType::PastedImage;
    item.pastedImage = clean;
    item.pastedRect = QRectF(topLeft, targetSz);
    m_items.append(item);
    m_modified = true;
    pushSnapshot();
    rebuildCompositeCache();
    update();
    emit stateChanged();
    emit statusMessage(QStringLiteral("已贴入剪贴板图片"));
}

void AnnotationCanvas::clearAnnotations() {
    commitTextInput();
    cancelCrop();
    if (m_items.isEmpty()) {
        return;
    }
    m_items.clear();
    m_nextStepNumber = 1;
    m_modified = true;
    pushSnapshot();
    rebuildCompositeCache();
    update();
    emit stateChanged();
    emit statusMessage(QStringLiteral("已清空所有标注"));
}

void AnnotationCanvas::setTool(AnnotationTool tool) {
    commitTextInput();
    if (m_tool == AnnotationTool::Crop && tool != AnnotationTool::Crop) {
        cancelCrop();
    }
    m_tool = tool;
    updateCursorForTool();
    emit stateChanged();
}

void AnnotationCanvas::setColor(const QColor& color) {
    m_color = color;
    emit stateChanged();
}

void AnnotationCanvas::setStrokeWidth(qreal width) {
    m_strokeWidth = std::clamp(width, 1.0, 48.0);
    emit stateChanged();
}

void AnnotationCanvas::setDarkTheme(bool dark) {
    m_darkTheme = dark;
    update();
}

void AnnotationCanvas::undo() {
    commitTextInput();
    cancelCrop();
    if (m_undoStack.size() <= 1) {
        return;
    }
    m_redoStack.append(m_undoStack.takeLast());
    restoreSnapshot(m_undoStack.last());
    m_modified = (m_undoStack.size() > 1);
    emit stateChanged();
    emit statusMessage(QStringLiteral("已撤销"));
}

void AnnotationCanvas::redo() {
    commitTextInput();
    cancelCrop();
    if (m_redoStack.isEmpty()) {
        return;
    }
    const Snapshot snap = m_redoStack.takeLast();
    m_undoStack.append(snap);
    restoreSnapshot(snap);
    m_modified = true;
    emit stateChanged();
    emit statusMessage(QStringLiteral("已重做"));
}

void AnnotationCanvas::applyCrop() {
    if (!m_hasCropRect) {
        return;
    }
    const QRect cropPx = m_cropRect.normalized().toAlignedRect().intersected(m_baseImage.rect());
    if (cropPx.width() < 8 || cropPx.height() < 8) {
        cancelCrop();
        return;
    }

    // Bake current composite and crop cleanly so mosaic/text/vector items align pixel-perfectly
    const QImage full = renderComposite();
    m_baseImage = full.copy(cropPx);
    m_items.clear();
    m_hasCropRect = false;
    m_isDraggingCrop = false;
    m_cropRect = QRectF();
    m_modified = true;

    pushSnapshot();
    rebuildCompositeCache();
    zoomFit();
    emit stateChanged();
    emit statusMessage(QStringLiteral("已裁剪至 %1 × %2").arg(cropPx.width()).arg(cropPx.height()));
}

void AnnotationCanvas::cancelCrop() {
    if (!m_hasCropRect && !m_isDraggingCrop) {
        return;
    }
    m_hasCropRect = false;
    m_isDraggingCrop = false;
    m_cropRect = QRectF();
    update();
    emit stateChanged();
}

void AnnotationCanvas::zoomIn() {
    m_zoom = std::clamp(m_zoom * 1.2, 0.05, 16.0);
    m_fitOnNextResize = false;
    clampOffset();
    update();
    emit zoomChanged(m_zoom);
}

void AnnotationCanvas::zoomOut() {
    m_zoom = std::clamp(m_zoom / 1.2, 0.05, 16.0);
    m_fitOnNextResize = false;
    clampOffset();
    update();
    emit zoomChanged(m_zoom);
}

void AnnotationCanvas::zoomActual() {
    m_zoom = 1.0;
    m_panOffset = QPointF(0, 0);
    m_fitOnNextResize = false;
    update();
    emit zoomChanged(m_zoom);
}

void AnnotationCanvas::zoomFit() {
    if (m_baseImage.isNull() || width() <= 20 || height() <= 20) {
        m_zoom = 1.0;
        m_panOffset = QPointF(0, 0);
        return;
    }
    const qreal margin = 36.0;
    const qreal availW = std::max(40.0, static_cast<qreal>(width()) - margin * 2.0);
    const qreal availH = std::max(40.0, static_cast<qreal>(height()) - margin * 2.0);
    const qreal sx = availW / static_cast<qreal>(m_baseImage.width());
    const qreal sy = availH / static_cast<qreal>(m_baseImage.height());
    m_zoom = std::clamp(std::min(sx, sy), 0.05, 1.0);
    // For small icons/images, upscale gently up to 2x so annotation stays comfortable
    if (std::min(sx, sy) > 1.0 && (m_baseImage.width() < 400 && m_baseImage.height() < 400)) {
        m_zoom = std::min(std::min(sx, sy), 2.5);
    }
    m_panOffset = QPointF(0, 0);
    update();
    emit zoomChanged(m_zoom);
}

QImage AnnotationCanvas::renderComposite() const {
    if (m_baseImage.isNull()) {
        return {};
    }
    QImage out = m_baseImage.copy();
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing, true);
    for (const AnnotationItem& item : m_items) {
        if (item.type == AnnotationItemType::Mosaic) {
            // Paint mosaic using live pixels accumulated so far
            p.end();
            QImage snapshotSoFar = out.copy();
            p.begin(&out);
            p.setRenderHint(QPainter::Antialiasing, true);
            item.paint(p, snapshotSoFar);
        } else {
            item.paint(p, out);
        }
    }
    p.end();
    return out;
}

void AnnotationCanvas::addProgrammaticItem(const AnnotationItem& item) {
    m_items.append(item);
    if (item.type == AnnotationItemType::StepBadge) {
        m_nextStepNumber = std::max(m_nextStepNumber, item.stepNumber + 1);
    }
    m_modified = true;
    pushSnapshot();
    rebuildCompositeCache();
    update();
    emit stateChanged();
}

void AnnotationCanvas::pushSnapshot() {
    m_undoStack.append(Snapshot{m_baseImage, m_items, m_nextStepNumber});
    if (m_undoStack.size() > 80) {
        m_undoStack.removeFirst();
    }
    m_redoStack.clear();
}

void AnnotationCanvas::restoreSnapshot(const Snapshot& snap) {
    m_baseImage = snap.baseImage;
    m_items = snap.items;
    m_nextStepNumber = snap.nextStepNumber;
    rebuildCompositeCache();
    update();
}

void AnnotationCanvas::rebuildCompositeCache() {
    m_compositeCache = renderComposite();
}

void AnnotationCanvas::updateCursorForTool() {
    if (m_spacePressed || m_tool == AnnotationTool::Pan) {
        setCursor(m_isPanning ? Qt::ClosedHandCursor : Qt::OpenHandCursor);
    } else if (m_tool == AnnotationTool::Text) {
        setCursor(Qt::IBeamCursor);
    } else {
        setCursor(Qt::CrossCursor);
    }
}

void AnnotationCanvas::beginTextInput(const QPointF& imagePos) {
    commitTextInput();
    m_textAnchorImage = imagePos;
    const QPointF wp = imageToWidget(imagePos);
    m_textEdit->clear();
    m_textEdit->move(std::clamp(static_cast<int>(wp.x()), 8, std::max(8, width() - 200)),
                     std::clamp(static_cast<int>(wp.y()), 8, std::max(8, height() - 40)));
    m_textEdit->show();
    m_textEdit->setFocus();
}

void AnnotationCanvas::commitTextInput() {
    if (!m_textEdit || !m_textEdit->isVisible()) {
        return;
    }
    const QString text = m_textEdit->text().trimmed();
    m_textEdit->hide();
    m_textEdit->clear();
    setFocus();

    if (!text.isEmpty()) {
        AnnotationItem item;
        item.type = AnnotationItemType::Text;
        item.color = m_color;
        item.strokeWidth = m_strokeWidth;
        item.start = m_textAnchorImage;
        item.text = text;
        item.fontSize = static_cast<int>(std::clamp(16.0 + m_strokeWidth * 2.4, 16.0, 64.0));
        m_items.append(item);
        m_modified = true;
        pushSnapshot();
        rebuildCompositeCache();
        update();
        emit stateChanged();
    }
}

void AnnotationCanvas::cancelTextInput() {
    if (!m_textEdit || !m_textEdit->isVisible()) {
        return;
    }
    m_textEdit->hide();
    m_textEdit->clear();
    setFocus();
}

void AnnotationCanvas::eraseAt(const QPointF& imagePos) {
    const qreal tol = std::max(10.0 / m_zoom, 8.0);
    for (int i = m_items.size() - 1; i >= 0; --i) {
        if (m_items[i].hitTest(imagePos, tol)) {
            m_items.removeAt(i);
            m_erasedDuringDrag = true;
            m_modified = true;
            rebuildCompositeCache();
            update();
            break;
        }
    }
}

QRectF AnnotationCanvas::imageRectInWidget() const {
    const qreal w = m_baseImage.width() * m_zoom;
    const qreal h = m_baseImage.height() * m_zoom;
    const qreal x = (width() - w) * 0.5 + m_panOffset.x();
    const qreal y = (height() - h) * 0.5 + m_panOffset.y();
    return QRectF(x, y, w, h);
}

QPointF AnnotationCanvas::widgetToImage(const QPointF& widgetPt) const {
    const QRectF r = imageRectInWidget();
    return QPointF((widgetPt.x() - r.left()) / m_zoom,
                   (widgetPt.y() - r.top()) / m_zoom);
}

QPointF AnnotationCanvas::imageToWidget(const QPointF& imagePt) const {
    const QRectF r = imageRectInWidget();
    return QPointF(r.left() + imagePt.x() * m_zoom,
                   r.top() + imagePt.y() * m_zoom);
}

void AnnotationCanvas::clampOffset() {
    const qreal maxPanX = std::max(120.0, m_baseImage.width() * m_zoom * 0.8);
    const qreal maxPanY = std::max(120.0, m_baseImage.height() * m_zoom * 0.8);
    m_panOffset.setX(std::clamp(m_panOffset.x(), -maxPanX, maxPanX));
    m_panOffset.setY(std::clamp(m_panOffset.y(), -maxPanY, maxPanY));
}

void AnnotationCanvas::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    // Subtle minimalist canvas backdrop
    p.fillRect(rect(), m_darkTheme ? QColor(24, 25, 29) : QColor(241, 245, 249));

    if (m_compositeCache.isNull()) {
        return;
    }

    const QRectF target = imageRectInWidget();

    // Soft paper drop-shadow frame
    p.save();
    p.setPen(Qt::NoPen);
    p.setBrush(m_darkTheme ? QColor(0, 0, 0, 90) : QColor(15, 23, 42, 22));
    p.drawRoundedRect(target.adjusted(-1, 3, 2, 5), 4, 4);
    p.restore();

    // Checkerboard under transparent areas
    if (m_baseImage.hasAlphaChannel() && !m_whiteboard) {
        p.save();
        p.setClipRect(target);
        const int cell = 12;
        const QColor c1 = m_darkTheme ? QColor(42, 45, 52) : QColor(255, 255, 255);
        const QColor c2 = m_darkTheme ? QColor(52, 56, 65) : QColor(226, 232, 240);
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

    // Draw cached composite
    p.drawImage(target, m_compositeCache);

    // Draw active in-progress stroke live in image space
    if (m_isDrawing) {
        p.save();
        p.setClipRect(target);
        p.translate(target.topLeft());
        p.scale(m_zoom, m_zoom);
        m_activeItem.paint(p, m_compositeCache);
        p.restore();
    }

    // Crisp hairline border around canvas
    p.setPen(QPen(m_darkTheme ? QColor(63, 68, 81) : QColor(203, 213, 225), 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawRect(target);

    // Crop overlay
    if (m_hasCropRect || m_isDraggingCrop) {
        const QRectF normImg = m_cropRect.normalized().intersected(QRectF(m_baseImage.rect()));
        const QRectF cropWidget(imageToWidget(normImg.topLeft()), imageToWidget(normImg.bottomRight()));

        QPainterPath overlay;
        overlay.addRect(target);
        overlay.addRect(cropWidget);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(15, 23, 42, 130));
        p.drawPath(overlay);

        p.setPen(QPen(QColor(37, 99, 235), 2.0, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRect(cropWidget);

        // Size pill badge
        const QString dim = QStringLiteral("%1 × %2  (Enter 确认裁剪 / Esc 取消)")
            .arg(static_cast<int>(std::round(normImg.width())))
            .arg(static_cast<int>(std::round(normImg.height())));
        QFont f = font();
        f.setPointSize(9);
        p.setFont(f);
        const QRectF badge(cropWidget.left(), std::max(8.0, cropWidget.top() - 28.0),
                           p.fontMetrics().horizontalAdvance(dim) + 18, 22);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(15, 23, 42, 210));
        p.drawRoundedRect(badge, 4, 4);
        p.setPen(Qt::white);
        p.drawText(badge, Qt::AlignCenter, dim);
    }
}

void AnnotationCanvas::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (m_fitOnNextResize) {
        zoomFit();
    }
}

void AnnotationCanvas::mousePressEvent(QMouseEvent* event) {
    if (m_textEdit->isVisible()) {
        commitTextInput();
    }

    const QPointF pos = event->position();
    m_lastMousePos = pos;

    if (event->button() == Qt::MiddleButton ||
        (event->button() == Qt::LeftButton && (m_spacePressed || m_tool == AnnotationTool::Pan))) {
        m_isPanning = true;
        updateCursorForTool();
        return;
    }

    if (event->button() != Qt::LeftButton) {
        return;
    }

    const QPointF imgPt = widgetToImage(pos);

    if (m_tool == AnnotationTool::Text) {
        beginTextInput(imgPt);
        return;
    }

    if (m_tool == AnnotationTool::StepBadge) {
        AnnotationItem item;
        item.type = AnnotationItemType::StepBadge;
        item.color = m_color;
        item.strokeWidth = m_strokeWidth;
        item.start = imgPt;
        item.stepNumber = m_nextStepNumber++;
        m_items.append(item);
        m_modified = true;
        pushSnapshot();
        rebuildCompositeCache();
        update();
        emit stateChanged();
        return;
    }

    if (m_tool == AnnotationTool::Eraser) {
        m_erasedDuringDrag = false;
        eraseAt(imgPt);
        return;
    }

    if (m_tool == AnnotationTool::Crop) {
        m_isDraggingCrop = true;
        m_hasCropRect = false;
        m_cropRect = QRectF(imgPt, imgPt);
        update();
        return;
    }

    m_isDrawing = true;
    m_activeItem = AnnotationItem{};
    m_activeItem.color = m_color;
    m_activeItem.strokeWidth = m_strokeWidth;
    m_activeItem.start = imgPt;
    m_activeItem.end = imgPt;
    m_activeItem.mosaicBlock = std::clamp(static_cast<int>(m_strokeWidth * 3.0), 8, 40);

    switch (m_tool) {
    case AnnotationTool::Pen:
        m_activeItem.type = AnnotationItemType::Pen;
        m_activeItem.points.append(imgPt);
        break;
    case AnnotationTool::Highlighter:
        m_activeItem.type = AnnotationItemType::Highlighter;
        m_activeItem.points.append(imgPt);
        break;
    case AnnotationTool::Line:
        m_activeItem.type = AnnotationItemType::Line;
        break;
    case AnnotationTool::Arrow:
        m_activeItem.type = AnnotationItemType::Arrow;
        break;
    case AnnotationTool::Rect:
        m_activeItem.type = AnnotationItemType::Rect;
        break;
    case AnnotationTool::Ellipse:
        m_activeItem.type = AnnotationItemType::Ellipse;
        break;
    case AnnotationTool::Mosaic:
        m_activeItem.type = AnnotationItemType::Mosaic;
        break;
    default:
        m_isDrawing = false;
        break;
    }
    update();
}

void AnnotationCanvas::mouseMoveEvent(QMouseEvent* event) {
    const QPointF pos = event->position();

    if (m_isPanning) {
        m_panOffset += (pos - m_lastMousePos);
        m_lastMousePos = pos;
        m_fitOnNextResize = false;
        clampOffset();
        update();
        return;
    }

    const QPointF imgPt = widgetToImage(pos);

    if (m_tool == AnnotationTool::Eraser && (event->buttons() & Qt::LeftButton)) {
        eraseAt(imgPt);
        return;
    }

    if (m_isDraggingCrop) {
        m_cropRect.setBottomRight(imgPt);
        update();
        return;
    }

    if (!m_isDrawing) {
        return;
    }

    if (m_activeItem.type == AnnotationItemType::Pen ||
        m_activeItem.type == AnnotationItemType::Highlighter) {
        if (m_activeItem.points.isEmpty() ||
            std::hypot(imgPt.x() - m_activeItem.points.last().x(),
                       imgPt.y() - m_activeItem.points.last().y()) >= 1.5) {
            m_activeItem.points.append(imgPt);
        }
    } else {
        QPointF endPt = imgPt;
        if (event->modifiers() & Qt::ShiftModifier) {
            const QPointF d = endPt - m_activeItem.start;
            if (m_activeItem.type == AnnotationItemType::Line ||
                m_activeItem.type == AnnotationItemType::Arrow) {
                const qreal angle = std::atan2(d.y(), d.x());
                const qreal snapped = std::round(angle / (M_PI / 4.0)) * (M_PI / 4.0);
                const qreal len = std::hypot(d.x(), d.y());
                endPt = m_activeItem.start + QPointF(std::cos(snapped) * len, std::sin(snapped) * len);
            } else {
                const qreal side = std::max(std::abs(d.x()), std::abs(d.y()));
                endPt = m_activeItem.start + QPointF(std::copysign(side, d.x()), std::copysign(side, d.y()));
            }
        }
        m_activeItem.end = endPt;
    }
    update();
}

void AnnotationCanvas::mouseReleaseEvent(QMouseEvent* event) {
    if (m_isPanning && (event->button() == Qt::MiddleButton || event->button() == Qt::LeftButton)) {
        m_isPanning = false;
        updateCursorForTool();
        return;
    }

    if (m_tool == AnnotationTool::Eraser && m_erasedDuringDrag) {
        m_erasedDuringDrag = false;
        pushSnapshot();
        emit stateChanged();
        return;
    }

    if (m_isDraggingCrop) {
        m_isDraggingCrop = false;
        const QRectF norm = m_cropRect.normalized().intersected(QRectF(m_baseImage.rect()));
        if (norm.width() >= 8 && norm.height() >= 8) {
            m_cropRect = norm;
            m_hasCropRect = true;
            emit statusMessage(QStringLiteral("按 Enter 或双击确认裁剪，按 Esc 取消"));
        } else {
            m_hasCropRect = false;
        }
        update();
        emit stateChanged();
        return;
    }

    if (m_isDrawing && event->button() == Qt::LeftButton) {
        m_isDrawing = false;
        bool valid = true;
        if (m_activeItem.type != AnnotationItemType::Pen &&
            m_activeItem.type != AnnotationItemType::Highlighter) {
            const QPointF d = m_activeItem.end - m_activeItem.start;
            valid = std::hypot(d.x(), d.y()) >= 3.0;
        }
        if (valid) {
            m_items.append(m_activeItem);
            m_modified = true;
            pushSnapshot();
            rebuildCompositeCache();
            emit stateChanged();
        }
        update();
    }
}

void AnnotationCanvas::mouseDoubleClickEvent(QMouseEvent* event) {
    if (m_hasCropRect && event->button() == Qt::LeftButton) {
        applyCrop();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void AnnotationCanvas::wheelEvent(QWheelEvent* event) {
    const QPoint numDegrees = event->angleDelta();
    if (numDegrees.y() == 0) {
        return;
    }

    const QPointF mousePos = event->position();
    const QPointF beforeImg = widgetToImage(mousePos);

    const qreal factor = numDegrees.y() > 0 ? 1.15 : (1.0 / 1.15);
    m_zoom = std::clamp(m_zoom * factor, 0.05, 16.0);
    m_fitOnNextResize = false;

    const QPointF afterWidget = imageToWidget(beforeImg);
    m_panOffset += (mousePos - afterWidget);
    clampOffset();
    update();
    emit zoomChanged(m_zoom);
}

void AnnotationCanvas::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Space && !event->isAutoRepeat()) {
        m_spacePressed = true;
        updateCursorForTool();
        return;
    }
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        if (m_hasCropRect) {
            applyCrop();
            return;
        }
    }
    if (event->key() == Qt::Key_Escape) {
        if (m_textEdit->isVisible()) {
            cancelTextInput();
            return;
        }
        if (m_hasCropRect) {
            cancelCrop();
            return;
        }
    }
    QWidget::keyPressEvent(event);
}

void AnnotationCanvas::keyReleaseEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Space && !event->isAutoRepeat()) {
        m_spacePressed = false;
        updateCursorForTool();
        return;
    }
    QWidget::keyReleaseEvent(event);
}

} // namespace pv
