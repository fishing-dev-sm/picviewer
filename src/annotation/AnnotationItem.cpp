#include "annotation/AnnotationItem.h"

#include <QFont>
#include <QFontMetricsF>
#include <QPainterPath>
#include <QPen>
#include <algorithm>
#include <cmath>

namespace pv {

namespace {

qreal distanceToSegment(const QPointF& p, const QPointF& a, const QPointF& b) {
    const QPointF ab = b - a;
    const qreal lenSq = ab.x() * ab.x() + ab.y() * ab.y();
    if (lenSq < 1e-6) {
        return std::hypot(p.x() - a.x(), p.y() - a.y());
    }
    const qreal t = std::clamp(((p.x() - a.x()) * ab.x() + (p.y() - a.y()) * ab.y()) / lenSq, 0.0, 1.0);
    const QPointF proj = a + ab * t;
    return std::hypot(p.x() - proj.x(), p.y() - proj.y());
}

QPainterPath buildSmoothPath(const QVector<QPointF>& pts) {
    QPainterPath path;
    if (pts.isEmpty()) {
        return path;
    }
    path.moveTo(pts.first());
    if (pts.size() == 1) {
        path.lineTo(pts.first() + QPointF(0.1, 0.1));
        return path;
    }
    if (pts.size() == 2) {
        path.lineTo(pts[1]);
        return path;
    }
    for (int i = 1; i < pts.size() - 1; ++i) {
        const QPointF mid = (pts[i] + pts[i + 1]) * 0.5;
        path.quadTo(pts[i], mid);
    }
    path.lineTo(pts.last());
    return path;
}

} // namespace

QRectF AnnotationItem::boundingRect() const {
    switch (type) {
    case AnnotationItemType::Pen:
    case AnnotationItemType::Highlighter: {
        if (points.isEmpty()) return {};
        qreal minX = points[0].x(), maxX = points[0].x();
        qreal minY = points[0].y(), maxY = points[0].y();
        for (const QPointF& p : points) {
            minX = std::min(minX, p.x());
            maxX = std::max(maxX, p.x());
            minY = std::min(minY, p.y());
            maxY = std::max(maxY, p.y());
        }
        const qreal pad = strokeWidth * (type == AnnotationItemType::Highlighter ? 2.5 : 1.0);
        return QRectF(minX - pad, minY - pad, (maxX - minX) + pad * 2, (maxY - minY) + pad * 2);
    }
    case AnnotationItemType::Line:
    case AnnotationItemType::Arrow:
    case AnnotationItemType::Rect:
    case AnnotationItemType::Ellipse:
    case AnnotationItemType::Mosaic: {
        return QRectF(start, end).normalized().adjusted(-strokeWidth, -strokeWidth, strokeWidth, strokeWidth);
    }
    case AnnotationItemType::Text: {
        QFont font(QStringLiteral("Noto Sans CJK SC"));
        font.setPixelSize(fontSize);
        font.setWeight(QFont::Medium);
        QFontMetricsF fm(font);
        const QRectF r = fm.boundingRect(QRectF(0, 0, 2000, 2000), Qt::TextWordWrap, text);
        return QRectF(start.x() - 4, start.y() - 4, r.width() + 12, r.height() + 8);
    }
    case AnnotationItemType::StepBadge: {
        const qreal radius = std::max(15.0, strokeWidth * 3.2);
        return QRectF(start.x() - radius, start.y() - radius, radius * 2, radius * 2);
    }
    case AnnotationItemType::PastedImage:
        return pastedRect;
    }
    return {};
}

bool AnnotationItem::hitTest(const QPointF& pt, qreal tolerance) const {
    const qreal tol = std::max(tolerance, strokeWidth * 1.4 + 4.0);
    switch (type) {
    case AnnotationItemType::Pen:
    case AnnotationItemType::Highlighter: {
        if (points.isEmpty()) return false;
        if (points.size() == 1) {
            return std::hypot(pt.x() - points[0].x(), pt.y() - points[0].y()) <= tol;
        }
        const qreal effTol = type == AnnotationItemType::Highlighter ? tol * 2.2 : tol;
        for (int i = 0; i + 1 < points.size(); ++i) {
            if (distanceToSegment(pt, points[i], points[i + 1]) <= effTol) {
                return true;
            }
        }
        return false;
    }
    case AnnotationItemType::Line:
    case AnnotationItemType::Arrow:
        return distanceToSegment(pt, start, end) <= tol;
    case AnnotationItemType::Rect: {
        const QRectF r = QRectF(start, end).normalized();
        const QRectF outer = r.adjusted(-tol, -tol, tol, tol);
        const QRectF inner = r.adjusted(tol, tol, -tol, -tol);
        if (!outer.contains(pt)) return false;
        return !inner.isValid() || !inner.contains(pt);
    }
    case AnnotationItemType::Ellipse: {
        const QRectF r = QRectF(start, end).normalized();
        if (r.width() < 1.0 || r.height() < 1.0) return false;
        const qreal rx = r.width() * 0.5;
        const qreal ry = r.height() * 0.5;
        const QPointF c = r.center();
        const qreal nx = (pt.x() - c.x()) / rx;
        const qreal ny = (pt.y() - c.y()) / ry;
        const qreal dist = std::hypot(nx, ny);
        const qreal avgR = std::max(1.0, (rx + ry) * 0.5);
        return std::abs(dist - 1.0) * avgR <= tol;
    }
    case AnnotationItemType::Mosaic:
    case AnnotationItemType::Text:
    case AnnotationItemType::StepBadge:
    case AnnotationItemType::PastedImage:
        return boundingRect().adjusted(-4, -4, 4, 4).contains(pt);
    }
    return false;
}

void AnnotationItem::paint(QPainter& painter, const QImage& currentSurface) const {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    switch (type) {
    case AnnotationItemType::Pen: {
        if (!points.isEmpty()) {
            QPen pen(color, strokeWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
            painter.setPen(pen);
            painter.setBrush(Qt::NoBrush);
            painter.drawPath(buildSmoothPath(points));
        }
        break;
    }
    case AnnotationItemType::Highlighter: {
        if (!points.isEmpty()) {
            QColor c = color;
            c.setAlpha(95);
            QPen pen(c, strokeWidth * 3.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
            painter.setPen(pen);
            painter.setBrush(Qt::NoBrush);
            painter.drawPath(buildSmoothPath(points));
        }
        break;
    }
    case AnnotationItemType::Line: {
        QPen pen(color, strokeWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        painter.setPen(pen);
        painter.drawLine(start, end);
        break;
    }
    case AnnotationItemType::Arrow: {
        const QPointF d = end - start;
        const qreal len = std::hypot(d.x(), d.y());
        if (len < 1.0) break;

        const qreal headLen = std::clamp(strokeWidth * 4.2, 12.0, std::max(12.0, len * 0.45));
        const qreal angle = std::atan2(d.y(), d.x());
        const qreal spread = 0.44; // ~25 degrees

        const QPointF p1 = end - QPointF(std::cos(angle - spread) * headLen,
                                         std::sin(angle - spread) * headLen);
        const QPointF p2 = end - QPointF(std::cos(angle + spread) * headLen,
                                         std::sin(angle + spread) * headLen);
        const QPointF shaftEnd = end - QPointF(std::cos(angle) * headLen * 0.72,
                                               std::sin(angle) * headLen * 0.72);

        QPen pen(color, strokeWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        painter.setPen(pen);
        painter.drawLine(start, shaftEnd);

        QPolygonF head;
        head << end << p1 << p2;
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawPolygon(head);
        break;
    }
    case AnnotationItemType::Rect: {
        QPen pen(color, strokeWidth, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(QRectF(start, end).normalized());
        break;
    }
    case AnnotationItemType::Ellipse: {
        QPen pen(color, strokeWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(QRectF(start, end).normalized());
        break;
    }
    case AnnotationItemType::Text: {
        if (!text.isEmpty()) {
            QFont font(QStringLiteral("Noto Sans CJK SC"));
            font.setPixelSize(fontSize);
            font.setWeight(QFont::DemiBold);
            painter.setFont(font);
            QFontMetricsF fm(font);
            const QRectF textBounds = fm.boundingRect(QRectF(0, 0, 2000, 2000), Qt::TextWordWrap, text);
            const QRectF box(start.x(), start.y(), textBounds.width() + 10, textBounds.height() + 6);

            // Subtle translucent white halo for legibility on busy backgrounds
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(255, 255, 255, 190));
            painter.drawRoundedRect(box, 4, 4);

            painter.setPen(color);
            painter.drawText(box.adjusted(5, 3, -5, -3), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, text);
        }
        break;
    }
    case AnnotationItemType::Mosaic: {
        const QRect rect = QRectF(start, end).normalized().toAlignedRect()
            .intersected(currentSurface.rect());
        if (rect.isEmpty() || currentSurface.isNull()) break;

        const int bs = std::clamp(mosaicBlock, 4, 64);
        painter.setRenderHint(QPainter::Antialiasing, false);
        painter.setPen(Qt::NoPen);

        for (int y = rect.top(); y <= rect.bottom(); y += bs) {
            const int bh = std::min(bs, rect.bottom() - y + 1);
            for (int x = rect.left(); x <= rect.right(); x += bs) {
                const int bw = std::min(bs, rect.right() - x + 1);
                long long rSum = 0, gSum = 0, bSum = 0, aSum = 0;
                int count = 0;
                for (int sy = y; sy < y + bh; sy += std::max(1, bh / 3)) {
                    const QRgb* line = reinterpret_cast<const QRgb*>(currentSurface.constScanLine(sy));
                    for (int sx = x; sx < x + bw; sx += std::max(1, bw / 3)) {
                        const QRgb px = line[sx];
                        rSum += qRed(px);
                        gSum += qGreen(px);
                        bSum += qBlue(px);
                        aSum += qAlpha(px);
                        ++count;
                    }
                }
                if (count > 0) {
                    const QColor avg(static_cast<int>(rSum / count),
                                     static_cast<int>(gSum / count),
                                     static_cast<int>(bSum / count),
                                     static_cast<int>(aSum / count));
                    painter.fillRect(QRect(x, y, bw, bh), avg);
                }
            }
        }
        break;
    }
    case AnnotationItemType::StepBadge: {
        const qreal radius = std::max(15.0, strokeWidth * 3.2);
        painter.setPen(QPen(Qt::white, 2.2));
        painter.setBrush(color);
        painter.drawEllipse(start, radius, radius);

        QFont font(QStringLiteral("Noto Sans CJK SC"));
        font.setPixelSize(static_cast<int>(std::round(radius * 1.15)));
        font.setBold(true);
        painter.setFont(font);
        painter.setPen(Qt::white);
        painter.drawText(QRectF(start.x() - radius, start.y() - radius, radius * 2, radius * 2),
                         Qt::AlignCenter,
                         QString::number(stepNumber));
        break;
    }
    case AnnotationItemType::PastedImage: {
        if (!pastedImage.isNull() && pastedRect.isValid()) {
            painter.drawImage(pastedRect, pastedImage);
        }
        break;
    }
    }

    painter.restore();
}

} // namespace pv
