#include "ui/Icons.h"

#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

namespace pv {

QIcon makeVectorIcon(const QString& name, const QColor& color, int size) {
    const int dpr = 2;
    QPixmap pm(size * dpr, size * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPen pen(color, 1.65, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    const qreal s = size;
    const qreal u = s / 18.0; // Normalized 18x18 grid

    if (name == "open") {
        p.drawRoundedRect(QRectF(2 * u, 5 * u, 14 * u, 10 * u), 1.8 * u, 1.8 * u);
        QPainterPath tab;
        tab.moveTo(2 * u, 6.5 * u);
        tab.lineTo(2 * u, 4 * u);
        tab.lineTo(7.5 * u, 4 * u);
        tab.lineTo(9 * u, 5.5 * u);
        p.drawPath(tab);
    } else if (name == "whiteboard") {
        p.drawRoundedRect(QRectF(2.5 * u, 3 * u, 13 * u, 10 * u), 1.5 * u, 1.5 * u);
        p.drawLine(QPointF(6 * u, 15.5 * u), QPointF(12 * u, 15.5 * u));
        p.drawLine(QPointF(9 * u, 13 * u), QPointF(9 * u, 15.5 * u));
        p.drawLine(QPointF(5.5 * u, 9.5 * u), QPointF(11.5 * u, 6.5 * u));
    } else if (name == "prev") {
        QPainterPath path;
        path.moveTo(11.5 * u, 4 * u);
        path.lineTo(6.5 * u, 9 * u);
        path.lineTo(11.5 * u, 14 * u);
        p.drawPath(path);
    } else if (name == "next") {
        QPainterPath path;
        path.moveTo(6.5 * u, 4 * u);
        path.lineTo(11.5 * u, 9 * u);
        path.lineTo(6.5 * u, 14 * u);
        p.drawPath(path);
    } else if (name == "annotate" || name == "pen") {
        QPainterPath path;
        path.moveTo(12.5 * u, 2.8 * u);
        path.lineTo(15.2 * u, 5.5 * u);
        path.lineTo(6.2 * u, 14.5 * u);
        path.lineTo(2.8 * u, 15.2 * u);
        path.lineTo(3.5 * u, 11.8 * u);
        path.closeSubpath();
        p.drawPath(path);
    } else if (name == "save") {
        p.drawRoundedRect(QRectF(3 * u, 2.5 * u, 12 * u, 13 * u), 1.5 * u, 1.5 * u);
        p.drawRect(QRectF(5.5 * u, 2.5 * u, 6.5 * u, 4.5 * u));
        p.drawRect(QRectF(5.5 * u, 10 * u, 7 * u, 5.5 * u));
    } else if (name == "copy") {
        p.drawRoundedRect(QRectF(6 * u, 5.5 * u, 9 * u, 10 * u), 1.4 * u, 1.4 * u);
        QPainterPath back;
        back.moveTo(6 * u, 12.5 * u);
        back.lineTo(4 * u, 12.5 * u);
        back.lineTo(4 * u, 3 * u);
        back.lineTo(12 * u, 3 * u);
        back.lineTo(12 * u, 5.5 * u);
        p.drawPath(back);
    } else if (name == "paste") {
        p.drawRoundedRect(QRectF(3.5 * u, 4 * u, 11 * u, 12 * u), 1.5 * u, 1.5 * u);
        p.drawRoundedRect(QRectF(6.5 * u, 2 * u, 5 * u, 3 * u), 0.8 * u, 0.8 * u);
    } else if (name == "undo") {
        QPainterPath path;
        path.moveTo(6.5 * u, 5 * u);
        path.lineTo(3 * u, 8.2 * u);
        path.lineTo(6.5 * u, 11.4 * u);
        p.drawPath(path);
        QPainterPath arc;
        arc.moveTo(3.5 * u, 8.2 * u);
        arc.lineTo(11.5 * u, 8.2 * u);
        arc.quadTo(15 * u, 8.2 * u, 15 * u, 11.6 * u);
        arc.quadTo(15 * u, 14.5 * u, 11.5 * u, 14.5 * u);
        arc.lineTo(8 * u, 14.5 * u);
        p.drawPath(arc);
    } else if (name == "redo") {
        QPainterPath path;
        path.moveTo(11.5 * u, 5 * u);
        path.lineTo(15 * u, 8.2 * u);
        path.lineTo(11.5 * u, 11.4 * u);
        p.drawPath(path);
        QPainterPath arc;
        arc.moveTo(14.5 * u, 8.2 * u);
        arc.lineTo(6.5 * u, 8.2 * u);
        arc.quadTo(3 * u, 8.2 * u, 3 * u, 11.6 * u);
        arc.quadTo(3 * u, 14.5 * u, 6.5 * u, 14.5 * u);
        arc.lineTo(10 * u, 14.5 * u);
        p.drawPath(arc);
    } else if (name == "highlighter") {
        p.setPen(QPen(color, 3.2, Qt::SolidLine, Qt::FlatCap));
        p.drawLine(QPointF(3.5 * u, 13.5 * u), QPointF(14.5 * u, 4.5 * u));
        p.setPen(pen);
        p.drawLine(QPointF(3 * u, 15.5 * u), QPointF(15 * u, 15.5 * u));
    } else if (name == "line") {
        p.drawLine(QPointF(3.2 * u, 14.8 * u), QPointF(14.8 * u, 3.2 * u));
    } else if (name == "arrow") {
        p.drawLine(QPointF(3.5 * u, 14.5 * u), QPointF(14 * u, 4 * u));
        p.drawLine(QPointF(8.5 * u, 4 * u), QPointF(14 * u, 4 * u));
        p.drawLine(QPointF(14 * u, 4 * u), QPointF(14 * u, 9.5 * u));
    } else if (name == "rect") {
        p.drawRoundedRect(QRectF(3 * u, 4 * u, 12 * u, 10 * u), 1.0 * u, 1.0 * u);
    } else if (name == "ellipse") {
        p.drawEllipse(QRectF(2.8 * u, 4 * u, 12.4 * u, 10 * u));
    } else if (name == "text") {
        p.drawLine(QPointF(4 * u, 4 * u), QPointF(14 * u, 4 * u));
        p.drawLine(QPointF(9 * u, 4 * u), QPointF(9 * u, 14.5 * u));
        p.drawLine(QPointF(6.5 * u, 14.5 * u), QPointF(11.5 * u, 14.5 * u));
    } else if (name == "mosaic") {
        const qreal cell = 3.8 * u;
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c) {
                QRectF rc(3.3 * u + c * cell, 3.3 * u + r * cell, cell, cell);
                if ((r + c) % 2 == 0) {
                    p.fillRect(rc, color);
                } else {
                    p.drawRect(rc);
                }
            }
        }
    } else if (name == "badge") {
        p.drawEllipse(QRectF(2.5 * u, 2.5 * u, 13 * u, 13 * u));
        QFont f;
        f.setPixelSize(10);
        f.setBold(true);
        p.setFont(f);
        p.drawText(QRectF(0, 0, s, s), Qt::AlignCenter, QStringLiteral("1"));
    } else if (name == "eraser") {
        QPainterPath path;
        path.moveTo(7 * u, 14 * u);
        path.lineTo(14.5 * u, 6.5 * u);
        path.lineTo(10.5 * u, 2.8 * u);
        path.lineTo(3 * u, 10.3 * u);
        path.closeSubpath();
        p.drawPath(path);
        p.drawLine(QPointF(7 * u, 14 * u), QPointF(15 * u, 14 * u));
    } else if (name == "crop") {
        p.drawLine(QPointF(5.5 * u, 2.5 * u), QPointF(5.5 * u, 12.5 * u));
        p.drawLine(QPointF(5.5 * u, 12.5 * u), QPointF(15.5 * u, 12.5 * u));
        p.drawLine(QPointF(2.5 * u, 5.5 * u), QPointF(12.5 * u, 5.5 * u));
        p.drawLine(QPointF(12.5 * u, 5.5 * u), QPointF(12.5 * u, 15.5 * u));
    } else if (name == "pan") {
        p.drawLine(QPointF(9 * u, 2.5 * u), QPointF(9 * u, 15.5 * u));
        p.drawLine(QPointF(2.5 * u, 9 * u), QPointF(15.5 * u, 9 * u));
        p.drawLine(QPointF(7 * u, 4.5 * u), QPointF(9 * u, 2.5 * u));
        p.drawLine(QPointF(11 * u, 4.5 * u), QPointF(9 * u, 2.5 * u));
        p.drawLine(QPointF(7 * u, 13.5 * u), QPointF(9 * u, 15.5 * u));
        p.drawLine(QPointF(11 * u, 13.5 * u), QPointF(9 * u, 15.5 * u));
    } else if (name == "zoom-in") {
        p.drawEllipse(QRectF(3 * u, 3 * u, 9 * u, 9 * u));
        p.drawLine(QPointF(11 * u, 11 * u), QPointF(15 * u, 15 * u));
        p.drawLine(QPointF(5.5 * u, 7.5 * u), QPointF(9.5 * u, 7.5 * u));
        p.drawLine(QPointF(7.5 * u, 5.5 * u), QPointF(7.5 * u, 9.5 * u));
    } else if (name == "zoom-out") {
        p.drawEllipse(QRectF(3 * u, 3 * u, 9 * u, 9 * u));
        p.drawLine(QPointF(11 * u, 11 * u), QPointF(15 * u, 15 * u));
        p.drawLine(QPointF(5.5 * u, 7.5 * u), QPointF(9.5 * u, 7.5 * u));
    } else if (name == "fit") {
        p.drawLine(QPointF(3 * u, 6 * u), QPointF(3 * u, 3 * u));
        p.drawLine(QPointF(3 * u, 3 * u), QPointF(6 * u, 3 * u));
        p.drawLine(QPointF(12 * u, 3 * u), QPointF(15 * u, 3 * u));
        p.drawLine(QPointF(15 * u, 3 * u), QPointF(15 * u, 6 * u));
        p.drawLine(QPointF(3 * u, 12 * u), QPointF(3 * u, 15 * u));
        p.drawLine(QPointF(3 * u, 15 * u), QPointF(6 * u, 15 * u));
        p.drawLine(QPointF(12 * u, 15 * u), QPointF(15 * u, 15 * u));
        p.drawLine(QPointF(15 * u, 15 * u), QPointF(15 * u, 12 * u));
    } else if (name == "rotate") {
        p.drawArc(QRectF(3.5 * u, 3.5 * u, 11 * u, 11 * u), 30 * 16, 285 * 16);
        p.drawLine(QPointF(12.2 * u, 3.5 * u), QPointF(14.5 * u, 6 * u));
        p.drawLine(QPointF(14.5 * u, 6 * u), QPointF(11.3 * u, 6.6 * u));
    } else if (name == "theme") {
        p.drawEllipse(QRectF(4.5 * u, 4.5 * u, 9 * u, 9 * u));
        p.setBrush(color);
        p.drawPie(QRectF(4.5 * u, 4.5 * u, 9 * u, 9 * u), 90 * 16, 180 * 16);
    } else if (name == "clear") {
        p.drawLine(QPointF(4 * u, 5 * u), QPointF(14 * u, 5 * u));
        p.drawRect(QRectF(5 * u, 5 * u, 8 * u, 10 * u));
        p.drawLine(QPointF(7 * u, 3 * u), QPointF(11 * u, 3 * u));
    } else if (name == "back") {
        p.drawLine(QPointF(14.5 * u, 9 * u), QPointF(4 * u, 9 * u));
        p.drawLine(QPointF(8 * u, 5 * u), QPointF(4 * u, 9 * u));
        p.drawLine(QPointF(8 * u, 13 * u), QPointF(4 * u, 9 * u));
    }

    p.end();
    return QIcon(pm);
}

} // namespace pv
