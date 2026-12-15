#pragma once

#include <QColor>
#include <QImage>
#include <QPainter>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QVector>

namespace pv {

enum class AnnotationTool {
    Pan,
    Pen,
    Highlighter,
    Line,
    Arrow,
    Rect,
    Ellipse,
    Text,
    Mosaic,
    StepBadge,
    Eraser,
    Crop
};

enum class AnnotationItemType {
    Pen,
    Highlighter,
    Line,
    Arrow,
    Rect,
    Ellipse,
    Text,
    Mosaic,
    StepBadge,
    PastedImage
};

struct AnnotationItem {
    AnnotationItemType type = AnnotationItemType::Pen;
    QColor color = QColor(239, 68, 68);
    qreal strokeWidth = 4.0;
    QVector<QPointF> points; // Pen / Highlighter
    QPointF start;           // Line / Arrow / Rect / Ellipse / Text / Mosaic / StepBadge
    QPointF end;             // Line / Arrow / Rect / Ellipse / Mosaic
    QString text;            // Text
    int fontSize = 22;       // Text
    int stepNumber = 1;      // StepBadge
    int mosaicBlock = 14;    // Mosaic block size in image pixels
    QImage pastedImage;      // PastedImage
    QRectF pastedRect;       // PastedImage destination rect

    QRectF boundingRect() const;
    bool hitTest(const QPointF& pt, qreal tolerance) const;
    void paint(QPainter& painter, const QImage& currentSurface) const;
};

} // namespace pv
